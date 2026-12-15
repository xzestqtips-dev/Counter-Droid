#pragma once
// Game modes. Engine independent (no SDL): the Game owns the match state, the menu only edits a Config.
//
//   Classic     Two teams, played in rounds. You get a freeze period (buy time), then everybody fights; a round ends when one team has
//               nobody left alive (time up = the team with more players alive wins, then more health, else a draw). Dead players wait for the next round.
//               First team to winRounds round wins takes the match. Team size is free: 1v1 .. 12v12 (you included).
//   TeamDeathmatch  Two teams, no rounds: dead players respawn after a short delay; every kill scores for the killer's team. First team to
//               fragLimit team kills, or the better team when the timer runs out. Team size is free: 1v1 .. 12v12 (you included).
//   LastManStanding  Free for all in one long round, no respawns: a freeze (buy) period, then the last one alive wins. Every elimination shrinks the
//               remaining clock (to at most kLmsBase + kLmsPerAlive seconds per survivor); when the clock runs out the healthiest survivor wins.
//   Vip         Rounds like Classic, but the CT side has a VIP (one random living CT each round: pistol only, full armor) and the Ts must kill him.
//               The VIP dying = T win; the VIP alive when the time is up (or every T dead) = CT win.
//   Deathmatch  Free for all: every other player is your enemy, whatever team model they wear. Dead players respawn after a short delay
//               at the spawn that is farthest from the living. First to fragLimit kills, or the best score when the timer runs out.
#include <cstdio>
#include <string>

namespace gm {

enum class Mode { Classic = 0, Deathmatch = 1, TeamDeathmatch = 2, LastManStanding = 3, Vip = 4 };   // the value is also the menu / network index
constexpr int kNumModes = 5;
inline Mode modeFromIndex(int i) { return i >= 0 && i < kNumModes ? Mode(i) : Mode::Classic; }
inline bool isFfa(Mode m) { return m == Mode::Deathmatch || m == Mode::LastManStanding; }                    // everybody against everybody, no sides
inline bool roundBased(Mode m) { return m == Mode::Classic || m == Mode::Vip || m == Mode::LastManStanding; }   // freeze time, then one life until the round is decided
inline bool respawning(Mode m) { return m == Mode::Deathmatch || m == Mode::TeamDeathmatch; }                  // the dead come back after a short delay
inline bool teamSized(Mode m) { return !isFfa(m); }                                                            // the size setting is "players per team"
enum class Phase { Freeze, Live, RoundEnd, MatchEnd };   // Deathmatch is always Live until the match ends

constexpr float kLmsBase = 20.f, kLmsPerAlive = 10.f;   // Last Man Standing: after every elimination the clock is capped to base + perAlive * survivors

constexpr int kMaxPerTeam = 12;       // 2 * 12 - 1 = 23 bots, bot::kMaxBots is 24
constexpr int kMaxDmPlayers = 25;     // 24 bots + you

struct Config {
    Mode mode = Mode::Classic;
    int perTeam = 5;                  // Classic: players per side, you included (5 = 5v5)
    int dmPlayers = 8;                // Deathmatch: players in total, you included
    int winRounds = 8;                // Classic: round wins that take the match
    int maxRounds = 5;                // Classic: the match ends after this many rounds; the team with more round wins takes it (equal = draw)
    int fragLimit = 20;               // Deathmatch
    float timeLimit = 600.f;          // Deathmatch: seconds
    float freezeTime = 5.f, roundTime = 115.f, endDelay = 4.f, matchEndDelay = 15.f;
    int startMoney = 800;             // mp_startmoney
    bool friendlyFire = false;        // mp_friendlyfire
    bool botKnivesOnly = false;       // bot_knives_only

    int bots() const { return teamSized(mode) ? 2 * perTeam - 1 : dmPlayers - 1; }
    void clamp() {
        perTeam = perTeam < 1 ? 1 : (perTeam > kMaxPerTeam ? kMaxPerTeam : perTeam);
        dmPlayers = dmPlayers < 2 ? 2 : (dmPlayers > kMaxDmPlayers ? kMaxDmPlayers : dmPlayers);
    }
};

// ---- game options (the Options > Game options page): CS 1.6 cvar names in the comments -----------------------------------
// Each option is an index into a value table; MenuSettings keeps the indices, applyOptions() turns them into a Config.
enum Opt { OptRoundTime, OptFreezeTime, OptWinRounds, OptFragLimit, OptTimeLimit, OptStartMoney, OptFriendlyFire, OptBotKnives, kNumOptions };
constexpr float kRoundTimes[]  = {60.f, 90.f, 115.f, 150.f, 180.f, 300.f};         // mp_roundtime (seconds)
constexpr float kFreezeTimes[] = {0.f, 3.f, 5.f, 10.f, 15.f, 20.f};                // mp_freezetime
constexpr int   kWinRounds[]   = {3, 5, 8, 10, 16};                                // mp_winlimit
constexpr int   kFragLimits[]  = {10, 20, 30, 50, 100};                            // mp_fraglimit
constexpr float kTimeLimits[]  = {300.f, 600.f, 900.f, 1200.f, 1800.f};            // mp_timelimit (Deathmatch)
constexpr int   kStartMoneys[] = {800, 1600, 3000, 10000, 16000};                  // mp_startmoney
constexpr int kDefaultOptions[kNumOptions] = {2, 2, 2, 1, 1, 0, 0, 0};             // = the Config defaults above

inline int optionCount(int i) {
    switch (i) { case OptRoundTime: return int(sizeof kRoundTimes / sizeof kRoundTimes[0]); case OptFreezeTime: return int(sizeof kFreezeTimes / sizeof kFreezeTimes[0]);
                 case OptWinRounds: return int(sizeof kWinRounds / sizeof kWinRounds[0]); case OptFragLimit: return int(sizeof kFragLimits / sizeof kFragLimits[0]);
                 case OptTimeLimit: return int(sizeof kTimeLimits / sizeof kTimeLimits[0]); case OptStartMoney: return int(sizeof kStartMoneys / sizeof kStartMoneys[0]);
                 default: return 2; }
}
inline const char* optionName(int i) {
    static const char* const n[kNumOptions] = {"Round time", "Freeze time", "Rounds to win", "Frag limit", "Time limit", "Start money", "Friendly fire", "Bot knives only"};
    return n[i < 0 ? 0 : (i >= kNumOptions ? kNumOptions - 1 : i)];
}
inline std::string optionValue(int i, int idx) {
    const int n = optionCount(i); idx = idx < 0 ? 0 : (idx >= n ? n - 1 : idx);
    char b[32];
    switch (i) {
        case OptRoundTime: { const int s = int(kRoundTimes[idx]); std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60); break; }
        case OptFreezeTime: std::snprintf(b, sizeof b, "%d sec", int(kFreezeTimes[idx])); break;
        case OptWinRounds: std::snprintf(b, sizeof b, "%d", kWinRounds[idx]); break;
        case OptFragLimit: std::snprintf(b, sizeof b, "%d", kFragLimits[idx]); break;
        case OptTimeLimit: std::snprintf(b, sizeof b, "%d min", int(kTimeLimits[idx]) / 60); break;
        case OptStartMoney: std::snprintf(b, sizeof b, "$%d", kStartMoneys[idx]); break;
        default: return idx ? "On" : "Off";
    }
    return b;
}
inline void applyOptions(Config& c, const int* o) {
    auto at = [&](int i) { const int n = optionCount(i); return o[i] < 0 ? 0 : (o[i] >= n ? n - 1 : o[i]); };
    c.roundTime = kRoundTimes[at(OptRoundTime)]; c.freezeTime = kFreezeTimes[at(OptFreezeTime)]; c.winRounds = kWinRounds[at(OptWinRounds)];
    c.fragLimit = kFragLimits[at(OptFragLimit)]; c.timeLimit = kTimeLimits[at(OptTimeLimit)]; c.startMoney = kStartMoneys[at(OptStartMoney)];
    c.friendlyFire = at(OptFriendlyFire) != 0; c.botKnivesOnly = at(OptBotKnives) != 0;
}

inline const char* name(Mode m) {
    switch (m) {
        case Mode::Classic: return "Classic";
        case Mode::Deathmatch: return "Deathmatch";
        case Mode::TeamDeathmatch: return "Team Deathmatch";
        case Mode::LastManStanding: return "Last Man Standing";
        case Mode::Vip: return "VIP Escort";
    }
    return "Classic";
}

}  // namespace gm
