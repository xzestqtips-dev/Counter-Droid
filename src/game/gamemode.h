#pragma once

#include <cstdio>
#include <string>

namespace gm {

enum class Mode { Classic = 0, Deathmatch = 1, TeamDeathmatch = 2, LastManStanding = 3, Vip = 4 };
constexpr int kNumModes = 5;

inline Mode modeFromIndex(int i) {
    return i >= 0 && i < kNumModes ? Mode(i) : Mode::Classic;
}

inline bool isFfa(Mode m) {
    return m == Mode::Deathmatch || m == Mode::LastManStanding;
}

inline bool roundBased(Mode m) {
    return m == Mode::Classic || m == Mode::Vip || m == Mode::LastManStanding;
}

inline bool respawning(Mode m) {
    return m == Mode::Deathmatch || m == Mode::TeamDeathmatch;
}

inline bool teamSized(Mode m) {
    return !isFfa(m);
}
enum class Phase { Freeze, Live, RoundEnd, MatchEnd };

constexpr float kLmsBase = 20.f, kLmsPerAlive = 10.f;

constexpr int kMaxPerTeam = 12;
constexpr int kMaxDmPlayers = 25;

struct Config {
    Mode mode = Mode::Classic;
    int perTeam = 5;
    int dmPlayers = 8;
    int winRounds = 8;
    int maxRounds = 5;
    int fragLimit = 20;
    float timeLimit = 600.f;
    float freezeTime = 5.f, roundTime = 115.f, endDelay = 4.f, matchEndDelay = 15.f;
    int startMoney = 800;
    bool friendlyFire = false;
    bool botKnivesOnly = false;

    int bots() const {
        return teamSized(mode) ? 2 * perTeam - 1 : dmPlayers - 1;
    }

    void clamp() {
        perTeam = perTeam < 1 ? 1 : (perTeam > kMaxPerTeam ? kMaxPerTeam : perTeam);
        dmPlayers = dmPlayers < 2 ? 2 : (dmPlayers > kMaxDmPlayers ? kMaxDmPlayers : dmPlayers);
    }
};

enum Opt {
    OptRoundTime,
    OptFreezeTime,
    OptWinRounds,
    OptFragLimit,
    OptTimeLimit,
    OptStartMoney,
    OptFriendlyFire,
    OptBotKnives,
    kNumOptions
};

constexpr float kRoundTimes[] = {60.f, 90.f, 115.f, 150.f, 180.f, 300.f};
constexpr float kFreezeTimes[] = {0.f, 3.f, 5.f, 10.f, 15.f, 20.f};
constexpr int kWinRounds[] = {3, 5, 8, 10, 16};
constexpr int kFragLimits[] = {10, 20, 30, 50, 100};
constexpr float kTimeLimits[] = {300.f, 600.f, 900.f, 1200.f, 1800.f};
constexpr int kStartMoneys[] = {800, 1600, 3000, 10000, 16000};
constexpr int kDefaultOptions[kNumOptions] = {2, 2, 2, 1, 1, 0, 0, 0};

inline int optionCount(int i) {
    switch (i) {
    case OptRoundTime:
        return int(sizeof kRoundTimes / sizeof kRoundTimes[0]);
    case OptFreezeTime:
        return int(sizeof kFreezeTimes / sizeof kFreezeTimes[0]);
    case OptWinRounds:
        return int(sizeof kWinRounds / sizeof kWinRounds[0]);
    case OptFragLimit:
        return int(sizeof kFragLimits / sizeof kFragLimits[0]);
    case OptTimeLimit:
        return int(sizeof kTimeLimits / sizeof kTimeLimits[0]);
    case OptStartMoney:
        return int(sizeof kStartMoneys / sizeof kStartMoneys[0]);
    default:
        return 2;
    }
}

inline const char *optionName(int i) {
    static const char *const n[kNumOptions] = {"Round time",
                                               "Freeze time",
                                               "Rounds to win",
                                               "Frag limit",
                                               "Time limit",
                                               "Start money",
                                               "Friendly fire",
                                               "Bot knives only"};
    return n[i < 0 ? 0 : (i >= kNumOptions ? kNumOptions - 1 : i)];
}

inline std::string optionValue(int i, int idx) {
    const int n = optionCount(i);
    idx = idx < 0 ? 0 : (idx >= n ? n - 1 : idx);
    char b[32];
    switch (i) {
    case OptRoundTime: {
        const int s = int(kRoundTimes[idx]);
        std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
        break;
    }
    case OptFreezeTime:
        std::snprintf(b, sizeof b, "%d sec", int(kFreezeTimes[idx]));
        break;
    case OptWinRounds:
        std::snprintf(b, sizeof b, "%d", kWinRounds[idx]);
        break;
    case OptFragLimit:
        std::snprintf(b, sizeof b, "%d", kFragLimits[idx]);
        break;
    case OptTimeLimit:
        std::snprintf(b, sizeof b, "%d min", int(kTimeLimits[idx]) / 60);
        break;
    case OptStartMoney:
        std::snprintf(b, sizeof b, "$%d", kStartMoneys[idx]);
        break;
    default:
        return idx ? "On" : "Off";
    }
    return b;
}

inline void applyOptions(Config &c, const int *o) {
    auto at = [&](int i) {
        const int n = optionCount(i);
        return o[i] < 0 ? 0 : (o[i] >= n ? n - 1 : o[i]);
    };
    c.roundTime = kRoundTimes[at(OptRoundTime)];
    c.freezeTime = kFreezeTimes[at(OptFreezeTime)];
    c.winRounds = kWinRounds[at(OptWinRounds)];
    c.fragLimit = kFragLimits[at(OptFragLimit)];
    c.timeLimit = kTimeLimits[at(OptTimeLimit)];
    c.startMoney = kStartMoneys[at(OptStartMoney)];
    c.friendlyFire = at(OptFriendlyFire) != 0;
    c.botKnivesOnly = at(OptBotKnives) != 0;
}

inline const char *name(Mode m) {
    switch (m) {
    case Mode::Classic:
        return "Classic";
    case Mode::Deathmatch:
        return "Deathmatch";
    case Mode::TeamDeathmatch:
        return "Team Deathmatch";
    case Mode::LastManStanding:
        return "Last Man Standing";
    case Mode::Vip:
        return "VIP Escort";
    }
    return "Classic";
}

} // namespace gm
