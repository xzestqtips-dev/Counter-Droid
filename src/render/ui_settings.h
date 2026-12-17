#pragma once

#include <string>

namespace ui {

struct Res {
    const char *label;
    int w, h;
};

constexpr Res kRes[] = {{"Native", 0, 0},
                        {"320 x 240", 320, 240},
                        {"640 x 360", 640, 360},
                        {"640 x 480", 640, 480},
                        {"854 x 480", 854, 480},
                        {"800 x 600", 800, 600},
                        {"960 x 540", 960, 540},
                        {"1024 x 768", 1024, 768},
                        {"1280 x 720", 1280, 720},
                        {"1366 x 768", 1366, 768},
                        {"1280 x 960", 1280, 960},
                        {"1600 x 900", 1600, 900},
                        {"1600 x 1200", 1600, 1200},
                        {"1920 x 1080", 1920, 1080},
                        {"2560 x 1440", 2560, 1440},
                        {"3840 x 2160", 3840, 2160}};
constexpr int kNumRes = int(sizeof kRes / sizeof kRes[0]), kDefaultRes = 8;

inline int resIndexOf(int w, int h) {
    for (int i = 1; i < kNumRes; ++i) {
        if (kRes[i].w == w && kRes[i].h == h) {
            return i;
        }
    }
    return 0;
}

inline int availableRes(int nativeW, int nativeH, int *out) {
    int n = 0;
    for (int i = 1; i < kNumRes; ++i) {
        if (nativeW <= 0 || (kRes[i].w <= nativeW && kRes[i].h <= nativeH)) {
            out[n++] = i;
        }
    }
    out[n++] = 0;
    return n;
}

struct CrossColor {
    const char *name;
    unsigned char r, g, b;
};

constexpr CrossColor kCrossColors[] = {{"Green", 50, 250, 50},
                                       {"Red", 250, 50, 50},
                                       {"Blue", 60, 90, 255},
                                       {"Yellow", 250, 250, 50},
                                       {"Cyan", 50, 250, 250},
                                       {"Pink", 250, 80, 250},
                                       {"White", 255, 255, 255}};
constexpr int kNumCrossColors = int(sizeof kCrossColors / sizeof kCrossColors[0]);
constexpr const char *kCrossSizes[] = {"Very Small", "Small", "Medium", "Large"};
constexpr int kNumCrossSizes = 4;
constexpr int kFovs[] = {90, 100, 110, 120};
constexpr int kNumFovs = 4;
constexpr int kCrossLen[kNumCrossSizes] = {2, 5, 8, 12};

constexpr int kNumSens = 12, kDefaultSens = 3;

inline float sensScale(int i) {
    return float((i < 0 ? 0 : i >= kNumSens ? kNumSens - 1 : i) + 1) * 0.25f;
}

constexpr int kNumDifficulties = 7, kDifficultyMixed = 6;
constexpr int kDifficultyOrder[kNumDifficulties] = {4, 3, 2, 1, 0, 5, kDifficultyMixed};
constexpr const char *kDifficultyNames[kNumDifficulties] = {
    "Best", "Good", "Medium", "Worse", "Bad", "Expert", "Mixed"};

inline int stepDifficulty(int v, int d) {
    int pos = 0;
    for (int i = 0; i < kNumDifficulties; ++i) {
        if (kDifficultyOrder[i] == v) {
            pos = i;
        }
    }
    return kDifficultyOrder[(pos + d + kNumDifficulties) % kNumDifficulties];
}

constexpr int kLevels = 11, kDefaultLevel = 4;

inline float levelValue(int i) {
    return 0.6f + 0.1f * float(i < 0 ? 0 : i >= kLevels ? kLevels - 1 : i);
}

enum Bind {
    bFwd,
    bBack,
    bLeft,
    bRight,
    bJump,
    bDuck,
    bWalk,
    bUse,
    bBuy,
    bDrop,
    bChat,
    bVoice,
    kNumBinds
};

constexpr const char *kBindNames[kNumBinds] = {"Move forward",
                                               "Move back",
                                               "Move left",
                                               "Move right",
                                               "Jump",
                                               "Duck",
                                               "Walk",
                                               "Use / pick up",
                                               "Buy menu",
                                               "Drop weapon",
                                               "Chat",
                                               "Voice chat"};

constexpr int kMaxVolume = 10;
// Voice page values are 0..kMaxVolume steps (10 % each).
constexpr int kDefaultMicVol = 5, kDefaultMicSens = 5;

// Transmit volume: 50 % = unchanged. Boost multiplies on top.
inline float micGain(int vol, bool boost) {
    return float(vol < 0            ? 0
                 : vol > kMaxVolume ? kMaxVolume
                                    : vol) /
           float(kDefaultMicVol) * (boost ? 3.f : 1.f);
}

// Open-mic noise gate (16-bit peak): higher sensitivity = lower gate; 50 % = 775.
inline int micGate(int sens) {
    return 150 + 125 * (kMaxVolume - (sens < 0 ? 0 : sens > kMaxVolume ? kMaxVolume : sens));
}

constexpr int kMaxNameLen = 15;

inline std::string sanitizeName(const std::string &in) {
    std::string out;
    for (char c : in) {
        if (c >= 32 && c < 127 && c != '=' && c != ';' && int(out.size()) < kMaxNameLen) {
            out += c;
        }
    }
    while (!out.empty() && out.back() == ' ') {
        out.pop_back();
    }
    size_t a = 0;
    while (a < out.size() && out[a] == ' ') {
        ++a;
    }
    out = out.substr(a);
    return out.empty() ? std::string("Player") : out;
}

} // namespace ui
