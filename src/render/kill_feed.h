#pragma once

// CS 1.6 style death notices: "killer [weapon] victim" in the top right corner.
// Uses the original icons when sprites/hud.txt and the sprites it names are present, weapon text otherwise.
#include <SDL3/SDL.h>
#include <algorithm>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "platform/gamefs.h"
#include "render/sprite.h"

struct KillFeed {
    struct Icon {
        SDL_Texture* tex = nullptr;
        SDL_FRect src{};
    };
    struct Line {
        std::string killer, victim, weapon;
        bool headshot, killerCt, victimCt;
        float age;
    };

    std::map<std::string, Icon> icons;
    std::map<std::string, SDL_Texture*> sheets;
    std::vector<Line> lines;

    void init(SDL_Renderer* r, const std::string& assets) {
        size_t n = 0;
        void* d = gfs::load((assets + "sprites/hud.txt").c_str(), &n);
        if (!d) {
            return;
        }
        std::istringstream in(std::string(static_cast<const char*>(d), n));
        SDL_free(d);
        std::string row;
        while (std::getline(in, row)) {
            std::istringstream ls(row);
            std::string name, sheet;
            int res = 0;
            Icon ic;
            if (!(ls >> name >> res >> sheet >> ic.src.x >> ic.src.y >> ic.src.w >> ic.src.h) || res != 640 ||
                name.rfind("d_", 0) != 0) {
                continue;
            }
            if (!sheets.count(sheet)) {
                SDL_Texture* t = nullptr;
                spr::Sprite s;
                if (s.load(assets + "sprites/" + sheet + ".spr") && !s.frames.empty()) {
                    const spr::Frame& f = s.frames[0];
                    t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, f.w, f.h);
                    if (t) {
                        SDL_UpdateTexture(t, nullptr, f.rgba.data(), f.w * 4);
                        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_ADD);
                    }
                }
                sheets[sheet] = t;
            }
            ic.tex = sheets[sheet];
            if (ic.tex) {
                icons[name] = ic;
            }
        }
    }

    void add(const std::string& killer, const std::string& victim, const std::string& weapon, bool headshot,
             bool killerCt, bool victimCt) {
        lines.push_back({killer, victim, weapon, headshot, killerCt, victimCt, 0.f});
        if (lines.size() > 5) {
            lines.erase(lines.begin());
        }
    }

    const Icon* find(const std::string& weapon) const {
        std::string key = weapon;
        std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return char(SDL_tolower(c)); });
        if (key == "mp5") {
            key = "mp5navy";
        } else if (key == "hegrenade") {
            key = "grenade";
        }
        const auto it = icons.find("d_" + key);
        return it == icons.end() ? nullptr : &it->second;
    }

    void draw(SDL_Renderer* r, int w, int h, float dt) {
        for (Line& l : lines) {
            l.age += dt;
        }
        lines.erase(std::remove_if(lines.begin(), lines.end(), [](const Line& l) { return l.age > 6.f; }),
                    lines.end());
        const float k = std::max(1.f, float(h) / 360.f);
        SDL_SetRenderScale(r, k, k);
        auto text = [&](const std::string& s, float x, float y, bool ct) {
            SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
            SDL_RenderDebugText(r, x + 1.f, y + 1.f, s.c_str());
            if (ct) {
                SDL_SetRenderDrawColor(r, 153, 204, 255, 255);
            } else {
                SDL_SetRenderDrawColor(r, 255, 63, 63, 255);
            }
            SDL_RenderDebugText(r, x, y, s.c_str());
        };
        auto icon = [&](const Icon& ic, float x, float y) {
            SDL_SetTextureColorMod(ic.tex, 255, 80, 0);
            const SDL_FRect dst{x, y + 4.f - ic.src.h * 0.5f, ic.src.w, ic.src.h};
            SDL_RenderTexture(r, ic.tex, &ic.src, &dst);
        };
        float y = 40.f;
        for (const Line& l : lines) {
            const bool suicide = l.killer == l.victim || l.killer == "World";
            const Icon* wi = find(suicide ? "skull" : l.weapon);
            const Icon* hs = l.headshot ? find("headshot") : nullptr;
            const std::string label =
                wi ? std::string() : "[" + l.weapon + (l.headshot && !hs ? " *HS*" : "") + "]";
            const std::string killer = suicide ? std::string() : l.killer;
            const float mid = (wi ? wi->src.w : 8.f * float(label.size())) + (hs ? hs->src.w : 0.f);
            const float total = 8.f * float(killer.size() + l.victim.size()) + mid + 12.f;
            float x = float(w) / k - total - 8.f;
            text(killer, x, y, l.killerCt);
            x += 8.f * float(killer.size()) + 6.f;
            if (wi) {
                icon(*wi, x, y);
                x += wi->src.w;
            } else {
                SDL_SetRenderDrawColor(r, 255, 160, 0, 255);
                SDL_RenderDebugText(r, x, y, label.c_str());
                x += 8.f * float(label.size());
            }
            if (hs) {
                icon(*hs, x, y);
                x += hs->src.w;
            }
            text(l.victim, x + 6.f, y, l.victimCt);
            y += 18.f;
        }
        SDL_SetRenderScale(r, 1.f, 1.f);
    }

    void shutdown() {
        for (auto& kv : sheets) {
            if (kv.second) {
                SDL_DestroyTexture(kv.second);
            }
        }
        sheets.clear();
        icons.clear();
    }
};
