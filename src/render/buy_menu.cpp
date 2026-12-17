#include "render/buy_menu.h"
#include "platform/gamefs.h"
#include "render/retro_ui.h"
#include "game/game.h"
#include "stb_image.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

using cs::Id;

namespace {
const char *niceName(Id id) {
    switch (id) {
    case Id::Glock18:
        return "Glock 18";
    case Id::USP:
        return "USP .45";
    case Id::P228:
        return "P228";
    case Id::Deagle:
        return "Desert Eagle";
    case Id::Elite:
        return "Dual Elites";
    case Id::FiveSeven:
        return "Five-SeveN";
    case Id::M3:
        return "Benelli M3";
    case Id::XM1014:
        return "XM1014";
    case Id::MAC10:
        return "MAC-10";
    case Id::TMP:
        return "Schmidt TMP";
    case Id::MP5N:
        return "MP5 Navy";
    case Id::UMP45:
        return "UMP45";
    case Id::P90:
        return "FN P90";
    case Id::Galil:
        return "IMI Galil";
    case Id::Famas:
        return "FAMAS";
    case Id::AK47:
        return "AK-47";
    case Id::M4A1:
        return "M4A1 Carbine";
    case Id::SG552:
        return "SG 552";
    case Id::AUG:
        return "Steyr AUG";
    case Id::Scout:
        return "Scout";
    case Id::AWP:
        return "AWP Magnum";
    case Id::G3SG1:
        return "G3/SG-1";
    case Id::SG550:
        return "SG 550";
    case Id::M249:
        return "M249 Para";
    case Id::HEGrenade:
        return "HE Grenade";
    case Id::Flashbang:
        return "Flashbang";
    case Id::Smoke:
        return "Smoke Grenade";
    default:
        return cs::name(id);
    }
}

const char *ammoName(cs::Bullet b) {
    switch (b) {
    case cs::Bullet::B9mm:
        return "9mm";
    case cs::Bullet::B45acp:
        return ".45 ACP";
    case cs::Bullet::B50ae:
        return ".50 AE";
    case cs::Bullet::B762:
        return "7.62mm";
    case cs::Bullet::B556:
        return "5.56mm";
    case cs::Bullet::B338:
        return ".338 Mag";
    case cs::Bullet::B57:
        return "5.7mm";
    case cs::Bullet::B357sig:
        return ".357 SIG";
    case cs::Bullet::Buck:
        return "12 gauge";
    default:
        return "";
    }
}

const char *kTabs[] = {"Handguns",
                       "Sub-Machine Guns",
                       "Rifles",
                       "Sniper Rifles",
                       "Heavy Weapons",
                       "Equipment",
                       "Ammo",
                       "Quick Buy"};
constexpr int kNumTabs = 8;
constexpr int kSlots = 8;

using retro::kBar;
using retro::kBlue;
using retro::kBright;
using retro::kCell;
using retro::kDim;
using retro::kGreen;
using retro::kOrange;
using retro::kRed;
using retro::kRule;
using retro::kSel;
using retro::kTip;
using retro::kWell;
using retro::kWellDark;
using retro::kWin;
using retro::kWinDark;
using retro::kWinLite;

void fill(SDL_Renderer *r, float x, float y, float w, float h, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    SDL_FRect f{x, y, w, h};
    SDL_RenderFillRect(r, &f);
}

void box(SDL_Renderer *r, float x, float y, float w, float h, float t, SDL_Color bg, bool raised) {
    fill(r, x, y, w, h, bg);
    const SDL_Color tl = raised ? kWinLite : kWinDark, br = raised ? kWinDark : kWinLite;
    fill(r, x, y, w, t, tl);
    fill(r, x, y, t, h, tl);
    fill(r, x, y + h - t, w, t, br);
    fill(r, x + w - t, y, t, h, br);
}

const char *blurb(Id id) {
    switch (id) {
    case Id::Glock18:
        return "Light 9mm sidearm with a burst-fire mode.";
    case Id::USP:
        return "Accurate .45 pistol. Silencer can be toggled.";
    case Id::P228:
        return "Compact, reliable 9mm sidearm.";
    case Id::Deagle:
        return "Huge .50 AE rounds. Hits hard, kicks hard.";
    case Id::Elite:
        return "Twin pistols. Lots of lead, wide spread.";
    case Id::FiveSeven:
        return "Light, accurate and armor-piercing.";
    case Id::M3:
        return "Pump shotgun. Devastating at close range.";
    case Id::XM1014:
        return "Semi-auto shotgun. Fast follow-up shots.";
    case Id::MAC10:
        return "Cheap and fast, but poor at range.";
    case Id::TMP:
        return "Light, quiet SMG. Great for running around.";
    case Id::MP5N:
        return "Balanced, accurate and cheap.";
    case Id::UMP45:
        return "Strong .45 rounds with low recoil.";
    case Id::P90:
        return "50 round drum. Lots of firepower, light.";
    case Id::Galil:
        return "Budget assault rifle. Big magazine.";
    case Id::Famas:
        return "Burst-capable rifle with solid accuracy.";
    case Id::AK47:
        return "Hard-hitting rifle. Kicks like a mule.";
    case Id::M4A1:
        return "Accurate rifle. Silencer can be toggled.";
    case Id::SG552:
        return "Scoped rifle with great range.";
    case Id::AUG:
        return "Scoped rifle, accurate and steady.";
    case Id::Scout:
        return "Cheap bolt-action sniper. Light and fast.";
    case Id::AWP:
        return "Magnum sniper. One shot, one kill.";
    case Id::G3SG1:
        return "Auto sniper. Big magazine, but heavy.";
    case Id::SG550:
        return "Auto sniper. Fast and accurate, but pricey.";
    case Id::M249:
        return "100 round light machine gun. Heavy.";
    default:
        return "";
    }
}

std::vector<std::string> wrap(const std::string &s, size_t maxChars) {
    std::vector<std::string> out;
    std::string cur, word;
    for (size_t i = 0; i <= s.size(); ++i) {
        if (i == s.size() || s[i] == ' ') {
            if (!word.empty()) {
                if (!cur.empty() && cur.size() + 1 + word.size() > maxChars) {
                    out.push_back(cur);
                    cur.clear();
                }
                cur += (cur.empty() ? "" : " ") + word;
                word.clear();
            }
        } else {
            word += s[i];
        }
    }
    if (!cur.empty()) {
        out.push_back(cur);
    }
    return out;
}

std::string fit(const std::string &s, size_t maxChars) {
    return s.size() <= maxChars ? s : s.substr(0, maxChars);
}
} // namespace

void BuyMenu::init(SDL_Renderer *r, const std::string &assets) {

    for (int i = 1; i < int(Id::Count); ++i) {
        const char *nm = cs::name(Id(i));
        size_t n = 0;
        void *d = gfs::load((assets + "touch/weapon_icons/" + nm + ".png").c_str(), &n);
        if (!d) {
            continue;
        }
        int w, h, ch;
        unsigned char *px = stbi_load_from_memory((const unsigned char *)d, int(n), &w, &h, &ch, 4);
        SDL_free(d);
        if (!px) {
            continue;
        }
        int x0 = w, y0 = h, x1 = -1, y1 = -1;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                unsigned char *p = px + 4 * (y * w + x);
                const int lum = (p[0] + p[1] + p[2]) / 3;
                int a = p[3] == 0 ? 0 : std::clamp((192 - lum) * 255 / 40, 0, 255);
                p[0] = p[1] = p[2] = 255;
                p[3] = (unsigned char)a;
                if (a > 60) {
                    x0 = std::min(x0, x);
                    y0 = std::min(y0, y);
                    x1 = std::max(x1, x);
                    y1 = std::max(y1, y);
                }
            }
        }
        if (x1 > x0 && y1 > y0) {
            SDL_Surface *sf = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, px, w * 4);
            SDL_Texture *t = sf ? SDL_CreateTextureFromSurface(r, sf) : nullptr;
            if (sf) {
                SDL_DestroySurface(sf);
            }
            if (t) {
                SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
                icons_[nm] = Icon{
                    t, SDL_FRect{float(x0), float(y0), float(x1 - x0 + 1), float(y1 - y0 + 1)}};
            }
        }
        stbi_image_free(px);
    }
}

void BuyMenu::shutdown() {
    for (auto &kv : icons_) {
        if (kv.second.tex) {
            SDL_DestroyTexture(kv.second.tex);
        }
    }
    icons_.clear();
}

void BuyMenu::text(SDL_Renderer *r,
                   const std::string &s,
                   float x,
                   float y,
                   int sc,
                   SDL_Color c,
                   int align,
                   bool shadow) {
    const float w = 8.f * float(sc) * float(s.size());
    if (align == 1) {
        x -= w * .5f;
    } else if (align == 2) {
        x -= w;
    }
    x = std::floor(x);
    y = std::floor(y);
    const float k = float(sc);
    SDL_SetRenderScale(r, k, k);
    if (shadow) {
        SDL_SetRenderDrawColor(r, 0, 0, 0, std::min<int>(c.a, 230));
        SDL_RenderDebugText(r, x / k + 1, y / k + 1, s.c_str());
    }
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    SDL_RenderDebugText(r, x / k, y / k, s.c_str());
    SDL_SetRenderScale(r, 1, 1);
}

std::vector<BuyMenu::Item> BuyMenu::items(const Game &g) const {
    std::vector<Item> out;
    const eco::Economy &e = g.economy();
    const cs::Arsenal &a = g.arsenal();
    auto weapon = [&](Id id, const char *cls) {
        const cs::WeaponDef &d = cs::def(id);
        Item it;
        it.name = niceName(id);
        it.cls = cls;
        it.icon = cs::name(id);
        it.price = d.price;
        it.cmd = std::string("buy ") + cs::name(id);
        const bool gren = d.slot == cs::Slot::Grenade;
        it.owned = gren ? (a.owns(id) && a.count(id) >= d.reserveMax) : a.owns(id);
        it.afford = e.money() >= it.price;
        char b[64];
        if (gren) {
            std::snprintf(
                b, sizeof b, "Carrying %d / %d", a.owns(id) ? a.count(id) : 0, d.reserveMax);
            it.sub = b;
        } else {
            std::snprintf(b, sizeof b, "%d rnd  %s", d.clip, ammoName(d.bullet));
            it.sub = b;
            it.hasStats = true;
            const float dmg = d.damage * float(std::max(1, d.pellets));
            it.st[0] = std::min(1.f, dmg / (d.pellets > 1 ? 130.f : 70.f));
            std::snprintf(b, sizeof b, "%.0f", d.damage);
            it.sv[0] = b;
            if (d.pellets > 1) {
                it.sv[0] += "x" + std::to_string(d.pellets);
            }
            const float rps = d.cycle > 0 ? 1.f / d.cycle : 0;
            it.st[1] = std::min(1.f, std::sqrt(rps / 11.f));
            std::snprintf(b, sizeof b, "%.1f/s", rps);
            it.sv[1] = b;
            it.st[2] = std::clamp((d.rangeMod - 0.6f) / 0.4f, 0.f, 1.f);
            std::snprintf(b, sizeof b, "%.0f%%", d.rangeMod * 100.f);
            it.sv[2] = b;
            it.st[3] = std::clamp(float(d.penetration) / 4.f, 0.f, 1.f);
            std::snprintf(b, sizeof b, "%d", d.penetration);
            it.sv[3] = b;
            it.st[4] = std::clamp((d.maxSpeed - 150.f) / 110.f, 0.f, 1.f);
            std::snprintf(b, sizeof b, "%.0f", d.maxSpeed);
            it.sv[4] = b;
            std::snprintf(b, sizeof b, "Clip %d  Reserve %d", d.clip, d.reserveMax);
            it.line[0] = b;
            std::snprintf(b, sizeof b, "Reload %.1fs  Ammo $%d", d.reload, eco::clipPrice(id));
            it.line[1] = b;
            std::snprintf(b, sizeof b, "Kill reward $%d", eco::killReward(id));
            it.line[2] = b;
            it.desc = blurb(id);
        }
        if (id == Id::Flashbang) {
            it.desc = "Blinds nearby enemies.";
        } else if (id == Id::HEGrenade) {
            it.desc = "Explosive area damage.";
        } else if (id == Id::Smoke) {
            it.desc = "Blocks line of sight.";
        }
        if (gren) {
            std::snprintf(b, sizeof b, "Max carry %d", d.reserveMax);
            it.line[0] = b;
        }
        out.push_back(it);
    };
    auto gear = [&](eco::Item k, const char *desc, bool owned) {
        Item it;
        it.name = eco::itemName(k);
        it.cls = "Equipment";
        it.price = eco::itemPrice(k, e.armor() >= 100);
        it.desc = desc;
        it.owned = owned;
        it.afford = e.money() >= it.price;
        it.cmd = k == eco::Item::Vest       ? "vest"
                 : k == eco::Item::VestHelm ? "vesthelm"
                 : k == eco::Item::Defuser  ? "defuser"
                                            : "nvgs";
        it.sub = k == eco::Item::Vest || k == eco::Item::VestHelm ? "Armor" : "Equipment";
        out.push_back(it);
    };
    auto ammo = [&](cs::Slot s, const char *cmd, const char *label) {
        const Id w = a.inSlot(s);
        Item it;
        it.cls = "Ammo";
        it.cmd = cmd;
        it.name = label;
        if (w == Id::None) {
            it.sub = "No weapon";
            it.afford = false;
            it.owned = false;
            it.desc = "Nothing to reload.";
        } else {
            const cs::WeaponDef &d = cs::def(w);
            char b[64];
            it.icon = cs::name(w);
            it.price = eco::clipPrice(w);
            it.afford = e.money() >= it.price;
            it.owned = a.count(w) >= d.reserveMax;
            it.cls = niceName(w);
            std::snprintf(b, sizeof b, "Reserve %d / %d", a.count(w), d.reserveMax);
            it.sub = b;
            std::snprintf(b, sizeof b, "+%d rounds per clip.", d.clip);
            it.desc = b;
        }
        out.push_back(it);
    };

    switch (tab_) {
    case 0:
        for (Id i : {Id::Glock18, Id::USP, Id::P228, Id::Deagle, Id::Elite, Id::FiveSeven}) {
            weapon(i, "Handgun");
        }
        break;
    case 1:
        for (Id i : {Id::MAC10, Id::TMP, Id::MP5N, Id::UMP45, Id::P90}) {
            weapon(i, "Sub-machine gun");
        }
        break;
    case 2:
        for (Id i : {Id::Galil, Id::Famas, Id::AK47, Id::M4A1, Id::SG552, Id::AUG}) {
            weapon(i, "Rifle");
        }
        break;
    case 3:
        for (Id i : {Id::Scout, Id::AWP, Id::G3SG1, Id::SG550}) {
            weapon(i, "Sniper rifle");
        }
        break;
    case 4:
        weapon(Id::M3, "Shotgun");
        weapon(Id::XM1014, "Shotgun");
        weapon(Id::M249, "Machine gun");
        break;
    case 5:
        gear(eco::Item::Vest, "Absorbs bullet damage.", e.armor() >= 100);
        gear(eco::Item::VestHelm, "Armor plus helmet.", e.armor() >= 100 && e.helmet());
        weapon(Id::Flashbang, "Grenade");
        weapon(Id::HEGrenade, "Grenade");
        weapon(Id::Smoke, "Grenade");
        if (g.team() == eco::Team::CT) {
            gear(eco::Item::Defuser, "Defuses bombs faster.", e.defuser());
        }
        gear(eco::Item::NVGs, "See in the dark.", e.nvgs());
        break;
    case 6:
        ammo(cs::Slot::Primary, "buyammo1", "Primary Ammo");
        ammo(cs::Slot::Pistol, "buyammo2", "Secondary Ammo");
        break;
    default: {
        auto quick = [&](const char *name,
                         const char *cmd,
                         const std::string &sub,
                         const char *desc,
                         bool usable) {
            Item it;
            it.name = name;
            it.cmd = cmd;
            it.cls = "Quick Buy";
            it.sub = sub;
            it.desc = desc;
            it.quick = true;
            it.afford = usable;
            out.push_back(it);
        };
        quick("Rebuy",
              "rebuy",
              Game::describeLoadout(g.lastLoadout()),
              "Buys what you carried when you last died or when the last round ended.",
              g.lastLoadout().valid);
        quick("Autobuy",
              "autobuy",
              Game::describeLoadout(g.favoriteLoadout()),
              "Buys your saved favorite loadout.",
              g.favoriteLoadout().valid);
        quick("Save Favorite",
              "savebuy",
              Game::describeLoadout(g.favoriteLoadout()),
              "Saves what you carry now as the favorite (kept between games).",
              true);
        quick(g.autoBuyEnabled() ? "Auto: ON" : "Auto: OFF",
              "autobuy_toggle",
              g.autoBuyEnabled() ? "Autobuy runs every round" : "Autobuy is off",
              "Buys the favorite loadout at the start of every Classic round.",
              true);
        break;
    }
    }
    return out;
}

int BuyMenu::rowCount(const Game &g) const {
    return level_ == 0 ? kNumTabs : int(items(g).size());
}

std::string BuyMenu::activate(int row, const Game &g) {
    const int n = rowCount(g);
    if (row >= n) {
        if (level_ == 1) {
            level_ = 0;
            sel_ = tab_;
        } else {
            close();
        }
        return "";
    }
    if (level_ == 0) {
        tab_ = row;
        level_ = 1;
        sel_ = 0;
        return "";
    }
    sel_ = row;
    return items(g)[size_t(row)].cmd;
}

std::string BuyMenu::onKey(SDL_Scancode sc, const Game &g) {
    if (!open_) {
        return "";
    }
    if (sc == SDL_SCANCODE_ESCAPE) {
        close();
        return "";
    }
    const int n = rowCount(g);
    if (sc == SDL_SCANCODE_0 || sc == SDL_SCANCODE_BACKSPACE || sc == SDL_SCANCODE_KP_0) {
        return activate(n, g);
    }
    if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_W) {
        sel_ = (sel_ + n) % (n + 1);
        return "";
    }
    if (sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_S) {
        sel_ = (sel_ + 1) % (n + 1);
        return "";
    }
    if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER || sc == SDL_SCANCODE_SPACE) {
        return activate(std::min(sel_, n), g);
    }
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) {
        const int i = int(sc - SDL_SCANCODE_1);
        if (i < n) {
            return activate(i, g);
        }
    }
    return "";
}

void BuyMenu::onMove(float px, float py, int, int, const Game &) {
    if (!open_) {
        return;
    }
    for (size_t i = 0; i < rows_.size(); ++i) {
        const SDL_FRect &c = rows_[i];
        if (px >= c.x && px <= c.x + c.w && py >= c.y && py <= c.y + c.h) {
            sel_ = int(i);
            return;
        }
    }
}

std::string BuyMenu::onTap(float px, float py, int, int, const Game &g) {
    if (!open_) {
        return "";
    }
    if (px >= btn_.x && px <= btn_.x + btn_.w && py >= btn_.y && py <= btn_.y + btn_.h) {
        return activate(sel_, g);
    }
    const int n = rowCount(g);
    for (size_t i = 0; i < rows_.size(); ++i) {
        const SDL_FRect &c = rows_[i];
        if (px >= c.x && px <= c.x + c.w && py >= c.y && py <= c.y + c.h) {
            if (level_ == 1 && int(i) < n && sel_ != int(i)) {
                sel_ = int(i);
                return "";
            }
            sel_ = int(i);
            return activate(int(i), g);
        }
    }
    if (px < panel_.x || px > panel_.x + panel_.w || py < panel_.y || py > panel_.y + panel_.h) {
        close();
    }
    return "";
}

void BuyMenu::draw(SDL_Renderer *r, int w, int h, const Game &g, float dt) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    const int money = g.money();
    if (lastMoney_ >= 0 && money != lastMoney_) {
        delta_ = money - lastMoney_;
        deltaT_ = 2.f;
    }
    lastMoney_ = money;
    if (deltaT_ > 0) {
        deltaT_ -= dt;
    }
    if (toastT_ > 0) {
        toastT_ -= dt;
    }
    char buf[96];

    if (!open_) {
    } else {
        const int u = std::clamp(std::min(int(float(h) * .95f / 212.f), int((w - 16) / 412)), 1, 6);
        const float U = float(u), pad = 4 * U, rowH = 13 * U;
        const float listW = 216 * U, prevW = 184 * U;
        const float pw = listW + prevW + 3 * pad, ph = 212 * U;
        const float px = std::floor((float(w) - pw) * .5f), py = std::floor((float(h) - ph) * .5f);
        panel_ = {px, py, pw, ph};
        const int n = rowCount(g);
        sel_ = std::clamp(sel_, 0, n);
        const std::vector<Item> its = level_ == 1 ? items(g) : std::vector<Item>();

        fill(r, 0, 0, float(w), float(h), SDL_Color{0, 0, 0, 110});
        box(r, px, py, pw, ph, 2 * U / 2 + 1, kWin, true);

        const float tbH = 12 * U;
        box(r, px + pad / 2, py + pad / 2, pw - pad, tbH, 1, kBar, true);
        for (int i = 0; i < 6; ++i) {
            fill(r,
                 px + pad / 2 + 1,
                 py + pad / 2 + 1 + float(i) * (tbH - 2) / 12.f,
                 pw - pad - 2,
                 (tbH - 2) / 12.f,
                 SDL_Color{255, 255, 255, (unsigned char)(26 - i * 4)});
        }
        for (float sx : {px + 1.5f * U, px + pw - 2.5f * U}) {
            for (float sy : {py + 1.5f * U, py + ph - 2.5f * U}) {
                fill(r, sx, sy, U, U, kWinLite);
                fill(r, sx + U, sy + U, U, U, kWinDark);
            }
        }
        text(r,
             level_ == 0 ? "Buy Menu" : kTabs[tab_],
             px + pad + U * 2,
             py + pad / 2 + (tbH - 8 * U) / 2,
             u,
             kBright);
        text(r,
             g.isCT() ? "Counter-Terrorist" : "Terrorist",
             px + pw - pad - U * 2,
             py + pad / 2 + (tbH - 8 * U) / 2,
             u,
             g.isCT() ? kBlue : kOrange,
             2);

        const float ly = py + pad / 2 + tbH + pad, lx = px + pad, lh = 172 * U;
        box(r, lx, ly, listW, lh, std::max(1.f, U / 2), kWell, false);
        for (float sy = ly + 2; sy < ly + lh - 2; sy += 2 * U) {
            fill(r, lx + 1, sy, listW - 2, std::max(1.f, U / 2), SDL_Color{0, 0, 0, 38});
        }
        rows_.clear();
        for (int i = 0; i < n; ++i) {
            const SDL_FRect rc{lx + pad / 2, ly + pad + float(i) * rowH, listW - pad, rowH - U};
            rows_.push_back(rc);
            const bool on = i == sel_;
            if (on) {
                box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, U / 2), kSel, true);
            }
            const float ty = rc.y + (rc.h - 8 * U) / 2;
            std::snprintf(buf, sizeof buf, "%d", i + 1);
            if (level_ == 0) {
                text(r, buf, rc.x + 3 * U, ty, u, on ? kBright : kOrange);
                text(r, kTabs[i], rc.x + 3 * U + 16 * U, ty, u, on ? kBright : kOrange);
                text(r, ">", rc.x + rc.w - 3 * U, ty, u, on ? kBright : kDim, 2);
            } else {
                const Item &it = its[size_t(i)];
                const bool dead = !it.afford && !it.owned;
                const SDL_Color nc = dead ? kDim : (on ? kBright : kOrange);
                text(r, buf, rc.x + 3 * U, ty, u, nc);
                text(r, fit(it.name, 14), rc.x + 3 * U + 16 * U, ty, u, nc);
                if (it.owned) {
                    text(r, "owned", rc.x + rc.w - 3 * U, ty, u, kDim, 2);
                } else if (!it.quick) {
                    std::snprintf(buf, sizeof buf, "$%d", it.price);
                    text(r, buf, rc.x + rc.w - 3 * U, ty, u, dead ? kRed : nc, 2);
                }
            }
        }
        {
            const SDL_FRect rc{lx + pad / 2, ly + lh - pad - rowH, listW - pad, rowH - U};
            rows_.push_back(rc);
            const bool on = sel_ == n;
            if (on) {
                box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, U / 2), kSel, true);
            }
            const float ty = rc.y + (rc.h - 8 * U) / 2;
            text(r, "0", rc.x + 3 * U, ty, u, on ? kBright : kOrange);
            text(r,
                 level_ == 0 ? "Exit" : "Back",
                 rc.x + 3 * U + 16 * U,
                 ty,
                 u,
                 on ? kBright : kOrange);
        }

        const float rx = lx + listW + pad, rw = prevW;
        box(r, rx, ly, rw, lh, std::max(1.f, U / 2), kWell, false);
        const float ix = rx + pad, iw = rw - 2 * pad, cw = 8 * U;
        for (float sy = ly + 2; sy < ly + lh - 2; sy += 2 * U) {
            fill(r, rx + 1, sy, rw - 2, std::max(1.f, U / 2), SDL_Color{0, 0, 0, 38});
        }
        float yy = ly + pad;
        const bool showItem = level_ == 1 && sel_ < n;
        const size_t mc = size_t(iw / cw);
        auto rule = [&](float y) { fill(r, ix, y, iw, std::max(1.f, U / 2), kRule); };
        if (!showItem) {
            text(r, "MONEY", ix, yy, u, kDim);
            std::snprintf(buf, sizeof buf, "$%d", money);
            text(r, buf, ix + iw, yy - U, u + 1, kOrange, 2);
            yy += 14 * U;
            text(r, "BUY TIME", ix, yy, u, kDim);
            const float bt = g.buyTimeLeft();
            std::snprintf(buf, sizeof buf, "%d:%02d", int(bt) / 60, int(bt) % 60);
            text(r, buf, ix + iw, yy, u, bt > 15 ? kOrange : kRed, 2);
            yy += 10 * U;
            fill(r, ix, yy, iw, 4 * U, kWellDark);
            fill(r,
                 ix + U / 2,
                 yy + U / 2,
                 (iw - U) * std::clamp(bt / eco::kBuyTime, 0.f, 1.f),
                 3 * U,
                 bt > 15 ? kOrange : kRed);
            yy += 8 * U;
            rule(yy);
            yy += 4 * U;
            text(r, "YOUR LOADOUT", ix, yy, u, kBright);
            yy += 11 * U;
            const cs::Arsenal &ar = g.arsenal();
            const eco::Economy &ec = g.economy();
            auto row = [&](const char *k, const std::string &v, SDL_Color vc) {
                text(r, k, ix, yy, u, kDim);
                text(r, fit(v, mc - 9), ix + iw, yy, u, vc, 2);
                yy += 10 * U;
            };
            const Id pw1 = ar.inSlot(cs::Slot::Primary), pw2 = ar.inSlot(cs::Slot::Pistol);
            row("PRIMARY",
                pw1 == Id::None ? "none" : niceName(pw1),
                pw1 == Id::None ? kDim : kOrange);
            row("SIDEARM",
                pw2 == Id::None ? "none" : niceName(pw2),
                pw2 == Id::None ? kDim : kOrange);
            std::snprintf(buf, sizeof buf, "%d", ec.armor());
            row("ARMOR",
                ec.armor() > 0 ? std::string(buf) + (ec.helmet() ? " + helm" : "") : "none",
                ec.armor() > 0 ? kOrange : kDim);
            row("DEFUSER",
                g.isCT() ? (ec.defuser() ? "yes" : "no") : "T side",
                ec.defuser() ? kOrange : kDim);
            row("NVGS", ec.nvgs() ? "yes" : "no", ec.nvgs() ? kOrange : kDim);
            yy += 2 * U;
            rule(yy);
            yy += 4 * U;
            std::snprintf(buf, sizeof buf, "Loss bonus streak: %d", ec.lossStreak());
            text(r, fit(buf, mc), ix, yy, u, kDim);
            yy += 10 * U;
            text(r, level_ == 0 ? "Pick a category" : "", ix, yy, u, kDim);
        } else {
            const Item &it = its[size_t(sel_)];
            const bool dead = !it.afford && !it.owned;

            const float bh = 30 * U;
            box(r, ix, yy, iw, bh, std::max(1.f, U / 2), kWellDark, false);
            auto ic = icons_.find(it.icon);
            if (ic != icons_.end() && ic->second.tex) {
                const SDL_FRect &sr = ic->second.src;
                const float k = std::min((iw - 6 * U) / sr.w, (bh - 6 * U) / sr.h);
                SDL_FRect d{std::floor(ix + (iw - sr.w * k) * .5f),
                            std::floor(yy + (bh - sr.h * k) * .5f),
                            sr.w * k,
                            sr.h * k};
                const SDL_Color tc = dead ? kDim : kOrange;
                SDL_SetTextureColorMod(ic->second.tex, tc.r, tc.g, tc.b);
                SDL_SetTextureAlphaMod(ic->second.tex, 255);
                SDL_RenderTexture(r, ic->second.tex, &sr, &d);
            } else {
                text(r, fit(it.cls, mc), ix + iw * .5f, yy + (bh - 8 * U) * .5f, u, kDim, 1);
            }
            if (it.owned) {
                text(r, "OWNED", ix + iw - 2 * U, yy + 2 * U, u, kGreen, 2);
            }
            yy += bh + 3 * U;
            text(r, fit(it.name, mc), ix, yy, u, kBright);
            if (!it.owned && !it.quick) {
                std::snprintf(buf, sizeof buf, "$%d", it.price);
                text(r, buf, ix + iw, yy, u, dead ? kRed : kOrange, 2);
            }
            yy += 10 * U;
            text(r, fit(it.cls, mc), ix, yy, u, kDim);
            yy += 10 * U;
            for (const std::string &ln : wrap(it.desc, mc)) {
                text(r, ln, ix, yy, u, kOrange);
                yy += 9 * U;
            }
            yy += 2 * U;
            rule(yy);
            yy += 3 * U;
            if (it.hasStats) {
                static const char *lab[5] = {"DAMAGE", "RATE", "RANGE", "PENET", "SPEED"};
                for (int k = 0; k < 5; ++k) {
                    text(r, lab[k], ix, yy, u, kOrange);
                    const float bx = ix + 7 * cw, cellW = 7 * U, bhh = 5 * U;
                    for (int c = 0; c < 8; ++c) {
                        const bool lit = float(c) < std::round(it.st[k] * 8.f);
                        fill(r,
                             bx + float(c) * (cellW + U),
                             yy + 1.5f * U,
                             cellW,
                             bhh,
                             lit ? kOrange : kCell);
                    }
                    text(r, fit(it.sv[k], 6), ix + iw, yy, u, kBright, 2);
                    yy += 9 * U;
                }
                yy += 2 * U;
                rule(yy);
                yy += 3 * U;
                for (int k = 0; k < 3; ++k) {
                    text(r, fit(it.line[k], mc), ix, yy, u, k == 2 ? kGreen : kDim);
                    yy += 9 * U;
                }
            } else {
                text(r, fit(it.sub, mc), ix, yy, u, kDim);
                yy += 9 * U;
                if (!it.line[0].empty()) {
                    text(r, fit(it.line[0], mc), ix, yy, u, kDim);
                    yy += 9 * U;
                }
            }

            if (!it.owned && !it.quick) {
                std::snprintf(buf, sizeof buf, "After buying: $%d", money - it.price);
                text(r,
                     fit(buf, mc),
                     ix,
                     ly + lh - pad - 8 * U,
                     u,
                     money - it.price >= 0 ? kBright : kRed);
            }
        }

        const float bw = 46 * U, bh = 15 * U;
        btn_ = {px + pw - pad - bw, py + ph - pad - bh, bw, bh};
        {
            const bool onItem = level_ == 1 && sel_ < n;
            const Item *si = onItem ? &its[size_t(sel_)] : nullptr;
            const bool ok = !onItem || (si->afford && !si->owned);
            const char *lab =
                level_ == 0 ? (sel_ < n ? "OPEN" : "EXIT") : (onItem ? "BUY" : "BACK");
            box(r, btn_.x, btn_.y, btn_.w, btn_.h, std::max(1.f, U / 2), ok ? kSel : kBar, true);
            text(r,
                 lab,
                 btn_.x + btn_.w * .5f,
                 btn_.y + (btn_.h - 8 * U) / 2,
                 u,
                 ok ? kBright : kDim,
                 1);
        }
    }

    if (toastT_ > 0) {
        const int hs = std::clamp(h / 240, 1, 6);
        const float U = float(hs);
        const float tw = 8 * U * float(toast_.size()) + 16 * U, th = 16 * U,
                    x = std::floor((float(w) - tw) * .5f), y = float(h) - (open_ ? 20 : 40) * U;
        box(r, x, y, tw, th, std::max(1.f, U / 2), kTip, true);
        text(r, toast_, x + tw * .5f, y + (th - 8 * U) * .5f, hs, toastGood_ ? kOrange : kRed, 1);
    }
}
