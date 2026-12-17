#pragma once

#include <cstdint>
#include <iterator>
#include <string>

namespace killmsg {
inline const char *const kVerbs[] = {
    "killed",    "ripped",      "fragged",     "smoked",     "wrecked",     "dusted",
    "ended",     "dismantled",  "erased",      "shredded",   "gunned down", "took out",
    "cut down",  "mowed down",  "put down",    "dispatched", "eliminated",  "terminated",
    "destroyed", "demolished",  "obliterated", "wiped out",  "neutralized", "decommissioned",
    "tore up",   "lit up",      "ran down",    "picked off", "finished",    "executed",
    "removed",   "owned",       "pwned",       "dominated",  "smashed",     "crushed",
    "flattened", "steamrolled", "outgunned",   "outplayed",  "snuffed out", "sent home",
    "shut down", "zeroed",      "bagged",      "tagged",     "dealt with",  "cleaned up",
    "dropped",   "ripped apart"};
inline const char *const kEndings[] = {"",
                                       " in one clean burst",
                                       " without breaking a sweat",
                                       " from across the map",
                                       " at point-blank range",
                                       " and never looked back",
                                       " in the blink of an eye",
                                       " before the smoke cleared",
                                       " like it was nothing",
                                       " with style",
                                       " around the corner",
                                       " mid-stride",
                                       " in a heartbeat",
                                       " with ruthless precision",
                                       " out of nowhere",
                                       " in broad daylight",
                                       " and kept moving",
                                       " on the first try",
                                       " without mercy",
                                       " with cold efficiency",
                                       " in the middle of a reload",
                                       " and called it a day",
                                       " in a dead end",
                                       " from the shadows",
                                       " after a long chase",
                                       " with a steady hand",
                                       " and made it look easy",
                                       " on the run",
                                       " out in the open",
                                       " at long range",
                                       " through the dust",
                                       " before they could react",
                                       " with a single magazine",
                                       " and walked away",
                                       " from behind cover",
                                       " on the stairs",
                                       " in the narrow lane",
                                       " and held the angle",
                                       " at the choke point",
                                       " with perfect timing",
                                       " in a flash",
                                       " from the high ground",
                                       " in a crossfire",
                                       " around the bend",
                                       " before the round got going",
                                       " without a warning",
                                       " in the doorway",
                                       " with a clean sweep",
                                       " by the crates",
                                       " and it was over"};
static_assert(std::size(kVerbs) == 50 && std::size(kEndings) == 50, "2500 = 50 x 50");
constexpr int kCount = int(std::size(kVerbs)) * int(std::size(kEndings));

inline uint32_t mix(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

inline std::string make(const std::string &killer,
                        const std::string &victim,
                        const std::string &weapon,
                        bool headshot,
                        uint32_t n) {
    const uint32_t h = mix(n * 2654435761u + 12345u);
    const int v = (h % 5 == 0) ? 0 : int((h >> 3) % std::size(kVerbs)),
              e = (v == 0 && h % 5 == 0) ? 0 : int((h >> 12) % std::size(kEndings));
    std::string s = killer + " " + kVerbs[v] + " " + victim + " with " + weapon + kEndings[e];
    if (headshot) {
        s += " (headshot)";
    }
    return s;
}
} // namespace killmsg
