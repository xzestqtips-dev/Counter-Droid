#include "render/vgui_menu.h"
#include "cs_ui/cs_ui.hpp"
#include "game/game.h"
#include "platform/gamefs.h"
#include "render/retro_ui.h"
#include "stb_image.h"
#include <algorithm>
#include <cctype>
#include <map>

namespace vgui {
namespace {
SDL_Renderer *ren = nullptr;
std::string root;
csui::Context ctx;
csui::InGameMenus menus;
std::map<std::string, SDL_Texture *> images;
int sw = 0, sh = 0;
bool buying = false;

bool readOne(const std::string &p, std::string &out) {
    size_t n = 0;
    void *d = gfs::load(p.c_str(), &n);
    if (!d) {
        return false;
    }
    out.assign(static_cast<const char *>(d), n);
    SDL_free(d);
    return true;
}

// APK assets are case sensitive; .res files refer to "Resource/UI/..." in mixed case.
bool readAny(const std::string &path, std::string &out) {
    if (readOne(path, out)) {
        return true;
    }
    if (path.compare(0, root.size(), root) != 0) {
        return false;
    }
    std::string rel = path.substr(root.size());
    if (rel.compare(0, 9, "Resource/") == 0) {
        rel[0] = 'r';
    }
    if (readOne(root + rel, out)) {
        return true;
    }
    for (char &c : rel) {
        c = char(std::tolower((unsigned char)c));
    }
    return readOne(root + rel, out);
}

SDL_Texture *image(const std::string &path) {
    auto it = images.find(path);
    if (it != images.end()) {
        return it->second;
    }
    SDL_Texture *t = nullptr;
    std::string file;
    int w, h, ch;
    if (readAny(root + path, file)) {
        if (unsigned char *px = stbi_load_from_memory(
                (const unsigned char *)file.data(), int(file.size()), &w, &h, &ch, 4)) {
            if (SDL_Surface *s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, px, w * 4)) {
                t = SDL_CreateTextureFromSurface(ren, s);
                SDL_DestroySurface(s);
            }
            stbi_image_free(px);
        }
    }
    images[path] = t;
    return t;
}

SDL_FRect fr(const csui::Rect &r) {
    return {r.x, r.y, r.w, r.h};
}

struct Sdl : csui::Renderer {
    void FillRect(const csui::Rect &px, csui::Color c) override {
        SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a);
        const SDL_FRect f = fr(px);
        SDL_RenderFillRect(ren, &f);
    }

    void StrokeRect(const csui::Rect &px, csui::Color c) override {
        SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a);
        const SDL_FRect f = fr(px);
        SDL_RenderRect(ren, &f);
    }

    void DrawText(const std::string &s,
                  const csui::Rect &px,
                  csui::Align a,
                  csui::Color c,
                  int fontPx) override {
        const int sc = std::max(1, (fontPx + 4) / 8);
        const int align = a == csui::Align::Center ? 1 : a == csui::Align::East ? 2 : 0;
        const float x = align == 1 ? px.x + px.w * .5f : align == 2 ? px.x + px.w : px.x;
        retro::text(ren, s, x, px.y + (px.h - 8.f * sc) * .5f, sc, {c.r, c.g, c.b, c.a}, align);
    }

    void DrawImage(const std::string &path, const csui::Rect &px) override {
        if (SDL_Texture *t = image(path)) {
            const SDL_FRect f = fr(px);
            SDL_RenderTexture(ren, t, nullptr, &f);
        }
    }

    bool ImageSize(const std::string &path, int &w, int &h) override {
        SDL_Texture *t = image(path);
        if (!t) {
            return false;
        }
        w = t->w;
        h = t->h;
        return true;
    }
};

Result take(const csui::Action &a, Result &out) {
    std::string c = a.cmd;
    for (char &ch : c) {
        ch = char(std::tolower((unsigned char)ch));
    }
    if (c.rfind("jointeam", 0) == 0) {
        out.team = SDL_atoi(c.c_str() + 8);
    } else if (c.rfind("joinclass", 0) == 0) {
        out.model = SDL_atoi(c.c_str() + 9);
    } else if (a.isBuyItem) {
        out.buy = (c == "vest" || c == "vesthelm" || c == "defuser" || c == "nvgs" ||
                   c == "primammo" || c == "secammo" || c.rfind("buy", 0) == 0)
                      ? c
                      : "buy " + c;
    } else {
        out.buy = c;
    }
    return out;
}

void resize(int w, int h) {
    sw = w;
    sh = h;
}
} // namespace

void init(SDL_Renderer *r, const std::string &assets) {
    ren = r;
    root = assets;
    csui::SetReadFn(readAny);
    ctx.Init(assets);
    menus.Init(ctx);
}

void shutdown() {
    for (auto &i : images) {
        if (i.second) {
            SDL_DestroyTexture(i.second);
        }
    }
    images.clear();
}

bool openBuy(const Game &g, int w, int h) {
    resize(w, h);
    menus.Layout(w, h);
    menus.SetTeam(g.team() == eco::Team::CT ? 2 : 1);
    menus.SetMoney(g.money());
    buying = true;
    return menus.ShowBuyMenu();
}

bool openTeam(int w, int h) {
    resize(w, h);
    menus.Layout(w, h);
    menus.SetTeam(0);
    buying = false;
    return menus.ShowTeamMenu();
}

bool isOpen() {
    return menus.IsOpen();
}

bool isBuyOpen() {
    return buying && menus.IsOpen();
}

void close() {
    menus.Close();
}

void draw(int w, int h, const Game &g) {
    if (!menus.IsOpen()) {
        return;
    }
    if (w != sw || h != sh) {
        resize(w, h);
        menus.Layout(w, h);
    }
    menus.SetMoney(g.money());
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    Sdl s;
    menus.Draw(s);
}

Result pointer(float x, float y, bool down) {
    Result out;
    menus.Pointer(x, y, down, [&](const csui::Action &a) { take(a, out); });
    return out;
}

Result key(SDL_Scancode sc) {
    Result out;
    if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_AC_BACK) {
        menus.Back();
    } else if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_0) {
        const char c = sc == SDL_SCANCODE_0 ? '0' : char('1' + (sc - SDL_SCANCODE_1));
        menus.Key(c, [&](const csui::Action &a) { take(a, out); });
    }
    return out;
}
} // namespace vgui
