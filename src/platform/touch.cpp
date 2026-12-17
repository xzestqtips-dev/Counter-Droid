#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_TGA
#include "stb_image.h"
#include "platform/gamefs.h"
#include "platform/touch.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

static std::vector<std::string> tokenize(const std::string& line) {
    std::vector<std::string> t;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && isspace((unsigned char)line[i])) {
            ++i;
        }
        if (i >= line.size()) {
            break;
        }
        if (line[i] == '"') {
            size_t j = line.find('"', i + 1);
            if (j == std::string::npos) {
                j = line.size();
            }
            t.push_back(line.substr(i + 1, j - i - 1));
            i = j + 1;
        } else {
            size_t j = i;
            while (j < line.size() && !isspace((unsigned char)line[j])) {
                ++j;
            }
            t.push_back(line.substr(i, j - i));
            i = j;
        }
    }
    return t;
}

bool TouchControls::loadLayoutText(const char* cfg) {
    buttons_.clear();
    joyIdx_ = moveIdx_ = lookIdx_ = -1;
    std::istringstream in(cfg);
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("//", 0) == 0) {
            continue;
        }
        auto t = tokenize(line);
        if (t.empty()) {
            continue;
        }
        if (t[0] == "touch_removeall") {
            buttons_.clear();
            continue;
        }
        if (t[0] != "touch_addbutton" || t.size() < 8) {
            continue;
        }
        Button b;
        b.name = t[1];
        b.tex = t[2];
        b.cmd = t[3];
        b.x1 = std::stof(t[4]);
        b.y1 = std::stof(t[5]);
        b.x2 = std::stof(t[6]);
        b.y2 = std::stof(t[7]);
        if (t.size() >= 12) {
            b.r = std::stoi(t[8]);
            b.g = std::stoi(t[9]);
            b.b = std::stoi(t[10]);
            b.a = std::stoi(t[11]);
        }
        if (t.size() >= 13) {
            b.flags = std::stoi(t[12]);
        }
        if (t.size() >= 14) {
            b.aspect = std::stof(t[13]);
        }
        if (b.cmd == "_look") {
            b.kind = Kind::Look;
        } else if (b.cmd == "_move") {
            b.kind = Kind::Move;
        } else if (b.cmd == "_joy") {
            b.kind = Kind::Joy;
        }
        buttons_.push_back(b);
    }
    for (int i = 0; i < (int)buttons_.size(); ++i) {
        if (buttons_[i].kind == Kind::Joy) {
            joyIdx_ = i;
        }
        if (buttons_[i].kind == Kind::Move) {
            moveIdx_ = i;
        }
        if (buttons_[i].kind == Kind::Look) {
            lookIdx_ = i;
        }
    }
    setScreen((int)scrW_, (int)scrH_);
    return !buttons_.empty();
}

bool TouchControls::loadLayoutFile(const std::string& path) {
    size_t n = 0;
    char* data = (char*)gfs::load(path.c_str(), &n);
    if (!data) {
        SDL_Log("touch layout not found: %s", path.c_str());
        return false;
    }
    std::string s(data, n);
    SDL_free(data);
    return loadLayoutText(s.c_str());
}

void TouchControls::setScreen(int w, int h) {
    scrW_ = (float)w;
    scrH_ = (float)h;
    for (auto& b : buttons_) {
        float w01 = b.x2 - b.x1, h01 = b.y2 - b.y1;

        if (b.aspect > 0 && b.kind == Kind::Button) {
            h01 = w01 * scrW_ / scrH_ * b.aspect;
        }
        b.px = {b.x1 * scrW_, b.y1 * scrH_, w01 * scrW_, h01 * scrH_};
        if (b.kind == Kind::Button || b.kind == Kind::Joy) {
            const float dx = b.px.w * (1.f - kButtonScale), dy = b.px.h * (1.f - kButtonScale);
            b.px = {b.px.x + dx * .5f, b.px.y + dy * .5f, b.px.w - dx, b.px.h - dy};
        }
    }
}

static SDL_Texture* loadPng(SDL_Renderer* r, const std::string& path) {
    size_t n = 0;
    void* data = gfs::load(path.c_str(), &n);
    if (!data) {
        return nullptr;
    }
    int w, h, ch;
    unsigned char* px = stbi_load_from_memory((const unsigned char*)data, (int)n, &w, &h, &ch, 4);
    SDL_free(data);
    if (!px) {
        return nullptr;
    }
    SDL_Surface* s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, px, w * 4);
    SDL_Texture* t = s ? SDL_CreateTextureFromSurface(r, s) : nullptr;
    if (s) {
        SDL_DestroySurface(s);
    }
    stbi_image_free(px);
    if (t) {
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    }
    return t;
}

void TouchControls::loadTextures(SDL_Renderer* r, const std::string& dir) {
    std::unordered_map<std::string, SDL_Texture*> cache;
    for (auto& b : buttons_) {
        std::string base = b.tex.substr(
            b.tex.find_last_of('/') == std::string::npos ? 0 : b.tex.find_last_of('/') + 1);
        if (base.empty()) {
            continue;
        }
        auto it = cache.find(base);
        if (it == cache.end()) {
            it = cache.emplace(base, loadPng(r, dir + base + ".png")).first;
        }
        b.texture = it->second;
        if (b.kind == Kind::Joy) {
            joyTex_ = b.texture;
        }
    }
    if (!joyTex_) {
        auto it = cache.find("joy");
        if (it == cache.end()) {
            it = cache.emplace("joy", loadPng(r, dir + "joy.png")).first;
        }
        joyTex_ = it->second;
    }
    textures_owned_ = cache;
}

void TouchControls::loadWeaponIcons(SDL_Renderer* r, const std::string& dir) {
    static const char* names[] = {
        "ak47",      "aug",   "awp",          "butterfly", "deagle", "flashbang", "glock18",
        "hegrenade", "knife", "m249",         "m3",        "m4a1",   "mac10",     "mp5",
        "p90",       "scout", "smokegrenade", "tmp",       "ump45",  "usp",       "xm1014"};
    for (const char* n : names) {
        if (SDL_Texture* t = loadPng(r, dir + n + ".png")) {
            weaponIcons_[n] = t;
        }
    }

    slotIcon_ = {{"slot_pistol", "usp"},        {"slot_primary", "ak47"},
                 {"slot_knife", "knife"},       {"slot_nade", "hegrenade"},
                 {"nade_he", "hegrenade"},      {"nade_flash", "flashbang"},
                 {"nade_smoke", "smokegrenade"}};
}

void TouchControls::setSlotIcon(const std::string& button, const std::string& weapon) {
    slotIcon_[button] = weapon;
}

TouchControls::~TouchControls() {
    for (auto& kv : weaponIcons_) {
        if (kv.second) {
            SDL_DestroyTexture(kv.second);
        }
    }
    for (auto& kv : textures_owned_) {
        if (kv.second) {
            SDL_DestroyTexture(kv.second);
        }
    }
}

bool TouchControls::isHeld(const char* cmd) const {
    auto it = held_.find(cmd);
    return it != held_.end() && it->second > 0;
}

void TouchControls::press(Button& b) {
    ++b.pressCount;
    if (b.cmd == "toggleduck") {
        duckToggled_ = !duckToggled_;
    } else if (!b.cmd.empty() && b.cmd[0] == '+') {
        held_[b.cmd]++;
    } else {
        commands_.push_back(b.cmd);
    }
}

void TouchControls::release(Button& b) {
    if (b.pressCount > 0) {
        --b.pressCount;
    }
    if (!b.cmd.empty() && b.cmd[0] == '+') {
        auto& n = held_[b.cmd];
        if (n > 0) {
            --n;
        }
    }
}

static bool inside(const SDL_FRect& r, float x, float y) {
    return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;
}

void TouchControls::setSuppressed(bool on) {
    if (on == suppressed_) {
        return;
    }
    suppressed_ = on;
    if (!on) {
        return;
    }
    for (auto& kv : fingers_) {
        if (kv.second.role == Finger::Btn) {
            release(buttons_[kv.second.btn]);
        }
    }
    fingers_.clear();
    held_.clear();
    duckToggled_ = false;
    lookYaw_ = lookPitch_ = 0;
}

void TouchControls::event(const SDL_Event& e) {
    if (!enabled) {
        return;
    }
    if (suppressed_ && e.type == SDL_EVENT_FINGER_DOWN) {
        const float fx = e.tfinger.x * scrW_, fy = e.tfinger.y * scrH_;
        for (int i = (int)buttons_.size() - 1; i >= 0; --i) {
            if (buttons_[i].kind == Kind::Button && buttons_[i].cmd == "+showscores" &&
                inside(buttons_[i].px, fx, fy) && !hidden_.count(buttons_[i].name)) {
                Finger f;
                f.cx = f.x = fx;
                f.cy = f.y = fy;
                f.role = Finger::Btn;
                f.btn = i;
                press(buttons_[i]);
                fingers_[e.tfinger.fingerID] = f;
                break;
            }
        }
        return;
    }
    const bool down = e.type == SDL_EVENT_FINGER_DOWN;
    const bool up = e.type == SDL_EVENT_FINGER_UP || e.type == SDL_EVENT_FINGER_CANCELED;
    const bool move = e.type == SDL_EVENT_FINGER_MOTION;
    if (!down && !up && !move) {
        return;
    }
    const SDL_FingerID id = e.tfinger.fingerID;
    const float x = e.tfinger.x * scrW_, y = e.tfinger.y * scrH_;

    if (down) {
        Finger f;
        f.cx = f.x = x;
        f.cy = f.y = y;
        for (int i = (int)buttons_.size() - 1; i >= 0 && f.role == Finger::None; --i) {
            if (buttons_[i].kind == Kind::Button && inside(buttons_[i].px, x, y) &&
                !hidden_.count(buttons_[i].name)) {
                f.role = Finger::Btn;
                f.btn = i;
                press(buttons_[i]);
            }
        }
        if (f.role == Finger::None && joyIdx_ >= 0 && inside(buttons_[joyIdx_].px, x, y)) {
            const SDL_FRect& r = buttons_[joyIdx_].px;
            f.role = Finger::Joy;
            f.cx = r.x + r.w * 0.5f;
            f.cy = r.y + r.h * 0.5f;
            f.radius = r.w * 0.55f;
        } else if (f.role == Finger::None && lookIdx_ >= 0 && inside(buttons_[lookIdx_].px, x, y)) {
            f.role = Finger::Look;
        }
        if (f.role != Finger::None) {
            fingers_[id] = f;
        }
        return;
    }
    auto it = fingers_.find(id);
    if (it == fingers_.end()) {
        return;
    }
    Finger& f = it->second;
    if (move) {
        if (f.role == Finger::Look) {
            lookYaw_ -= e.tfinger.dx * scrW_ * kLookDegPerPx;
            lookPitch_ += e.tfinger.dy * scrH_ * kLookDegPerPx;
        }
        f.x = x;
        f.y = y;
    } else if (up) {
        if (f.role == Finger::Btn) {
            release(buttons_[f.btn]);
        }
        fingers_.erase(it);
    }
}

void TouchControls::takeLook(float& dyaw, float& dpitch, float dt) {
    if (enabled && !suppressed_ && dt > 0.f && !isHeld("+jump")) {
        if (isHeld("+lookleft")) {
            lookYaw_ += kHoldTurnDegPerSec * dt;
        }
        if (isHeld("+lookright")) {
            lookYaw_ -= kHoldTurnDegPerSec * dt;
        }
    }
    dyaw = lookYaw_;
    dpitch = lookPitch_;
    lookYaw_ = lookPitch_ = 0;
}

std::vector<std::string> TouchControls::takeCommands() {
    auto c = std::move(commands_);
    commands_.clear();
    return c;
}

void TouchControls::analog(float& fwd, float& side) const {
    fwd = side = 0;
    for (const auto& kv : fingers_) {
        const Finger& f = kv.second;
        if (f.role != Finger::Joy && f.role != Finger::Move) {
            continue;
        }
        float dx = (f.x - f.cx) / f.radius, dy = (f.y - f.cy) / f.radius;
        float m = std::sqrt(dx * dx + dy * dy);
        if (m < 0.2f) {
            continue;
        }

        const float t = 0.3827f * m;
        side = dx > t ? 1.f : (dx < -t ? -1.f : 0.f);
        fwd = dy < -t ? 1.f : (dy > t ? -1.f : 0.f);
        return;
    }
}

void TouchControls::merge(UserCmd& c) const {
    if (!enabled || suppressed_) {
        return;
    }
    float fwd, side;
    analog(fwd, side);
    if (fwd != 0 || side != 0) {
        c.forwardmove = fwd;
        c.sidemove = side;
    }
    if (isHeld("+jump")) {
        const bool l = isHeld("+lookleft"), r = isHeld("+lookright");
        if (l != r) {
            c.sidemove = r ? 1.f : -1.f;
        }
    }
    c.fire |= isHeld("+attack");
    c.attack2 |= isHeld("+attack2");
    c.jump |= isHeld("+jump");
    c.duck |= isHeld("+duck") || duckToggled_;
    c.reload |= isHeld("+reload");
    c.walk |= isHeld("+speed");
    c.use |= isHeld("+use");
}

void TouchControls::draw(SDL_Renderer* r) const {
    if (!enabled) {
        return;
    }
    for (const auto& b : buttons_) {
        if (b.kind == Kind::Look || b.kind == Kind::Move || hidden_.count(b.name)) {
            continue;
        }
        if (suppressed_ && b.cmd != "+showscores") {
            continue;
        }
        const bool on = b.pressCount > 0;
        SDL_FRect d = b.px;
        if (on) {
            d.x += d.w * 0.04f;
            d.y += d.h * 0.04f;
            d.w *= 0.92f;
            d.h *= 0.92f;
        }
        const Uint8 a = on ? 255 : (Uint8)(b.a * 0.75f);
        if (b.texture) {
            SDL_SetTextureColorMod(b.texture, b.r, b.g, b.b);
            SDL_SetTextureAlphaMod(b.texture, a);
            SDL_RenderTexture(r, b.texture, nullptr, &d);
            auto si = slotIcon_.find(b.name);
            if (si != slotIcon_.end()) {
                auto wi = weaponIcons_.find(si->second);
                if (wi != weaponIcons_.end()) {
                    float s = std::min(d.w, d.h) * 0.78f;
                    SDL_FRect ir{d.x + (d.w - s) * 0.5f, d.y + (d.h - s) * 0.5f, s, s};
                    SDL_SetTextureAlphaMod(wi->second, on ? 255 : 220);
                    SDL_RenderTexture(r, wi->second, nullptr, &ir);
                }
            }
        } else if (b.name == "pickup" || b.name == "bomb" || b.cmd == "+lookleft" || b.cmd == "+lookright") {
            const char* label =
                b.name == "pickup" ? "Pick Weapon"
                : b.name == "bomb" ? "PLANT / DEFUSE"
                                   : (b.cmd == "+lookleft" ? "<" : ">");
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, 0, 0, 0, on ? 170 : 110);
            SDL_RenderFillRect(r, &d);
            SDL_SetRenderDrawColor(r, 255, 255, 255, on ? 255 : 190);
            SDL_RenderRect(r, &d);
            const float len = float(SDL_strlen(label)) * 8.f;
            const float sc = std::max(1.f, std::min(d.h * 0.45f / 8.f, d.w * 0.88f / len));
            SDL_SetRenderScale(r, sc, sc);
            SDL_RenderDebugText(r, (d.x + (d.w - len * sc) * 0.5f) / sc,
                                (d.y + (d.h - 8.f * sc) * 0.5f) / sc, label);
            SDL_SetRenderScale(r, 1.f, 1.f);
        } else {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, 255, 255, 255, 60);
            SDL_RenderFillRect(r, &d);
            SDL_SetRenderDrawColor(r, 255, 255, 255, 200);
            SDL_RenderDebugText(r, d.x + 4, d.y + d.h * 0.5f - 4, b.name.c_str());
        }
    }

    if (joyTex_) {
        for (const auto& kv : fingers_) {
            const Finger& f = kv.second;
            if (f.role != Finger::Joy && f.role != Finger::Move) {
                continue;
            }
            float fwd, side;
            analog(fwd, side);
            const float step = f.radius * ((fwd != 0 && side != 0) ? 0.7071f : 1.f);
            const float dx = side * step, dy = -fwd * step;
            float s = f.radius * 0.5f;
            SDL_FRect base{f.cx - s, f.cy - s, s * 2, s * 2},
                knob{f.cx + dx - s * 0.5f, f.cy + dy - s * 0.5f, s, s};
            SDL_SetTextureAlphaMod(joyTex_, 120);
            SDL_RenderTexture(r, joyTex_, nullptr, &base);
            SDL_SetTextureAlphaMod(joyTex_, 230);
            SDL_RenderTexture(r, joyTex_, nullptr, &knob);
        }
    }
}
