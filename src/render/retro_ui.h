#pragma once
// Shared bits of the old-school 2000s UI look (olive window, orange pixel text): colours, beveled boxes, 8x8 pixel text at integer scale.
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
namespace retro {
// The palette is data: these are the defaults, assets/menu.cfg overrides any of them (loadTheme, below). Used by the main / pause / options
// menus and the buy menu.
inline SDL_Color kWin{70, 82, 60, 228}, kWinLite{150, 164, 134, 255}, kWinDark{26, 32, 22, 255}, kWell{40, 48, 34, 235},
                 kBar{96, 112, 80, 255}, kSel{98, 114, 80, 255}, kOrange{255, 176, 0, 255}, kBright{255, 232, 130, 255},
                 kDim{150, 158, 130, 255}, kRed{255, 84, 60, 255}, kGreen{120, 230, 90, 255}, kBlue{140, 190, 255, 255},
                 kShade{6, 8, 4, 255}, kOutline{98, 114, 80, 190}, kInset{34, 40, 30, 255}, kDisabled{110, 118, 96, 255},
                 kWellDark{28, 34, 24, 255}, kRule{96, 112, 80, 255}, kCell{74, 84, 62, 255}, kTip{44, 52, 36, 235};
// Reads CS 1.6 cfg style lines: `name "r g b [a]"` or `name "#RRGGBB[AA]"` (quotes optional; // or # start a comment, also after a value);
// unknown names and bad lines are skipped.
// Returns how many colours were set. Everything not mentioned keeps its current value; resetTheme() restores the defaults first.
int loadTheme(const std::string& cfgText);
void resetTheme();
void loadScheme(const std::string& resPath);   // TrackerScheme.res colours, applied over menu.cfg
inline void fill(SDL_Renderer* r, float x, float y, float w, float h, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a); SDL_FRect f{x, y, w, h}; SDL_RenderFillRect(r, &f);
}
inline void box(SDL_Renderer* r, float x, float y, float w, float h, float t, SDL_Color bg, bool raised) {   // raised = window/button, else sunken well
    fill(r, x, y, w, h, bg);
    const SDL_Color tl = raised ? kWinLite : kWinDark, br = raised ? kWinDark : kWinLite;
    fill(r, x, y, w, t, tl); fill(r, x, y, t, h, tl); fill(r, x, y + h - t, w, t, br); fill(r, x + w - t, y, t, h, br);
}
bool loadFont(const std::string& ttfPath);                        // TrueType font for all menu text; without it the 8x8 debug font is used
bool fontReady();
float fontW(const std::string& s, int sc);
void fontText(SDL_Renderer* r, const std::string& s, float x, float y, int sc, SDL_Color c, bool shadow);
inline float textW(const std::string& s, int sc) { return fontReady() ? fontW(s, sc) : 8.f * float(sc) * float(s.size()); }
inline void text(SDL_Renderer* r, const std::string& s, float x, float y, int sc, SDL_Color c, int align = 0, bool shadow = true) {
    const float w = textW(s, sc);
    if (align == 1) x -= w * .5f; else if (align == 2) x -= w;
    x = std::floor(x); y = std::floor(y);
    if (fontReady()) { fontText(r, s, x, y, sc, c, shadow); return; }
    const float k = float(sc);
    SDL_SetRenderScale(r, k, k);
    if (shadow) { SDL_SetRenderDrawColor(r, 0, 0, 0, std::min<int>(c.a, 230)); SDL_RenderDebugText(r, x / k + 1, y / k + 1, s.c_str()); }
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a); SDL_RenderDebugText(r, x / k, y / k, s.c_str());
    SDL_SetRenderScale(r, 1, 1);
}
}  // namespace retro
