#include "cs_ui.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace csui {

static std::string lower(std::string s) {
    for (auto &c : s) {
        c = (char)tolower((unsigned char)c);
    }
    return s;
}

// ---------------- KV ----------------
const KV *KV::find(const std::string &k) const {
    std::string lk = lower(k);
    for (auto &c : kids) {
        if (lower(c.key) == lk) {
            return &c;
        }
    }
    return nullptr;
}

std::string KV::str(const std::string &k, const std::string &def) const {
    auto *c = find(k);
    return c ? c->value : def;
}

int KV::num(const std::string &k, int def) const {
    auto *c = find(k);
    return c ? atoi(c->value.c_str()) : def;
}

namespace {
struct Lexer {
    const std::string &s;
    size_t i = 0;

    explicit Lexer(const std::string &t) : s(t) {
    }

    void skip() {
        for (;;) {
            while (i < s.size() && isspace((unsigned char)s[i])) {
                i++;
            }
            if (i + 1 < s.size() && s[i] == '/' && s[i + 1] == '/') {
                while (i < s.size() && s[i] != '\n') {
                    i++;
                }
            } else {
                break;
            }
        }
    }

    // token kinds: 0 eof, 1 string, 2 '{', 3 '}'
    int next(std::string &out) {
        skip();
        if (i >= s.size()) {
            return 0;
        }
        char c = s[i];
        if (c == '{') {
            i++;
            return 2;
        }
        if (c == '}') {
            i++;
            return 3;
        }
        out.clear();
        if (c == '"') {
            i++;
            while (i < s.size() && s[i] != '"') {
                if (s[i] == '\\' && i + 1 < s.size()) {
                    char n = s[++i];
                    out += n == 'n' ? '\n' : n == 't' ? '\t' : n;
                } else {
                    out += s[i];
                }
                i++;
            }
            i++;
            return 1;
        }
        while (i < s.size() && !isspace((unsigned char)s[i]) && s[i] != '{' && s[i] != '}' &&
               s[i] != '"') {
            out += s[i++];
        }
        return 1;
    }
};

bool parseBlock(Lexer &lx, KV &parent, bool top) {
    std::string key, val;
    for (;;) {
        int t = lx.next(key);
        if (t == 0) {
            return top;
        }
        if (t == 3) {
            return !top;
        }
        if (t == 2) {
            return false;
        }
        KV e;
        e.key = key;
        size_t save = lx.i;
        int t2 = lx.next(val);
        if (t2 == 2) {
            e.section = true;
            if (!parseBlock(lx, e, false)) {
                return false;
            }
        } else if (t2 == 1) {
            e.value = val;
            // skip platform conditionals like [$WIN32]
            lx.skip();
            if (lx.i < lx.s.size() && lx.s[lx.i] == '[') {
                while (lx.i < lx.s.size() && lx.s[lx.i] != ']') {
                    lx.i++;
                }
                if (lx.i < lx.s.size()) {
                    lx.i++;
                }
            }
        } else {
            lx.i = save;
            return false;
        }
        parent.kids.push_back(std::move(e));
    }
}
} // namespace

bool ParseKV(const std::string &text, KV &root) {
    std::string t = text;
    if (t.size() >= 3 && (uint8_t)t[0] == 0xEF && (uint8_t)t[1] == 0xBB && (uint8_t)t[2] == 0xBF) {
        t.erase(0, 3);
    }
    Lexer lx(t);
    root = KV{};
    root.section = true;
    return parseBlock(lx, root, true);
}

// ---------------- files ----------------
static ReadFn g_read;

void SetReadFn(ReadFn fn) {
    g_read = std::move(fn);
}

std::string ResolvePath(const std::string &path) {
    std::string p = path;
    std::replace(p.begin(), p.end(), '\\', '/');
    fs::path cur = (!p.empty() && p[0] == '/') ? fs::path("/") : fs::path(".");
    std::stringstream ss(p);
    std::string part;
    while (std::getline(ss, part, '/')) {
        if (part.empty() || part == ".") {
            continue;
        }
        fs::path direct = cur / part;
        std::error_code ec;
        if (fs::exists(direct, ec)) {
            cur = direct;
            continue;
        }
        bool found = false;
        for (auto &e : fs::directory_iterator(cur, ec)) {
            if (lower(e.path().filename().string()) == lower(part)) {
                cur = e.path();
                found = true;
                break;
            }
        }
        if (!found) {
            return "";
        }
    }
    return cur.string();
}

bool ReadFile(const std::string &path, std::string &out) {
    if (g_read) {
        return g_read(path, out);
    }
    std::string rp = ResolvePath(path);
    if (rp.empty()) {
        return false;
    }
    std::ifstream f(rp, std::ios::binary);
    if (!f) {
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

// ---------------- scheme ----------------
bool Scheme::Load(const std::string &path) {
    std::string txt;
    KV root;
    if (!ReadFile(path, txt) || !ParseKV(txt, root) || root.kids.empty()) {
        return false;
    }
    const KV &s = root.kids[0];
    if (auto *c = s.find("Colors")) {
        for (auto &e : c->kids) {
            int r = 255, g = 255, b = 255, a = 255;
            if (sscanf(e.value.c_str(), "%d %d %d %d", &r, &g, &b, &a) >= 3) {
                colors_[lower(e.key)] = Color{(uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)a};
            }
        }
    }
    if (auto *f = s.find("Fonts")) {
        fonts_ = *f;
    }
    return true;
}

Color Scheme::GetColor(const std::string &n, Color def) const {
    auto it = colors_.find(lower(n));
    return it == colors_.end() ? def : it->second;
}

int Scheme::FontTall(const std::string &font, int screenH) const {
    const KV *f = fonts_.find(font.empty() ? "Default" : font);
    if (!f) {
        f = fonts_.find("Default");
    }
    if (!f) {
        return 14;
    }
    int best = 14;
    for (auto &e : f->kids) {
        int lo = 0, hi = 99999;
        sscanf(e.str("yres").c_str(), "%d %d", &lo, &hi);
        int tall = e.num("tall", 14);
        best = tall;
        if (screenH >= lo && screenH <= hi) {
            return tall;
        }
    }
    return best;
}

// ---------------- localization ----------------
static void appendUtf8(std::string &o, uint32_t cp) {
    if (cp < 0x80) {
        o += (char)cp;
    } else if (cp < 0x800) {
        o += (char)(0xC0 | cp >> 6);
        o += (char)(0x80 | (cp & 63));
    } else if (cp < 0x10000) {
        o += (char)(0xE0 | cp >> 12);
        o += (char)(0x80 | ((cp >> 6) & 63));
        o += (char)(0x80 | (cp & 63));
    } else {
        o += (char)(0xF0 | cp >> 18);
        o += (char)(0x80 | ((cp >> 12) & 63));
        o += (char)(0x80 | ((cp >> 6) & 63));
        o += (char)(0x80 | (cp & 63));
    }
}

static std::string utf16leToUtf8(const std::string &in) {
    std::string o;
    for (size_t i = 2; i + 1 < in.size(); i += 2) { // skip BOM
        uint32_t u = (uint8_t)in[i] | ((uint8_t)in[i + 1] << 8);
        if (u >= 0xD800 && u < 0xDC00 && i + 3 < in.size()) {
            uint32_t lo = (uint8_t)in[i + 2] | ((uint8_t)in[i + 3] << 8);
            u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
            i += 2;
        }
        appendUtf8(o, u);
    }
    return o;
}

bool Localizer::Load(const std::string &path) {
    std::string txt, u8;
    KV root;
    if (!ReadFile(path, txt)) {
        return false;
    }
    u8 = (txt.size() >= 2 && (uint8_t)txt[0] == 0xFF && (uint8_t)txt[1] == 0xFE)
             ? utf16leToUtf8(txt)
             : txt;
    if (!ParseKV(u8, root) || root.kids.empty()) {
        return false;
    }
    const KV *t = root.kids[0].find("Tokens");
    if (!t) {
        return false;
    }
    for (auto &e : t->kids) {
        tokens_[lower(e.key)] = e.value;
    }
    return true;
}

std::string Localizer::Get(const std::string &token) const {
    std::string k = (!token.empty() && token[0] == '#') ? token.substr(1) : token;
    auto it = tokens_.find(lower(k));
    return it == tokens_.end() ? token : it->second;
}

std::string Localizer::Resolve(const std::string &s) const {
    return (!s.empty() && s[0] == '#') ? Get(s) : s;
}

void Localizer::AddFallbacks() {
    // Written by us: the real strings are inside GameUI.dll / valve_english.txt. Loaded files win.
    static const char *kv[][2] = {{"gameui_gamemenu_resumegame", "RESUME GAME"},
                                  {"gameui_gamemenu_disconnect", "DISCONNECT"},
                                  {"gameui_gamemenu_playerlist", "PLAYER LIST"},
                                  {"gameui_gamemenu_randomserver", "RANDOM SERVER"},
                                  {"gameui_gamemenu_newgame", "NEW GAME"},
                                  {"gameui_gamemenu_findservers", "FIND SERVERS"},
                                  {"gameui_gamemenu_options", "OPTIONS"},
                                  {"gameui_gamemenu_quit", "QUIT"}};
    for (auto &e : kv) {
        tokens_.emplace(e[0], e[1]);
    }
}

bool Context::Init(const std::string &gameRoot, const std::string &language) {
    root = gameRoot;
    if (!root.empty() && root.back() != '/') {
        root += '/';
    }
    bool ok = scheme.Load(root + "resource/ClientScheme.res");
    ok &= loc.Load(root + "resource/cstrike_" + language + ".txt");
    gameui.Load(root + "resource/SourceScheme.res"); // optional; olive defaults are built in
    loc.Load(root + "resource/gameui_" + language +
             ".txt"); // optional, from valve/resource if you have it
    loc.AddFallbacks();
    return ok;
}

// ---------------- page ----------------
static float parseCoord(const std::string &v, float parent, bool isSize) {
    if (v.empty()) {
        return 0;
    }
    char p = v[0];
    if (!isSize && (p == 'r' || p == 'R')) {
        return parent - (float)atof(v.c_str() + 1);
    }
    if (!isSize && (p == 'c' || p == 'C')) {
        return parent * 0.5f + (float)atof(v.c_str() + 1);
    }
    if (isSize && (p == 'f' || p == 'F')) {
        return parent - (float)atof(v.c_str() + 1);
    }
    return (float)atof(v.c_str());
}

static Align parseAlign(const std::string &s) {
    std::string l = lower(s);
    if (l.find("east") != std::string::npos) {
        return Align::East;
    }
    if (l.find("west") != std::string::npos) {
        return Align::West;
    }
    return Align::Center;
}

static Widget makeWidget(const Context &ctx, const KV &e, float pw, float ph) {
    Widget w;
    w.name = e.key;
    w.type = e.str("ControlName", "Panel");
    w.local.w = parseCoord(e.str("wide", "0"), pw, true);
    w.local.h = parseCoord(e.str("tall", "0"), ph, true);
    w.local.x = parseCoord(e.str("xpos", "0"), pw, false);
    w.local.y = parseCoord(e.str("ypos", "0"), ph, false);
    w.visible = e.num("visible", 1) != 0;
    w.enabled = e.num("enabled", 1) != 0;
    std::string
        label; // Classmenu files repeat labelText (empty first): the last non-empty one counts
    for (const KV &k : e.kids) {
        if (lower(k.key) == "labeltext" && !k.value.empty()) {
            label = k.value;
        }
    }
    w.text = ctx.loc.Resolve(label);
    for (size_t i = 0; i + 1 < w.text.size(); i++) {
        if (w.text[i] == '&') {
            if (isdigit((unsigned char)w.text[i + 1])) {
                w.hotkey = w.text[i + 1];
            }
            w.text.erase(i, 1);
            if (w.hotkey && i + 1 < w.text.size() && w.text[i + 1] != ' ') {
                w.text.insert(i + 1, " ");
            }
            break;
        }
    }
    w.align = parseAlign(e.str("textAlignment", "west"));
    w.bright = e.num("brighttext", 0) != 0;
    w.font = e.str("font");
    w.image = e.str("image");
    std::string cmd = e.str("command");
    if (cmd.empty()) {
        cmd = e.str("Command");
    }
    w.command = cmd;
    if (e.find("cost")) {
        w.hasCost = true;
        w.cost = e.num("cost");
    }
    return w;
}

bool Page::Load(Context &ctx, const std::string &resPath, const std::string &teamSuffix) {
    ctx_ = &ctx;
    menuMode_ = false;
    Reset();
    std::string txt, path = ctx.root + resPath;
    std::string rp = resPath;
    auto tryRead = [&](const std::string &p) { return ReadFile(ctx.root + p, txt); };
    size_t dot = rp.rfind(".res");
    bool ok = false;
    if (!teamSuffix.empty() &&
        dot != std::string::npos) { // team variant wins (BuyEquipment_CT.res over BuyEquipment.res)
        ok = tryRead(rp.substr(0, dot) + "_" + teamSuffix + ".res");
    }
    if (!ok) {
        ok = tryRead(rp);
    }
    if (!ok) {
        return false;
    }
    KV file;
    if (!ParseKV(txt, file) || file.kids.empty()) {
        return false;
    }
    const KV &top = file.kids[0];
    // Find a root container (Frame / WizardSubPanel / WizardPanel) named like a child; the rest are
    // its children.
    const KV *rootKV = nullptr;
    for (auto &e : top.kids) {
        std::string t = e.str("ControlName");
        if (t == "Frame" || t == "WizardSubPanel" || t == "WizardPanel") {
            rootKV = &e;
            break;
        }
    }
    if (rootKV) {
        root_ = makeWidget(ctx, *rootKV, 640, 480);
        if (root_.local.w <= 0) {
            root_.local.w = 640;
        }
    } else { // flat sub page (e.g. MainBuyMenu): absolute virtual coords
        root_.type = "Panel";
        root_.name = top.key;
        root_.local = {0, 0, 640, 480};
    }
    for (auto &e : top.kids) {
        if (&e == rootKV || !e.section) {
            continue;
        }
        std::string t = e.str("ControlName");
        if (t == "Menu" || t == "BuildModeDialog" || e.num("visible", 1) == 0) {
            continue;
        }
        const std::string cm =
            lower(e.str("command")); // not in this game: VIP, spectate, 5th class
        if (cm == "jointeam 3" || cm == "jointeam 6" || cm == "joinclass 5") {
            continue;
        }
        root_.kids.push_back(makeWidget(ctx, e, root_.local.w, root_.local.h));
    }
    return true;
}

bool Page::LoadBackground(Context &ctx) {
    bg_.clear();
    std::string txt;
    if (!ReadFile(ctx.root + "resource/BackgroundLayout.txt", txt)) {
        return false;
    }
    std::stringstream ss(txt);
    std::string line;
    while (std::getline(ss, line)) {
        char path[256], mode[32];
        float x, y;
        int w, h;
        if (sscanf(line.c_str(), "resolution %d %d", &w, &h) == 2) {
            bgW_ = (float)w;
            bgH_ = (float)h;
        } else if (sscanf(line.c_str(), "%255s %31s %f %f", path, mode, &x, &y) == 4) {
            bg_.push_back({path, x, y});
        }
    }
    return !bg_.empty();
}

bool Page::LoadGameMenu(Context &ctx, bool inGame, bool singlePlayer, bool uppercase) {
    ctx_ = &ctx;
    menuMode_ = true;
    Reset();
    LoadBackground(ctx);
    std::string txt;
    KV file;
    if (!ReadFile(ctx.root + "resource/GameMenu.res", txt) || !ParseKV(txt, file) ||
        file.kids.empty()) {
        return false;
    }
    std::vector<const KV *> items;
    for (auto &e : file.kids[0].kids) {
        if (e.section) {
            items.push_back(&e);
        }
    }
    std::sort(items.begin(), items.end(), [](const KV *a, const KV *b) {
        return atoi(a->key.c_str()) < atoi(b->key.c_str());
    });
    root_.type = "Panel";
    root_.local = {0, 0, 640, 480};
    float y = 0;
    bool lastSpacer = true;
    for (auto *it : items) {
        if (it->num("OnlyInGame") && !inGame) {
            continue;
        }
        if (it->num("notsingle") && singlePlayer) {
            continue;
        }
        std::string label = it->str("label");
        if (label.empty()) {
            if (!lastSpacer) {
                y += ctx.menuPitch * 0.4f;
            }
            lastSpacer = true;
            continue;
        }
        lastSpacer = false;
        Widget w;
        w.type = "MouseOverPanelButton";
        w.name = it->key;
        w.gameui = true;
        w.text = ctx.loc.Resolve(label);
        w.command = it->str("command");
        if (uppercase) {
            for (auto &ch : w.text) {
                ch = (char)toupper((unsigned char)ch);
            }
        }
        w.local = {16, y, 200, ctx.menuPitch};
        y += ctx.menuPitch;
        w.font = "Default";
        w.bright = false;
        root_.kids.push_back(std::move(w));
    }
    float top = 447 - y;
    if (top < 100) {
        top = 100; // plain text block, bottom-left, just above the logo
    }
    for (auto &k : root_.kids) {
        k.local.y += top;
    }
    Widget logo;
    logo.type = "ImagePanel";
    logo.name = "Logo";
    logo.image = "resource/logo_game.tga";
    logo.local = {16, 459, 150, 9.4f}; // logo_game.tga is 512x32
    root_.kids.push_back(std::move(logo));
    return true;
}

static void
layoutRec(Widget &w, float ox, float oy, float s, float offX, const Context &ctx, int sh) {
    w.abs = {ox + w.local.x, oy + w.local.y, w.local.w, w.local.h};
    w.screen = {offX + w.abs.x * s, w.abs.y * s, w.abs.w * s, w.abs.h * s};
    w.fontPx = ctx.scheme.FontTall(w.font, sh);
    for (auto &k : w.kids) {
        layoutRec(k, w.abs.x, w.abs.y, s, offX, ctx, sh);
    }
}

void Page::Layout(int sw, int sh) {
    sw_ = sw;
    sh_ = sh;
    float s = sh / 480.f, offX = (sw - 640 * s) * 0.5f;
    layoutRec(root_, 0, 0, s, offX, *ctx_, sh);
}

static void moneyRec(Widget &w, int money) {
    if (w.hasCost) {
        w.enabled = w.cost <= money;
    }
    for (auto &k : w.kids) {
        moneyRec(k, money);
    }
}

void Page::SetMoney(int m) {
    moneyRec(root_, m);
}

// ---------------- interactive controls ----------------
static const float kReadoutW = 38; // virtual units reserved right of a slider track for its value

static float quant(const Widget &w, float v) {
    v = std::max(w.vmin, std::min(w.vmax, v));
    if (w.step > 0) {
        v = w.vmin + std::floor((v - w.vmin) / w.step + 0.5f) * w.step;
    }
    return std::max(w.vmin, std::min(w.vmax, v));
}

static std::string fmtNum(float v, float step) {
    char b[32];
    if (step >= 1) {
        snprintf(b, sizeof b, "%.0f", v);
        return b;
    }
    snprintf(b, sizeof b, "%.3f", v);
    std::string s = b;
    while (s.size() > 1 && s.back() == '0') {
        s.pop_back();
    }
    if (!s.empty() && s.back() == '.') {
        s.pop_back();
    }
    return s;
}

static std::string valueOf(const Widget &w) {
    if (w.type == "Slider") {
        return fmtNum(quant(w, w.val), w.step > 0 ? w.step : 0.001f);
    }
    if (w.type == "CheckButton") {
        return w.checked ? w.onVal : w.offVal;
    }
    if (w.type == "ComboBox") {
        return w.items.empty()
                   ? ""
                   : w.items[std::min<size_t>((size_t)w.sel, w.items.size() - 1)].second;
    }
    return w.entry;
}

static Color dimOf(Color c) {
    return Color{(uint8_t)(c.r / 2), (uint8_t)(c.g / 2), (uint8_t)(c.b / 2), 255};
}

static std::string tail(const std::string &s, size_t maxChars) { // last maxChars UTF-8 characters
    size_t n = 0, i = s.size();
    while (i > 0 && n < maxChars) {
        i--;
        while (i > 0 && ((uint8_t)s[i] & 0xC0) == 0x80) {
            i--;
        }
        n++;
    }
    return s.substr(i);
}

struct Pal {
    Color bg, hi, lo, list, text, bright, dis, sel, field, ink, selText, title0, title1;
    bool classic;
};

static Pal palOf(const Context &c) {
    if (c.classicWindows) { // Windows 98 / classic theme
        return {{192, 192, 192, 255},
                {255, 255, 255, 255},
                {128, 128, 128, 255},
                {255, 255, 255, 255},
                {0, 0, 0, 255},
                {0, 0, 0, 255},
                {128, 128, 128, 255},
                {0, 0, 128, 255},
                {255, 255, 255, 255},
                {0, 0, 0, 255},
                {255, 255, 255, 255},
                {0, 0, 128, 255},
                {16, 132, 208, 255},
                true};
    }
    const Scheme &s = c.gameui; // Steam-era GameUI (SourceScheme) olive look
    return {s.GetColor("BgColor", {76, 88, 68, 255}),
            s.GetColor("BorderBright", {136, 145, 128, 255}),
            s.GetColor("BorderDark", {40, 46, 34, 255}),
            s.GetColor("ListBgColor", {62, 70, 55, 255}),
            s.GetColor("DullWhite", {216, 222, 211, 255}),
            s.GetColor("White", {255, 255, 255, 255}),
            s.GetColor("DisabledFgColor1", {117, 128, 106, 255}),
            s.GetColor("SelectionBG", {255, 155, 0, 255}),
            {255, 255, 255, 255},
            s.GetColor("BorderDark", {40, 46, 34, 255}),
            {0, 0, 0, 255},
            s.GetColor("BorderDark", {40, 46, 34, 255}),
            s.GetColor("BgColor", {76, 88, 68, 255}),
            false};
}

static void bevel(Renderer &r, Rect b, float t, Color tl, Color br) {
    r.FillRect({b.x, b.y, b.w, t}, tl);
    r.FillRect({b.x, b.y, t, b.h}, tl);
    r.FillRect({b.x, b.y + b.h - t, b.w, t}, br);
    r.FillRect({b.x + b.w - t, b.y, t, b.h}, br);
}

static Rect inset(Rect b, float d) {
    return {b.x + d, b.y + d, b.w - 2 * d, b.h - 2 * d};
}

static void raised(Renderer &r, Rect b, float t, const Pal &p, bool down = false) {
    r.FillRect(b, p.bg);
    if (!p.classic) {
        bevel(r, b, t, down ? p.lo : p.hi, down ? p.hi : p.lo);
        return;
    }
    Color dk{0, 0, 0, 255}, lt{223, 223, 223, 255};
    if (down) {
        bevel(r, b, t, dk, dk);
        bevel(r, inset(b, t), t, p.lo, p.lo);
        return;
    } // pressed: flat dark frame
    bevel(r, b, t, lt, dk);
    bevel(r, inset(b, t), t, p.hi, p.lo);
}

static void sunken(Renderer &r, Rect b, float t, const Pal &p, Color fill) {
    r.FillRect(b, fill);
    if (!p.classic) {
        bevel(r, b, t, p.lo, p.hi);
        return;
    }
    bevel(r, b, t, p.lo, p.hi);
    bevel(r, inset(b, t), t, {0, 0, 0, 255}, {223, 223, 223, 255});
}

static void etched(Renderer &r, Rect b, float t, const Pal &p) {
    bevel(r, b, t, p.classic ? p.lo : p.hi, p.classic ? p.hi : p.lo);
    bevel(r, inset(b, t), t, p.classic ? p.hi : p.lo, p.classic ? p.lo : p.hi);
}

static void
checkMark(Renderer &r, Rect b, float t, Color c) { // two strokes: short down-right, long up-right
    float u = b.w / 10;
    for (int i = 0; i < 3; i++) {
        r.FillRect({b.x + u * (2 + i), b.y + u * (4.5f + i), t * 1.6f, t * 1.6f}, c);
    }
    for (int i = 0; i < 6; i++) {
        r.FillRect({b.x + u * (4.5f + i * 0.9f), b.y + u * (7 - i * 0.95f), t * 1.6f, t * 1.6f}, c);
    }
}

static void arrowDown(Renderer &r, Rect b, float t, Color c, bool up) {
    float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f;
    for (int i = 0; i < 4; i++) {
        float w = (7 - 2 * i) * t;
        r.FillRect({cx - w * 0.5f, cy + ((up ? 1.5f - i : i - 1.5f)) * t, w, t}, c);
    }
}

static void drawControl(const Widget &w, Renderer &r, const Context &c) {
    Pal p = palOf(c);
    float sc = w.abs.h > 0 ? w.screen.h / w.abs.h : 1;
    float t = std::max(1.f, std::floor(sc * 0.75f + 0.5f)); // bevel thickness in pixels
    if (w.type == "Dialog") {
        raised(r, w.screen, t, p);
        if (!p.classic) {
            bevel(r, inset(w.screen, t), t, p.hi, p.lo);
        }
        Rect tb{
            w.screen.x + 4 * sc, w.screen.y + 4 * sc, w.screen.w - 8 * sc, 18 * sc}; // title bar
        if (p.classic) {
            int n = 48;
            for (int i = 0; i < n; i++) { // left-to-right gradient
                float f = (float)i / (n - 1);
                Color g{(uint8_t)(p.title0.r + (p.title1.r - p.title0.r) * f),
                        (uint8_t)(p.title0.g + (p.title1.g - p.title0.g) * f),
                        (uint8_t)(p.title0.b + (p.title1.b - p.title0.b) * f),
                        255};
                r.FillRect({tb.x + tb.w * i / n, tb.y, tb.w / n + 1, tb.h}, g);
            }
        }
    } else if (w.type == "Box") { // etched tab page
        etched(r, w.screen, t, p);
    } else if (w.type == "TabButton") {
        Rect b = w.screen;
        if (w.checked) {
            b.y -= 2 * t;
            b.h += 2 * t + t;
        } else {
            b.y += t;
            b.h -= t;
        }
        r.FillRect(b, p.bg);
        bevel(r, b, t, p.hi, p.lo);
        if (w.checked) {
            r.FillRect({b.x + t, b.y + b.h - t, b.w - 2 * t, 2 * t}, p.bg); // joins the page below
        }
        Rect tx = b;
        if (!w.checked) {
            tx.y += 0;
        }
        r.DrawText(w.text, tx, Align::Center, w.checked ? p.bright : p.text, w.fontPx);
    } else if (w.type == "CheckButton") {
        float bs = w.screen.h * 0.62f;
        Rect box{w.screen.x + 2 * sc, w.screen.y + (w.screen.h - bs) * 0.5f, bs, bs};
        sunken(r, box, t, p, p.field);
        if (w.checked) {
            checkMark(r, box, t, p.ink);
        }
        Rect tx = w.screen;
        tx.x += bs * 1.7f;
        tx.w -= bs * 1.7f;
        r.DrawText(w.text, tx, Align::West, w.hover ? p.bright : p.text, w.fontPx);
    } else if (w.type == "Slider") {
        float tw = w.screen.w - kReadoutW * sc, cy = w.screen.y + w.screen.h * 0.5f;
        float f = w.vmax > w.vmin ? (quant(w, w.val) - w.vmin) / (w.vmax - w.vmin) : 0;
        Rect groove{w.screen.x, cy - t * 2, tw, t * 4};
        bevel(r, groove, t, p.lo, p.hi);
        if (p.classic) {
            bevel(
                r, inset(groove, t), t, {0, 0, 0, 255}, {223, 223, 223, 255}); // thin sunken groove
        }
        float thw = w.screen.h * 0.36f, thh = w.screen.h * 0.78f;
        raised(r, {w.screen.x + tw * f - thw * 0.5f, cy - thh * 0.5f, thw, thh}, t, p, w.down);
        std::string txt = w.pct
                              ? std::to_string((int)std::floor(quant(w, w.val) * 100 + 0.5f)) + "%"
                              : fmtNum(quant(w, w.val), w.step > 0 ? w.step : 0.001f);
        r.DrawText(txt,
                   {w.screen.x + tw, w.screen.y, w.screen.w - tw, w.screen.h},
                   Align::East,
                   p.text,
                   w.fontPx);
    } else if (w.type == "ComboBox") {
        sunken(r, w.screen, t, p, p.list);
        float bw = w.screen.h - 2 * t;
        Rect ar{w.screen.x + w.screen.w - bw - t, w.screen.y + t, bw, bw};
        raised(r, ar, t, p, w.open);
        arrowDown(r, ar, t, p.bright, w.open);
        std::string txt = w.items.empty()
                              ? ""
                              : w.items[std::min<size_t>((size_t)w.sel, w.items.size() - 1)].first;
        Rect tx = w.screen;
        tx.x += 6 * sc;
        tx.w -= bw + 10 * sc;
        r.DrawText(txt, tx, Align::West, p.bright, w.fontPx);
    } else if (w.type == "TextEntry") {
        sunken(r, w.screen, t, p, p.list);
        std::string txt = w.mask ? std::string(w.entry.size(), '*') : w.entry;
        float cw = std::max(1.f, w.fontPx * 0.55f);
        txt = tail(txt, (size_t)std::max(1.f, (w.screen.w - 12 * sc) / cw - 1));
        if (w.focus) {
            txt += "|";
        }
        Rect tx = w.screen;
        tx.x += 6 * sc;
        tx.w -= 12 * sc;
        r.DrawText(txt, tx, Align::West, p.bright, w.fontPx);
    }
}

static void drawRec(const Widget &w, Renderer &r, const Context &c, bool isRoot) {
    if (!w.visible) {
        return;
    }
    const Scheme &s = c.scheme;
    Color fg = s.GetColor(w.bright ? "BrightControlText" : "ControlText", {255, 176, 0, 255});
    if (w.type == "Frame" || w.type == "WizardSubPanel" || w.type == "WizardPanel") {
        if (isRoot && w.type == "Frame") {
            r.FillRect(w.screen, s.GetColor("ViewportBG", {0, 0, 0, 200}));
            r.StrokeRect(w.screen, fg);
        }
    } else if (w.gameui &&
               w.type == "MouseOverPanelButton") { // main menu line: just text, white when hovered
        Pal p = palOf(c);
        r.DrawText(w.text, w.screen, Align::West, w.hover ? p.bright : p.text, w.fontPx);
    } else if (w.gameui && w.type == "Button") {
        Pal p = palOf(c);
        float sc = w.abs.h > 0 ? w.screen.h / w.abs.h : 1,
              t = std::max(1.f, std::floor(sc * 0.75f + 0.5f));
        raised(r, w.screen, t, p, w.down || (w.hover && w.enabled && false));
        r.DrawText(w.text, w.screen, w.align, w.hover ? p.bright : p.text, w.fontPx);
    } else if (w.gameui && w.type == "Label") {
        Pal p = palOf(c);
        Color col = (w.name == "Title" && p.classic) ? Color{255, 255, 255, 255}
                                                     : (w.bright ? p.bright : p.text);
        r.DrawText(w.text, w.screen, w.align, col, w.fontPx);
    } else if (w.type == "Button" || w.type == "MouseOverPanelButton") {
        Color bg = w.hover && w.enabled ? s.GetColor("SelectionBG", {255, 176, 0, 100})
                                        : s.GetColor("ButtonBG", {0, 0, 0, 64});
        r.FillRect(w.screen, bg);
        if (w.outline) {
            r.StrokeRect(w.screen, w.hover ? fg : dimOf(fg));
        }
        if (!w.enabled) {
            fg = s.GetColor("DisabledText1", {80, 48, 0, 255});
        } else if (w.hover) {
            fg = s.GetColor("BrightControlText", fg);
        }
        Rect t = w.screen;
        t.x += 6;
        t.w -= 12;
        r.DrawText(w.text, t, w.align, fg, w.fontPx);
    } else if (w.type == "Label") {
        r.DrawText(w.text, w.screen, w.align, fg, w.fontPx);
    } else if (w.type == "ImagePanel" && !w.image.empty()) {
        r.DrawImage(w.image, w.screen);
    } else if (w.type == "Divider") {
        r.FillRect({w.screen.x, w.screen.y, w.screen.w, std::max(1.f, w.screen.h)},
                   s.GetColor("BorderDark", fg));
    } else {
        drawControl(w, r, c);
    }
    for (auto &k : w.kids) {
        drawRec(k, r, c, false);
    }
}

static std::string itemImage(const std::string &cmd) { // buy command -> gfx/vgui file name
    static const char *m[][2] = {{"deagle", "deserteagle"},
                                 {"fn57", "fiveseven"},
                                 {"glock", "glock18"},
                                 {"usp", "usp45"},
                                 {"flash", "flashbang"},
                                 {"hegren", "hegrenade"},
                                 {"sgren", "smokegrenade"},
                                 {"vest", "kevlar"},
                                 {"vesthelm", "kevlar_helmet"},
                                 {"nvg", "nightvision"},
                                 {"nvgs", "nightvision"}};
    for (auto &e : m) {
        if (lower(cmd) == e[0]) {
            return e[1];
        }
    }
    return cmd;
}

static std::string itemDescToken(const std::string &cmd) {
    static const char *m[][2] = {{"vest", "Kevlar"},
                                 {"vesthelm", "KevlarHelmet"},
                                 {"nvgs", "Nightvision"},
                                 {"shield", "Shield"},
                                 {"sgren", "SmokeGrenade"},
                                 {"defuser", "Defuser"},
                                 {"flash", "Flashbang"},
                                 {"hegren", "HEGrenade"}};
    for (auto &e : m) {
        if (lower(cmd) == e[0]) {
            return std::string("Cstrike_") + e[1] + "Description";
        }
    }
    return "";
}

static void drawLines(Renderer &r, const std::string &s, Rect box, Color col, int px) {
    std::stringstream ss(s);
    std::string ln;
    float lh = px * 1.25f;
    while (std::getline(ss, ln)) {
        while (!ln.empty() && (ln[0] == ' ' || ln[0] == ':')) {
            ln.erase(0, 1);
        }
        r.DrawText(ln, {box.x, box.y, box.w, lh}, Align::West, col, px);
        box.y += lh;
    }
}

void Page::Draw(Renderer &r) const {
    if (!ctx_) {
        return;
    }
    if (menuMode_ && !bg_.empty()) { // original tile map, stretched like the real game
        float sx = sw_ / bgW_, sy = sh_ / bgH_;
        for (auto &t : bg_) {
            r.DrawImage(t.path, {t.x * sx, t.y * sy, 256 * sx, 256 * sy});
        }
    }
    drawRec(root_, r, *ctx_, true);
    if (openCombo_) {
        DrawComboList(r);
    }
    if (!hov_ || !hov_->hasCost) {
        return;
    }
    const Widget *panel = nullptr; // the page's own ItemInfo rect
    for (auto &k : root_.kids) {
        if (k.name == "ItemInfo" && k.abs.x < 640) {
            panel = &k;
        }
    }
    if (!panel) {
        return;
    }
    const Scheme &s = ctx_->scheme;
    Color fg = s.GetColor("BrightControlText", {255, 176, 0, 255});
    float sc = sh_ / 480.f, w = std::min(panel->abs.w, 640 - panel->abs.x) * sc;
    int px = s.FontTall("Default", sh_);
    Rect p{panel->screen.x, panel->screen.y, w, panel->screen.h};
    std::string img =
        "gfx/vgui/" + itemImage(hov_->command) + ".tga"; // 256x64 weapons, 256x128 equipment
    int iw = 256, ih = itemDescToken(hov_->command).empty() ? 64 : 128;
    r.ImageSize(img, iw, ih);
    float imgW = std::min(w, iw * sc), imgH = imgW * ih / iw;
    r.DrawImage(img, {p.x, p.y, imgW, imgH});
    float y = p.y + imgH + px * 0.5f;
    std::string name = hov_->text;
    size_t sp = name.find(' ');
    if (!name.empty() && isdigit((unsigned char)name[0]) && sp != std::string::npos) {
        name.erase(0, sp + 1);
    }
    r.DrawText(name, {p.x, y, w, px * 1.3f}, Align::West, fg, px);
    y += px * 1.6f;
    r.DrawText("$" + std::to_string(hov_->cost), {p.x, y, w, px * 1.3f}, Align::West, fg, px);
    y += px * 1.8f;
    std::string tok = itemDescToken(hov_->command);
    if (!tok.empty()) {
        drawLines(r, ctx_->loc.Get(tok), {p.x, y, w, p.h}, s.GetColor("ControlText", fg), px);
    }
}

static Widget *hit(Widget &w, float x, float y) {
    if (!w.visible) {
        return nullptr;
    }
    for (auto it = w.kids.rbegin(); it != w.kids.rend(); ++it) {
        if (Widget *h = hit(*it, x, y)) {
            return h;
        }
    }
    if (w.Interactive() && x >= w.screen.x && x < w.screen.x + w.screen.w && y >= w.screen.y &&
        y < w.screen.y + w.screen.h) {
        return &w;
    }
    return nullptr;
}

static Widget *findKey(Widget &w, char c) {
    for (auto &k : w.kids) {
        if (Widget *h = findKey(k, c)) {
            return h;
        }
    }
    return (w.hotkey == c && w.Clickable()) ? &w : nullptr;
}

bool Page::Key(char c, const std::function<void(const Action &)> &onAction) {
    if (focus_ || openCombo_) {
        return false; // typing into a text box / dropdown is open
    }
    Widget *w = findKey(root_, c);
    if (!w) {
        return false;
    }
    Rect r = w->screen;
    Pointer(r.x + 1, r.y + 1, true, nullptr);
    Pointer(r.x + 1, r.y + 1, false, onAction);
    return true;
}

static void markClean(Widget &w);

static void clearHover(Widget &w) {
    w.hover = false;
    for (auto &k : w.kids) {
        clearHover(k);
    }
}

bool Page::Pointer(float px,
                   float py,
                   bool pressed,
                   const std::function<void(const Action &)> &onAction) {
    if (openCombo_) {
        return ComboPointer(px, py, pressed);
    }
    clearHover(root_);
    Widget *h = hit(root_, px, py);
    if (h) {
        h->hover = true;
    }
    hov_ = h;
    if (pressed) {
        if (!isDown_) { // first touch-down: remember what was hit
            isDown_ = true;
            downOn_ = h;
            if (!h && root_.type == "Dialog") { // grab the title bar to drag the window
                float s = sh_ / 480.f;
                if (px >= root_.screen.x + 4 * s && px < root_.screen.x + root_.screen.w - 4 * s &&
                    py >= root_.screen.y + 4 * s && py < root_.screen.y + 22 * s) {
                    dragging_ = true;
                    dragX_ = px;
                    dragY_ = py;
                }
            }
            if (h && h->type == "Slider") {
                SetSliderFromX(*h, px);
            }
        } else if (dragging_) { // move the window, keep it on screen
            float s = sh_ / 480.f;
            root_.local.x =
                std::max(0.f, std::min(640 - root_.local.w, root_.local.x + (px - dragX_) / s));
            root_.local.y =
                std::max(0.f, std::min(480 - root_.local.h, root_.local.y + (py - dragY_) / s));
            dragX_ = px;
            dragY_ = py;
            Layout(sw_, sh_);
            return true;
        } else if (downOn_ && downOn_->type == "Slider") { // finger moved: drag the slider
            SetSliderFromX(*downOn_, px);
        }
        if (downOn_) {
            downOn_->down = true;
        }
        return downOn_ != nullptr;
    }
    bool wasDown = isDown_;
    isDown_ = false;
    if (dragging_) {
        dragging_ = false;
        return true;
    }
    Widget *d = downOn_;
    downOn_ = nullptr;
    if (d) {
        d->down = false;
    }
    if (wasDown && focus_ && !(d && d == h && d->type == "TextEntry")) {
        focus_->focus = false;
        focus_ = nullptr;
    }
    if (!d || d != h) {
        return d != nullptr;
    }
    if (d->type == "Slider") {
        SetSliderFromX(*d, px);
        return true;
    }
    if (d->type == "CheckButton") {
        d->checked = !d->checked;
        return true;
    }
    if (d->type == "TabButton") {
        SetTab(d->sel);
        return true;
    }
    if (d->type == "TextEntry") {
        if (focus_ && focus_ != d) {
            focus_->focus = false;
        }
        focus_ = d;
        d->focus = true;
        return true;
    }
    if (d->type == "ComboBox") {
        if (d->items.empty()) {
            return true;
        }
        openCombo_ = d;
        d->open = true;
        int vis;
        ComboList(*d, vis);
        comboTop_ = std::max(0, std::min((int)d->items.size() - vis, d->sel - vis / 2));
        comboHover_ = -1;
        comboDown_ = false;
        return true;
    }
    if (!onAction) {
        return true;
    }
    std::string l = lower(d->command);
    if (l == "dlg_apply" || l == "dlg_ok" || l == "dlg_start") {
        Action a;
        a.kind = Action::Submit;
        a.cmd = l.substr(4);
        a.values = Values(changedOnly_);
        if (l != "dlg_start") {
            markClean(root_);
        }
        onAction(a);
        if (l == "dlg_ok") {
            Action cl;
            cl.kind = Action::Close;
            cl.cmd = "vguicancel";
            onAction(cl);
        }
        return true;
    }
    Action a;
    a.cmd = d->command;
    a.cost = d->cost;
    a.isBuyItem = d->hasCost;
    if (l.rfind("resource/", 0) == 0) {
        a.kind = Action::OpenPanel;
        a.panel = a.cmd;
    } else if (l == "vguicancel") {
        a.kind = Action::Close;
    }
    onAction(a);
    return true;
}

static void markClean(Widget &w) {
    for (auto &k : w.kids) {
        if (!k.cvar.empty()) {
            k.initial = valueOf(k);
        }
        markClean(k);
    }
}

// ---------------- dialogs ----------------
void Page::Reset() {
    root_ = Widget{};
    hov_ = nullptr;
    downOn_ = nullptr;
    focus_ = nullptr;
    openCombo_ = nullptr;
    isDown_ = false;
    dragging_ = false;
    changedOnly_ = false;
    activeTab_ = 0;
    comboDown_ = false;
    comboTop_ = 0;
    comboHover_ = -1;
}

void Page::SetSliderFromX(Widget &w, float px) {
    float sc = w.abs.w > 0 ? w.screen.w / w.abs.w : 1, tw = w.screen.w - kReadoutW * sc;
    if (tw <= 1) {
        return;
    }
    float t = std::max(0.f, std::min(1.f, (px - w.screen.x) / tw));
    w.val = quant(w, w.vmin + t * (w.vmax - w.vmin));
}

static void applyTab(Widget &w, int active) {
    for (auto &k : w.kids) {
        if (k.tab >= 0) {
            k.visible = (k.tab == active);
        }
        if (k.type == "TabButton") {
            k.checked = (k.sel == active);
        }
        applyTab(k, active);
    }
}

void Page::SetTab(int t) {
    if (focus_) {
        focus_->focus = false;
        focus_ = nullptr;
    }
    if (openCombo_) {
        openCombo_->open = false;
        openCombo_ = nullptr;
    }
    activeTab_ = t;
    applyTab(root_, t);
}

Rect Page::ComboList(const Widget &c, int &vis) const {
    vis = (int)std::min<size_t>(c.items.size(), 7);
    float h = c.screen.h * vis, y = c.screen.y + c.screen.h;
    if (y + h > sh_) {
        y = c.screen.y - h; // not enough room below: open upward
    }
    return {c.screen.x, y, c.screen.w, h};
}

bool Page::ComboPointer(float px, float py, bool pressed) {
    Widget &c = *openCombo_;
    int vis;
    Rect L = ComboList(c, vis);
    float rowH = c.screen.h;
    int n = (int)c.items.size();
    bool inside = px >= L.x && px < L.x + L.w && py >= L.y && py < L.y + L.h;
    comboHover_ = inside ? comboTop_ + (int)((py - L.y) / rowH) : -1;
    if (pressed) {
        if (!comboDown_) {
            comboDown_ = true;
            comboY_ = py;
            comboMoved_ = false;
            comboAccum_ = comboTravel_ = 0;
            comboStartInside_ = inside;
        } else if (comboStartInside_) { // drag the list like a touch scroll view
            float dy = comboY_ - py;
            comboY_ = py;
            comboAccum_ += dy;
            comboTravel_ += std::fabs(dy);
            if (comboTravel_ > rowH * 0.4f) {
                comboMoved_ = true;
            }
            while (comboAccum_ >= rowH) {
                comboTop_++;
                comboAccum_ -= rowH;
            }
            while (comboAccum_ <= -rowH) {
                comboTop_--;
                comboAccum_ += rowH;
            }
            comboTop_ = std::max(0, std::min(n - vis, comboTop_));
        }
        return true;
    }
    if (!comboDown_) {
        return true; // hover only
    }
    comboDown_ = false;
    if (comboMoved_) {
        return true; // a drag only scrolls: keep the list open
    }
    if (comboStartInside_ && inside) {
        c.sel = std::max(0, std::min(n - 1, comboTop_ + (int)((py - L.y) / rowH)));
    }
    c.open = false;
    openCombo_ = nullptr;
    comboHover_ = -1;
    return true;
}

void Page::Wheel(int notches) {
    if (!openCombo_) {
        return;
    }
    int vis;
    ComboList(*openCombo_, vis);
    comboTop_ = std::max(0, std::min((int)openCombo_->items.size() - vis, comboTop_ - notches));
}

void Page::DrawComboList(Renderer &r) const {
    const Widget &c = *openCombo_;
    int vis;
    Rect L = ComboList(c, vis);
    Pal p = palOf(*ctx_);
    float rowH = c.screen.h, sc = c.abs.h > 0 ? c.screen.h / c.abs.h : 1,
          t = std::max(1.f, std::floor(sc * 0.75f + 0.5f));
    int n = (int)c.items.size();
    r.FillRect(L, p.list);
    bevel(r, L, t, {0, 0, 0, 255}, {0, 0, 0, 255});
    for (int i = 0; i < vis; i++) {
        int idx = comboTop_ + i;
        Rect row{L.x + t, L.y + i * rowH, L.w - 2 * t, rowH};
        bool on = idx == comboHover_ || (comboHover_ < 0 && idx == c.sel);
        if (on) {
            r.FillRect(row, p.sel);
        }
        Rect tx = row;
        tx.x += 5 * sc;
        tx.w -= 12 * sc;
        r.DrawText(c.items[idx].first, tx, Align::West, on ? p.selText : p.bright, c.fontPx);
    }
    if (n > vis) {
        float th = L.h * vis / n,
              ty = L.y + (L.h - th) * (n - vis > 0 ? (float)comboTop_ / (n - vis) : 0);
        raised(r, {L.x + L.w - 8 * sc, ty, 7 * sc, th}, t, p);
    }
}

bool Page::Text(const std::string &s) {
    if (!focus_) {
        return false;
    }
    for (unsigned char ch : s) {
        if (ch < 0x20 || ch == 0x7F) {
            continue;
        }
        if (focus_->numeric && !isdigit(ch)) {
            continue;
        }
        if ((int)focus_->entry.size() >= focus_->maxLen) {
            break;
        }
        focus_->entry += (char)ch;
    }
    return true;
}

bool Page::Backspace() {
    if (!focus_) {
        return false;
    }
    std::string &e = focus_->entry;
    while (!e.empty() && ((uint8_t)e.back() & 0xC0) == 0x80) {
        e.pop_back();
    }
    if (!e.empty()) {
        e.pop_back();
    }
    return true;
}

bool Page::Enter() {
    if (!focus_) {
        return false;
    }
    focus_->focus = false;
    focus_ = nullptr;
    return true;
}

static void collectRec(const Widget &w,
                       std::vector<std::pair<std::string, std::string>> &out,
                       bool changedOnly) {
    for (auto &k : w.kids) {
        if (!k.cvar.empty()) {
            std::string v = valueOf(k);
            if (!changedOnly || v != k.initial) {
                out.emplace_back(k.cvar, v);
            }
        }
        collectRec(k, out, changedOnly);
    }
}

std::vector<std::pair<std::string, std::string>> Page::Values(bool changedOnly) const {
    std::vector<std::pair<std::string, std::string>> out;
    collectRec(root_, out, changedOnly);
    return out;
}

namespace {
// string from gameui_english.txt, or our English text when the token isn't there
std::string T(const Context &c, const char *tok, const char *def) {
    std::string k = std::string("#") + tok, v = c.loc.Get(k);
    return v == k ? std::string(def) : v;
}

std::string
trimLabel(std::string s) { // "MP3 volume *" -> "MP3 volume", "Max. Players:" -> "Max. Players"
    while (!s.empty() && (s.back() == ' ' || s.back() == '*' || s.back() == ':')) {
        s.pop_back();
    }
    return s;
}

void initFromCvar(const Context &c, Widget &w, const std::string &def) {
    std::string cur = c.cvarGet ? c.cvarGet(w.cvar) : "";
    if (cur.empty()) {
        cur = def;
    }
    if (w.type == "Slider") {
        w.val = quant(w, (float)atof(cur.c_str()));
    } else if (w.type == "CheckButton") {
        float on = (float)atof(w.onVal.c_str()), v = (float)atof(cur.c_str());
        w.checked = on < 0 ? v < 0 : on == 0 ? v == 0 : v != 0; // m_pitch: checked when negative
        if (w.onVal != "1" && w.onVal[0] != '-' && w.onVal != "0") {
            w.checked = cur == w.onVal; // string-valued cvars
        }
    } else if (w.type == "ComboBox") {
        w.sel = 0;
        for (size_t i = 0; i < w.items.size(); i++) {
            const std::string &v = w.items[i].second;
            if (v == cur ||
                (!v.empty() && isdigit((unsigned char)v[0]) && !cur.empty() &&
                 isdigit((unsigned char)cur[0]) && atof(v.c_str()) == atof(cur.c_str()))) {
                w.sel = (int)i;
                break;
            }
        }
    } else {
        w.entry = cur;
    }
    w.initial = valueOf(w);
}

struct Dlg {
    Context &c;
    Widget &root;
    float lx, lw, cx, cw, y = 0, pitch = 30, ctlH = 22;
    int tab = 0;

    Widget make(const char *type, float x, float yy, float w) {
        Widget k;
        k.gameui = true;
        k.type = type;
        k.local = {x, yy, w, ctlH};
        k.font = "Default";
        k.tab = tab;
        return k;
    }

    void header(const std::string &t) {
        Widget k = make("Label", lx, y, cx + cw - lx);
        k.text = t;
        k.bright = true;
        root.kids.push_back(std::move(k));
        y += pitch;
    }

    void rowLabel(const std::string &t) {
        Widget k = make("Label", lx, y, lw);
        k.text = t;
        root.kids.push_back(std::move(k));
    }

    void check(
        const std::string &t, const char *cvar, const char *on, const char *off, const char *def) {
        Widget k = make("CheckButton", lx, y, cx + cw - lx);
        k.text = t;
        k.cvar = cvar;
        k.onVal = on;
        k.offVal = off;
        initFromCvar(c, k, def);
        root.kids.push_back(std::move(k));
        y += pitch;
    }

    void slider(const std::string &t,
                const char *cvar,
                float mn,
                float mx,
                float step,
                const char *def,
                bool pct = false) {
        rowLabel(t);
        Widget k = make("Slider", cx, y, cw);
        k.cvar = cvar;
        k.vmin = mn;
        k.vmax = mx;
        k.step = step;
        k.pct = pct;
        initFromCvar(c, k, def);
        root.kids.push_back(std::move(k));
        y += pitch;
    }

    void combo(const std::string &t,
               const char *cvar,
               std::vector<std::pair<std::string, std::string>> items,
               const char *def) {
        rowLabel(t);
        Widget k = make("ComboBox", cx, y, cw);
        k.cvar = cvar;
        k.items = std::move(items);
        initFromCvar(c, k, def);
        root.kids.push_back(std::move(k));
        y += pitch;
    }

    void text(const std::string &t,
              const char *cvar,
              const char *def,
              int maxLen,
              bool numeric = false,
              bool mask = false) {
        rowLabel(t);
        Widget k = make("TextEntry", cx, y, cw);
        k.cvar = cvar;
        k.maxLen = maxLen;
        k.numeric = numeric;
        k.mask = mask;
        initFromCvar(c, k, def);
        root.kids.push_back(std::move(k));
        y += pitch;
    }
};

// Frame + title + tab strip + content box + bottom buttons. Returns the first content row's y.
void dialogFrame(Context &ctx,
                 Widget &root,
                 const std::string &name,
                 Rect r,
                 const std::string &title,
                 const std::vector<std::string> &tabs,
                 const std::vector<std::pair<std::string, std::string>> &buttons) {
    root.type = "Dialog";
    root.name = name;
    root.local = r;
    root.font = "Default";
    root.gameui = true;
    Widget t;
    t.gameui = true;
    t.type = "Label";
    t.name = "Title";
    t.text = title;
    t.bright = true;
    t.font = "Default";
    t.local = {8, 4, r.w - 40, 18};
    root.kids.push_back(std::move(t));
    float tw = (r.w - 28) / tabs.size();
    for (size_t i = 0; i < tabs.size(); i++) {
        Widget b;
        b.gameui = true;
        b.type = "TabButton";
        b.name = "Tab" + std::to_string(i);
        b.text = tabs[i];
        b.sel = (int)i;
        b.checked = i == 0;
        b.font = "Default";
        b.local = {14 + tw * i, 34, tw - 3, 22};
        root.kids.push_back(std::move(b));
    }
    Widget box;
    box.gameui = true;
    box.type = "Box";
    box.name = "Content";
    box.local = {14, 56, r.w - 28, r.h - 56 - 46};
    root.kids.push_back(std::move(box));
    Widget cx;
    cx.gameui = true;
    cx.type = "Button";
    cx.name = "Close";
    cx.text = "X";
    cx.command = "vguicancel";
    cx.align = Align::Center;
    cx.font = "Default";
    cx.local = {r.w - 24, 6, 16, 14};
    root.kids.push_back(std::move(cx)); // title-bar close button
    float bw = 78, gap = 8, x = r.w - 14 - buttons.size() * bw - (buttons.size() - 1) * gap;
    for (auto &bt : buttons) {
        Widget b;
        b.gameui = true;
        b.type = "Button";
        b.name = bt.second;
        b.text = bt.first;
        b.command = bt.second;
        b.align = Align::Center;
        b.font = "Default";
        b.outline = true;
        b.local = {x, r.h - 36, bw, 24};
        x += bw + gap;
        root.kids.push_back(std::move(b));
    }
    (void)ctx;
}
} // namespace

bool Page::LoadOptions(Context &ctx) {
    ctx_ = &ctx;
    menuMode_ = false;
    Reset();
    changedOnly_ = true;
    dialogFrame(ctx,
                root_,
                "OptionsDialog",
                {90, 90, 460, 300},
                T(ctx, "GameUI_Options", "Options"),
                {T(ctx, "GameUI_Mouse", "Mouse"),
                 T(ctx, "GameUI_Audio", "Audio"),
                 T(ctx, "GameUI_Video", "Video"),
                 T(ctx, "GameUI_Voice", "Voice"),
                 T(ctx, "GameUI_AdvancedNoEllipsis", "Advanced")},
                {{T(ctx, "GameUI_OK", "OK"), "dlg_ok"},
                 {T(ctx, "GameUI_Cancel", "Cancel"), "vguicancel"},
                 {T(ctx, "GameUI_Apply", "Apply"), "dlg_apply"}});
    Dlg d{ctx, root_, 28, 200, 235, 195};
    auto next = [&](int tab) {
        d.tab = tab;
        d.y = 66;
    };
    next(0); // Mouse
    d.slider(
        T(ctx, "GameUI_MouseSensitivity", "Mouse sensitivity"), "sensitivity", 1, 20, 0.5f, "3");
    d.check(T(ctx, "GameUI_ReverseMouse", "Reverse mouse"), "m_pitch", "-0.022", "0.022", "0.022");
    d.check(T(ctx, "GameUI_MouseFilter", "Mouse filter"), "m_filter", "1", "0", "0");
    d.check(T(ctx, "GameUI_RawInput", "Raw mouse input"), "m_rawinput", "1", "0", "1");
    next(1); // Audio
    d.slider(T(ctx, "GameUI_SoundEffectVolume", "Sound effects volume"),
             "volume",
             0,
             1,
             0.05f,
             "0.8",
             true);
    d.slider(
        trimLabel(T(ctx, "GameUI_MP3Volume", "MP3 volume")), "MP3Volume", 0, 1, 0.05f, "0.8", true);
    d.combo(T(ctx, "GameUI_SoundQuality", "Sound quality"),
            "hisound",
            {{T(ctx, "GameUI_High", "High"), "1"}, {T(ctx, "GameUI_Low", "Low"), "0"}},
            "1");
    next(2); // Video
    d.slider(T(ctx, "GameUI_Brightness", "Brightness"), "brightness", 0, 3, 0.05f, "1");
    d.slider(T(ctx, "GameUI_Gamma", "Gamma"), "gamma", 1.8f, 3, 0.05f, "2.5");
    d.check(T(ctx, "GameUI_DetailTextures", "Detail Textures"), "r_detailtextures", "1", "0", "1");
    d.check(T(ctx, "GameUI_HighModels", "Use high quality models"), "cl_himodels", "1", "0", "1");
    d.check(T(ctx, "GameUI_VSync", "Wait for vertical sync"), "gl_vsync", "1", "0", "1");
    next(3); // Voice
    d.check(
        T(ctx, "GameUI_EnableVoice", "Enable voice in this game"), "voice_enable", "1", "0", "1");
    d.slider(
        T(ctx, "GameUI_ReceiveVolume", "Receive Volume"), "voice_scale", 0, 1, 0.05f, "1", true);
    d.slider(T(ctx, "GameUI_MicrophoneVolume", "Microphone Volume"),
             "voice_micvolume",
             0,
             1,
             0.05f,
             "1",
             true);
    next(4); // Advanced
    d.header(T(ctx, "GameUI_CrosshairDescription", "Crosshair appearance"));
    d.combo("Size",
            "cl_crosshair_size",
            {{T(ctx, "GameUI_Auto", "Auto-size"), "auto"},
             {T(ctx, "GameUI_Small", "Small"), "small"},
             {T(ctx, "GameUI_Medium", "Medium"), "medium"},
             {T(ctx, "GameUI_Large", "Large"), "large"}},
            "auto");
    d.combo("Color",
            "cl_crosshair_color",
            {{"Green", "50 250 50"},
             {"Red", "250 50 50"},
             {"Blue", "50 50 250"},
             {"Yellow", "250 250 50"},
             {"Light blue", "50 250 250"}},
            "50 250 50");
    d.check(T(ctx, "GameUI_Translucent", "Translucent"), "cl_crosshair_translucent", "1", "0", "0");
    d.check(T(ctx, "GameUI_CrosshairDynamic", "Dynamic"), "cl_dynamiccrosshair", "1", "0", "1");
    SetTab(0);
    return true;
}

bool Page::LoadCreateGame(Context &ctx,
                          const std::vector<std::string> &maps,
                          const std::vector<std::pair<std::string, std::string>> &modes) {
    ctx_ = &ctx;
    menuMode_ = false;
    Reset();
    changedOnly_ = false;
    dialogFrame(ctx,
                root_,
                "CreateMultiplayerGameDialog",
                {110, 90, 420, 300},
                T(ctx, "GameUI_CreateServer", "Create Server"),
                {T(ctx, "GameUI_Game", "Game"), "Bots"},
                {{T(ctx, "GameUI_Start", "Start"), "dlg_start"},
                 {T(ctx, "GameUI_Cancel", "Cancel"), "vguicancel"}});
    Dlg d{ctx, root_, 28, 160, 195, 195};
    d.tab = 0;
    d.y = 66;
    d.text(T(ctx, "GameUI_ServerName", "Server name"), "hostname", "Counter Droid Server", 48);
    std::vector<std::pair<std::string, std::string>> mapItems{
        {T(ctx, "GameUI_RandomMap", "< Random Map >"), "random"}};
    for (auto &m : maps) {
        mapItems.emplace_back(m, m);
    }
    std::string defMap = maps.empty() ? "random" : maps[0];
    // combo() reads the "map" cvar and falls back to the first real map
    d.combo(T(ctx, "GameUI_Map", "Map"), "map", std::move(mapItems), defMap.c_str());
    if (!modes.empty()) {
        d.combo("Mode", "gamemode", modes, modes[0].second.c_str());
    }
    d.slider(trimLabel(T(ctx, "GameUI_MaxPlayers", "Max. Players")), "maxplayers", 2, 32, 1, "16");
    d.text(T(ctx, "GameUI_Password", "Password"), "sv_password", "", 32, false, true);
    d.tab = 1;
    d.y = 66;
    d.slider("Number of bots", "bot_quota", 0, 32, 1, "10");
    d.combo("Difficulty",
            "bot_difficulty",
            {{T(ctx, "GameUI_Easy", "Easy"), "0"},
             {T(ctx, "GameUI_Medium", "Medium"), "1"},
             {T(ctx, "GameUI_Hard", "Hard"), "2"},
             {"Expert", "3"}},
            "1");
    d.combo("Bots join team",
            "bot_join_team",
            {{"Any", "any"}, {"Counter-Terrorist", "ct"}, {"Terrorist", "t"}},
            "any");
    d.check("Fill server with bots", "bot_quota_mode", "fill", "normal", "normal");
    d.check("Bots use knives only", "bot_knives_only", "1", "0", "0");
    SetTab(0);
    return true;
}

// ---------------- main menu + dialogs ----------------
bool MainMenu::Init(Context &ctx, bool inGame, bool singlePlayer, bool uppercase) {
    ctx_ = &ctx;
    dialog_.reset();
    return main_.LoadGameMenu(ctx, inGame, singlePlayer, uppercase);
}

void MainMenu::Layout(int w, int h) {
    sw_ = w;
    sh_ = h;
    main_.Layout(w, h);
    if (dialog_) {
        dialog_->Layout(w, h);
    }
}

void MainMenu::Draw(Renderer &r) const {
    main_.Draw(r);
    if (!dialog_) {
        return;
    }
    r.FillRect({0, 0, (float)sw_, (float)sh_},
               Color{0, 0, 0, 150}); // dim the menu behind the dialog
    dialog_->Draw(r);
}

bool MainMenu::Pointer(float x,
                       float y,
                       bool pressed,
                       const std::function<void(const Action &)> &onAction) {
    if (dialog_) { // modal: the menu behind gets no input
        bool closed = false;
        bool used = dialog_->Pointer(x, y, pressed, [&](const Action &a) {
            if (a.kind == Action::Close) {
                closed = true;
            } else if (onAction) {
                onAction(a);
            }
        });
        if (closed) {
            dialog_.reset(); // after Pointer returns: the page must outlive its own callback
        }
        return used || true;
    }
    return main_.Pointer(x, y, pressed, [&](const Action &a) {
        std::string l = lower(a.cmd);
        if (a.kind == Action::Engine &&
            (l == "openoptionsdialog" || l == "opencreatemultiplayergamedialog")) {
            dialog_ = std::make_unique<Page>();
            if (l == "openoptionsdialog") {
                dialog_->LoadOptions(*ctx_);
            } else {
                dialog_->LoadCreateGame(*ctx_, maps_, modes_);
            }
            dialog_->Layout(sw_, sh_);
        } else if (onAction) {
            onAction(a);
        }
    });
}

// ---------------- in-game menus ----------------
void InGameMenus::SetMoney(int m) {
    money_ = m;
    for (auto &p : stack_) {
        p->SetMoney(m);
    }
}

void InGameMenus::Layout(int w, int h) {
    sw_ = w;
    sh_ = h;
    for (auto &p : stack_) {
        p->Layout(w, h);
    }
}

bool InGameMenus::Push(const std::string &res) {
    auto p = std::make_unique<Page>();
    if (!p->Load(*ctx_, res, team_ == 1 ? "TER" : team_ == 2 ? "CT" : "")) {
        return false;
    }
    p->Layout(sw_, sh_);
    p->SetMoney(money_);
    stack_.push_back(std::move(p));
    return true;
}

bool InGameMenus::Open(const std::string &res) {
    stack_.clear();
    return Push(res);
}

bool InGameMenus::Back() {
    if (stack_.empty()) {
        return false;
    }
    stack_.pop_back();
    return true;
}

void InGameMenus::Handle(const std::vector<Action> &acts,
                         const std::function<void(const Action &)> &onAction) {
    for (auto &a : acts) { // run after Page::Pointer returned, so pages can be replaced safely
        std::string l = lower(a.cmd);
        if (a.kind == Action::Close) {
            Close();
            return;
        }
        if (a.kind == Action::OpenPanel) {
            Push(a.panel);
            continue;
        }
        if (onAction) {
            onAction(a);
        }
        if (a.isBuyItem || l == "autobuy" || l == "rebuy") {
            Close();
            return;
        }
        if (l.rfind("jointeam", 0) == 0) {
            int n = atoi(l.c_str() + 8);
            Close();
            if (n == 1 || n == 2) {
                team_ = n;
                Open("Resource/UI/Classmenu.res");
            }
            return;
        }
        if (l.rfind("joinclass", 0) == 0) {
            Close();
            return;
        }
    }
}

bool InGameMenus::Pointer(float x,
                          float y,
                          bool pressed,
                          const std::function<void(const Action &)> &onAction) {
    if (stack_.empty()) {
        return false;
    }
    std::vector<Action> acts;
    stack_.back()->Pointer(x, y, pressed, [&](const Action &a) { acts.push_back(a); });
    Handle(acts, onAction);
    return true;
}

bool InGameMenus::Key(char c, const std::function<void(const Action &)> &onAction) {
    if (stack_.empty()) {
        return false;
    }
    std::vector<Action> acts;
    stack_.back()->Key(c, [&](const Action &a) { acts.push_back(a); });
    Handle(acts, onAction);
    return true;
}

} // namespace csui
