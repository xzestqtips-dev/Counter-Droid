#pragma once
// Based on code from ReGameDLL_CS / cs16-client (Valve, GPL licensed).

#include <cstdint>
#include <string>
#include <vector>
#include "audio/audio.h"
#include "game/weapons.h"

namespace wsnd {

struct Row {
    cs::Id id;
    const char *fire[3];
    const char *alt[3];
};

inline const Row *rows(int &n) {
    using cs::Id;
    static const Row t[] = {
        {Id::P228, {"p228-1"}, {}},
        {Id::Glock18, {"glock18-2"}, {"glock18-1"}},
        {Id::Scout, {"scout_fire-1"}, {}},
        {Id::XM1014, {"xm1014-1"}, {}},
        {Id::MAC10, {"mac10-1"}, {}},
        {Id::AUG, {"aug-1"}, {}},
        {Id::Elite, {"elite_fire"}, {}},
        {Id::FiveSeven, {"fiveseven-1"}, {}},
        {Id::UMP45, {"ump45-1"}, {}},
        {Id::SG550, {"sg550-1"}, {}},
        {Id::Galil, {"galil-1", "galil-2"}, {}},
        {Id::Famas, {"famas-1"}, {"famas-burst"}},
        {Id::USP, {"usp_unsil-1"}, {"usp1", "usp2"}},
        {Id::AWP, {"awp1"}, {}},
        {Id::MP5N, {"mp5-1", "mp5-2"}, {}},
        {Id::M249, {"m249-1", "m249-2"}, {}},
        {Id::M3, {"m3-1"}, {}},
        {Id::M4A1, {"m4a1_unsil-1", "m4a1_unsil-2"}, {"m4a1-1"}},
        {Id::TMP, {"tmp-1", "tmp-2"}, {}},
        {Id::G3SG1, {"g3sg1-1"}, {}},
        {Id::Deagle, {"deagle-1", "deagle-2"}, {}},
        {Id::SG552, {"sg552-1", "sg552-2"}, {}},
        {Id::AK47, {"ak47-1", "ak47-2"}, {}},
        {Id::P90, {"p90-1"}, {}},
        {Id::Knife, {"knife_slash1", "knife_slash2"}, {}},
    };
    n = int(sizeof(t) / sizeof(t[0]));
    return t;
}

inline uint32_t next(uint32_t &s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

constexpr float kAttnNorm = 0.8f, kDryFireVol = 0.8f, kZoomVol = 0.2f;
constexpr float kWeaponVol = 0.45f;

inline float firePitch(uint32_t &rng) {
    return float(94 + next(rng) % 16u) / 100.f;
}

inline std::string fireSound(cs::Id id, bool altState, uint32_t &rng) {
    int n;
    const Row *t = rows(n);
    for (int i = 0; i < n; ++i) {
        if (t[i].id != id) {
            continue;
        }
        const char *const *list = (altState && t[i].alt[0]) ? t[i].alt : t[i].fire;
        int c = 0;
        while (c < 3 && list[c]) {
            ++c;
        }
        if (!c) {
            return {};
        }
        return std::string("weapons/") + list[next(rng) % unsigned(c)] + ".wav";
    }
    return {};
}

inline std::vector<std::string> allNames() {
    std::vector<std::string> out;
    int n;
    const Row *t = rows(n);
    for (int i = 0; i < n; ++i) {
        for (const auto *l : {&t[i].fire, &t[i].alt}) {
            for (int c = 0; c < 3 && (*l)[c]; ++c) {
                out.push_back(std::string("weapons/") + (*l)[c] + ".wav");
            }
        }
    }
    for (const char *e : {"dryfire_pistol", "dryfire_rifle", "zoom"}) {
        out.push_back(std::string("weapons/") + e + ".wav");
    }
    return out;
}

inline void
playPlayerEvents(audio::Audio &a, const cs::Events &ev, const cs::Arsenal &ar, uint32_t &rng) {
    for (cs::Sfx s : ev.sfx) {
        switch (s) {
        case cs::Sfx::Fire:
        case cs::Sfx::FireSilenced: {
            const bool alt = s == cs::Sfx::FireSilenced || ar.burst() || ar.silenced();
            const std::string n = fireSound(ar.current(), alt, rng);
            if (!n.empty()) {
                a.play(n, kWeaponVol, firePitch(rng));
            }
        } break;
        case cs::Sfx::Empty:
            a.play(cs::def(ar.current()).slot == cs::Slot::Pistol ? "weapons/dryfire_pistol.wav"
                                                                  : "weapons/dryfire_rifle.wav",
                   kDryFireVol * kWeaponVol);
            break;
        case cs::Sfx::Zoom:
            a.play("weapons/zoom.wav", kZoomVol);
            break;
        default:
            break;
        }
    }
}

} // namespace wsnd
