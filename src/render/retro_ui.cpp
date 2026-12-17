#include "render/retro_ui.h"
#include "platform/gamefs.h"
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <vector>

namespace retro {
namespace {
struct Entry {
    const char* name;
    SDL_Color* c;
    SDL_Color def;
};

std::vector<Entry>& table() {
    static std::vector<Entry> t;
    if (t.empty()) {
        for (const Entry& e : std::initializer_list<Entry>{{"win", &kWin, kWin},
                                                           {"win_light", &kWinLite, kWinLite},
                                                           {"win_dark", &kWinDark, kWinDark},
                                                           {"well", &kWell, kWell},
                                                           {"bar", &kBar, kBar},
                                                           {"select", &kSel, kSel},
                                                           {"text", &kOrange, kOrange},
                                                           {"text_bright", &kBright, kBright},
                                                           {"text_dim", &kDim, kDim},
                                                           {"red", &kRed, kRed},
                                                           {"green", &kGreen, kGreen},
                                                           {"blue", &kBlue, kBlue},
                                                           {"shade", &kShade, kShade},
                                                           {"outline", &kOutline, kOutline},
                                                           {"inset", &kInset, kInset},
                                                           {"disabled", &kDisabled, kDisabled},
                                                           {"well_dark", &kWellDark, kWellDark},
                                                           {"rule", &kRule, kRule},
                                                           {"cell", &kCell, kCell},
                                                           {"tooltip", &kTip, kTip}}) {
            t.push_back(e);
        }
    }
    return t;
}

bool parseColor(const std::vector<std::string>& v, SDL_Color& out) {
    auto clamp = [](long x) { return (unsigned char)(x < 0 ? 0 : x > 255 ? 255 : x); };
    if (v.size() == 1 && v[0].size() >= 7 && v[0][0] == '#') {
        const std::string h = v[0].substr(1);
        if ((h.size() != 6 && h.size() != 8) ||
            h.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) {
            return false;
        }
        auto b = [&](size_t i) {
            return (unsigned char)std::strtol(h.substr(i, 2).c_str(), nullptr, 16);
        };
        out = SDL_Color{b(0), b(2), b(4), h.size() == 8 ? b(6) : out.a};
        return true;
    }
    if (v.size() != 3 && v.size() != 4) {
        return false;
    }
    long n[4] = {0, 0, 0, out.a};
    for (size_t i = 0; i < v.size(); ++i) {
        char* end = nullptr;
        n[i] = std::strtol(v[i].c_str(), &end, 10);
        if (end == v[i].c_str() || *end) {
            return false;
        }
    }
    out = SDL_Color{clamp(n[0]), clamp(n[1]), clamp(n[2]), clamp(n[3])};
    return true;
}
} // namespace

void resetTheme() {
    for (const Entry& e : table()) {
        *e.c = e.def;
    }
}

int loadTheme(const std::string& text) {
    int set = 0;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        const size_t st = line.find_first_not_of(" \t\r");
        if (st == std::string::npos || line[st] == '#' || line.compare(st, 2, "//") == 0) {
            continue;
        }

        std::string body = line.substr(st);
        bool inq = false;
        size_t cut = std::string::npos;
        for (size_t i = 0; i < body.size(); ++i) {
            if (body[i] == '"') {
                inq = !inq;
            } else if (!inq && (body[i] == '#' ? i > 0
                                               : (body[i] == '/' && i + 1 < body.size() &&
                                                  body[i + 1] == '/'))) {
                cut = i;
                break;
            }
        }
        if (cut != std::string::npos) {
            body.resize(cut);
        }
        for (char& ch : body) {
            if (ch == '"' || ch == ';') {
                ch = ' ';
            }
        }
        std::istringstream ls(body);
        std::string name, tok;
        std::vector<std::string> v;
        ls >> name;
        while (ls >> tok) {
            v.push_back(tok);
        }
        for (char& ch : name) {
            ch = char(std::tolower((unsigned char)ch));
        }
        for (const Entry& e : table()) {
            if (name == e.name) {
                SDL_Color c = *e.c;
                if (parseColor(v, c)) {
                    *e.c = c;
                    ++set;
                }
                break;
            }
        }
    }
    return set;
}
} // namespace retro

#include "render/res_file.h"

namespace retro {
void loadScheme(const std::string& path) {
    const res::Node s = res::load(path);
    const res::Node* colors = s.find("Colors");
    const res::Node* base = s.find("BaseSettings");
    if (!base) {
        return;
    }
    auto set = [&](const char* key, SDL_Color& out) {
        std::string v = base->str(key);
        if (colors && colors->find(v.c_str())) {
            v = colors->str(v.c_str());
        }
        int r = 0, g = 0, b = 0, a = 255;
        if (SDL_sscanf(v.c_str(), "%d %d %d %d", &r, &g, &b, &a) >= 3 && a > 0) {
            out = SDL_Color{Uint8(r), Uint8(g), Uint8(b), Uint8(a)};
        }
    };
    set("Frame.BgColor", kWin);
    set("Border.Bright", kWinLite);
    set("Border.Dark", kWinDark);
    set("Button.BgColor", kBar);
    set("Menu.ArmedBgColor", kSel);
    set("Label.TextColor", kOrange);
    set("Label.TextBrightColor", kBright);
    set("Label.TextDullColor", kDim);
    set("Label.DisabledFgColor1", kDisabled);
}
} // namespace retro

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#include <map>

namespace retro {
namespace {
std::vector<unsigned char> gTtf;
stbtt_fontinfo gFont;

struct Atlas {
    SDL_Texture* tex = nullptr;
    stbtt_bakedchar ch[96];
};

std::map<std::pair<SDL_Renderer*, int>, Atlas> gAtlas;

float pxSize(int sc) {
    return 10.5f * float(sc);
}
} // namespace

bool loadFont(const std::string& path) {
    if (!gTtf.empty()) {
        return true;
    }
    size_t n = 0;
    void* d = gfs::load(path.c_str(), &n);
    if (!d) {
        return false;
    }
    gTtf.assign(static_cast<unsigned char*>(d), static_cast<unsigned char*>(d) + n);
    SDL_free(d);
    if (!stbtt_InitFont(&gFont, gTtf.data(), 0)) {
        gTtf.clear();
    }
    return !gTtf.empty();
}

bool fontReady() {
    return !gTtf.empty();
}

float fontW(const std::string& s, int sc) {
    const float k = stbtt_ScaleForPixelHeight(&gFont, pxSize(sc));
    float w = 0;
    for (unsigned char c : s) {
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&gFont, c, &adv, &lsb);
        w += float(adv) * k;
    }
    return w;
}

void fontText(SDL_Renderer* r, const std::string& s, float x, float y, int sc, SDL_Color col,
              bool shadow) {
    Atlas& a = gAtlas[{r, sc}];
    const int side = sc <= 2 ? 256 : sc <= 4 ? 512 : 1024;
    if (!a.tex) {
        std::vector<unsigned char> mono(size_t(side) * side), rgba(size_t(side) * side * 4, 255);
        stbtt_BakeFontBitmap(gTtf.data(), 0, pxSize(sc), mono.data(), side, side, 32, 96, a.ch);
        for (size_t i = 0; i < mono.size(); ++i) {
            rgba[i * 4 + 3] = mono[i];
        }
        a.tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, side, side);
        SDL_UpdateTexture(a.tex, nullptr, rgba.data(), side * 4);
        SDL_SetTextureBlendMode(a.tex, SDL_BLENDMODE_BLEND);
    }
    for (int pass = shadow ? 0 : 1; pass < 2; ++pass) {
        const float off = pass ? 0.f : float(std::max(1, sc / 2));
        SDL_SetTextureColorMod(a.tex, pass ? col.r : 0, pass ? col.g : 0, pass ? col.b : 0);
        SDL_SetTextureAlphaMod(a.tex, col.a);
        float cx = x + off, cy = y + off + 7.5f * float(sc);
        for (unsigned char c : s) {
            if (c < 32 || c > 127) {
                c = '?';
            }
            stbtt_aligned_quad q;
            stbtt_GetBakedQuad(a.ch, side, side, c - 32, &cx, &cy, &q, 1);
            const SDL_FRect src{q.s0 * side, q.t0 * side, (q.s1 - q.s0) * side,
                                (q.t1 - q.t0) * side},
                dst{q.x0, q.y0, q.x1 - q.x0, q.y1 - q.y0};
            SDL_RenderTexture(r, a.tex, &src, &dst);
        }
    }
}
} // namespace retro
