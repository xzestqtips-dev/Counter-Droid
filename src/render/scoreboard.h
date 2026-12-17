#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace ui {

struct ScoreRow {
    std::string name;
    int kills = 0, deaths = 0;
    bool you = false, ct = false, alive = true, bot = true;
    int ping = -1;
};

struct ScoreInfo {
    bool ffa = false, classic = false, rounds = true;
    int round = 0, winsT = 0, winsCT = 0;
    const char *modeName = "Deathmatch";
};

inline void drawScoreboard(SDL_Renderer *r,
                           int w,
                           int h,
                           float sx,
                           const std::vector<ScoreRow> &rows,
                           const ScoreInfo &info) {
    constexpr float kLine = 10.f, kPad = 8.f, kGap = 6.f;
    constexpr int kChars = 45;
    std::vector<const ScoreRow *> ts, cts, all;
    for (const ScoreRow &e : rows) {
        all.push_back(&e);
        (e.ct ? cts : ts).push_back(&e);
    }
    const int groups = info.ffa ? 1 : int(!ts.empty()) + int(!cts.empty());
    const float contentH =
        kLine + kGap + float(groups) * (kLine + kGap) + float(rows.size()) * kLine;
    const float panelH = contentH + kPad * 2.f - kGap, panelW = float(kChars) * 8.f + kPad * 2.f;
    float sc = std::max(1.f, std::floor(float(h) / 360.f + 0.5f));
    while (sc > 1.f && (panelH * sc > float(h) * 0.94f || panelW * sc * sx > float(w) * 0.96f)) {
        sc -= 1.f;
    }
    const float Wl = float(w) / (sc * sx), Hl = float(h) / sc;
    const float px = std::floor((Wl - panelW) * 0.5f),
                py = std::max(2.f, std::floor((Hl - panelH) * 0.4f));

    SDL_SetRenderScale(r, sc * sx, sc);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    const SDL_FRect bg{px, py, panelW, panelH};
    SDL_SetRenderDrawColor(r, 0, 0, 0, 175);
    SDL_RenderFillRect(r, &bg);
    SDL_SetRenderDrawColor(r, 140, 140, 140, 90);
    SDL_RenderRect(r, &bg);

    const float tx = px + kPad;
    float y = py + kPad;
    char b[128];
    auto text = [&](float x, float yy, Uint8 cr, Uint8 cg, Uint8 cb, Uint8 ca, const char *s) {
        SDL_SetRenderDrawColor(r, cr, cg, cb, ca);
        SDL_RenderDebugText(r, x, yy, s);
    };

    text(tx, y, 255, 255, 255, 255, "COUNTER DROID");
    if (info.classic) {
        if (info.rounds) {
            std::snprintf(
                b, sizeof b, "Round %d  T %d - %d CT", info.round, info.winsT, info.winsCT);
        } else {
            std::snprintf(b, sizeof b, "%s  T %d - %d CT", info.modeName, info.winsT, info.winsCT);
        }
        text(tx + float(kChars - int(std::strlen(b))) * 8.f, y, 255, 235, 140, 255, b);
    } else if (info.ffa) {
        text(tx + float(kChars - int(std::strlen(info.modeName))) * 8.f,
             y,
             255,
             235,
             140,
             255,
             info.modeName);
    }
    y += kLine + kGap;

    auto block = [&](const std::vector<const ScoreRow *> &v,
                     const char *title,
                     bool ffa,
                     Uint8 cr,
                     Uint8 cg,
                     Uint8 cb) {
        std::snprintf(
            b, sizeof b, "%s - %d player%s", title, int(v.size()), v.size() == 1 ? "" : "s");
        char lab[64];
        std::snprintf(lab, sizeof lab, "%6s%7s%8s", "Score", "Deaths", "Latency");
        text(tx, y, cr, cg, cb, 255, b);
        text(tx + 24.f * 8.f, y, cr, cg, cb, 255, lab);
        y += kLine;
        SDL_SetRenderDrawColor(r, cr, cg, cb, 200);
        SDL_RenderLine(r, tx, y - 1.f, tx + float(kChars) * 8.f, y - 1.f);
        for (const ScoreRow *e : v) {
            if (e->you) {
                const SDL_FRect hl{tx - 3.f, y - 1.f, float(kChars) * 8.f + 6.f, kLine};
                SDL_SetRenderDrawColor(r, 255, 255, 255, 38);
                SDL_RenderFillRect(r, &hl);
            }
            char nm[40];
            std::snprintf(nm, sizeof nm, "%s%.15s", e->alive ? "" : "*DEAD* ", e->name.c_str());
            char pg[12];
            if (e->bot) {
                std::snprintf(pg, sizeof pg, "BOT");
            } else if (e->ping < 0) {
                std::snprintf(pg, sizeof pg, "--");
            } else {
                std::snprintf(pg, sizeof pg, "%d", e->ping);
            }
            char line[96];
            std::snprintf(line, sizeof line, "%-24.24s%6d%7d%8s", nm, e->kills, e->deaths, pg);
            const Uint8 a = e->alive ? 255 : 150;
            if (e->you) {
                text(tx, y, 255, 255, 255, a, line);
            } else {
                text(tx, y, cr, cg, cb, a, line);
            }
            y += kLine;
        }
        y += kGap;
        (void)ffa;
    };
    if (info.ffa) {
        block(all, "Players", true, 215, 220, 200);
    } else {
        if (!ts.empty()) {
            block(ts, "Terrorists", false, 255, 84, 72);
        }
        if (!cts.empty()) {
            block(cts, "Counter-Terrorists", false, 140, 185, 255);
        }
    }
    SDL_SetRenderScale(r, 1.f, 1.f);
}

} // namespace ui
