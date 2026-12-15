#pragma once
// Value tables + helpers for the Options pages (player name, crosshair, sound, video). No SDL here.
#include <string>

namespace ui {

struct Res { const char* label; int w, h; };
// Render resolutions, smallest first (index 0 = Native: every pixel of the screen). The picker only offers what fits inside the device's
// native resolution (availableRes), so nothing above it can be chosen.
constexpr Res kRes[] = {{"Native", 0, 0}, {"320 x 240", 320, 240}, {"640 x 360", 640, 360}, {"640 x 480", 640, 480}, {"854 x 480", 854, 480},
                        {"800 x 600", 800, 600}, {"960 x 540", 960, 540}, {"1024 x 768", 1024, 768}, {"1280 x 720", 1280, 720}, {"1366 x 768", 1366, 768},
                        {"1280 x 960", 1280, 960}, {"1600 x 900", 1600, 900}, {"1600 x 1200", 1600, 1200}, {"1920 x 1080", 1920, 1080},
                        {"2560 x 1440", 2560, 1440}, {"3840 x 2160", 3840, 2160}};
constexpr int kNumRes = int(sizeof kRes / sizeof kRes[0]), kDefaultRes = 8;       // the window opens at 1280 x 720

inline int resIndexOf(int w, int h) { for (int i = 1; i < kNumRes; ++i) if (kRes[i].w == w && kRes[i].h == h) return i; return 0; }

// Indices into kRes that fit the device (landscape size nativeW x nativeH), smallest first, Native last. Returns how many (out needs kNumRes room).
inline int availableRes(int nativeW, int nativeH, int* out) {
    int n = 0;
    for (int i = 1; i < kNumRes; ++i) if (nativeW <= 0 || (kRes[i].w <= nativeW && kRes[i].h <= nativeH)) out[n++] = i;
    out[n++] = 0;
    return n;
}

struct CrossColor { const char* name; unsigned char r, g, b; };
constexpr CrossColor kCrossColors[] = {{"Green", 50, 250, 50}, {"Red", 250, 50, 50}, {"Blue", 60, 90, 255}, {"Yellow", 250, 250, 50},
                                       {"Cyan", 50, 250, 250}, {"Pink", 250, 80, 250}, {"White", 255, 255, 255}};
constexpr int kNumCrossColors = int(sizeof kCrossColors / sizeof kCrossColors[0]);
constexpr const char* kCrossSizes[] = {"Very Small", "Small", "Medium", "Large"};
constexpr int kNumCrossSizes = 4;
constexpr int kCrossLen[kNumCrossSizes] = {2, 5, 8, 12};                              // arm length in pixels at 720p

// Look sensitivity steps for Options > Touch: index 0..kNumSens-1 = 0.25x .. 3.0x of the built-in speed (index kDefaultSens = 1.0x).
constexpr int kNumSens = 12, kDefaultSens = 3;
inline float sensScale(int i) { return float((i < 0 ? 0 : i >= kNumSens ? kNumSens - 1 : i) + 1) * 0.25f; }

// Bot difficulty (Options > Game, New Game > Game Mode). Values are bot skill indices (0 best .. 4 bad, 5 expert) plus kDifficultyMixed
// (a random skill per bot = bot::kSkillMixed); the picker walks them easiest -> hardest, Mixed last.
constexpr int kNumDifficulties = 7, kDifficultyMixed = 6;
constexpr int kDifficultyOrder[kNumDifficulties] = {4, 3, 2, 1, 0, 5, kDifficultyMixed};
constexpr const char* kDifficultyNames[kNumDifficulties] = {"Best", "Good", "Medium", "Worse", "Bad", "Expert", "Mixed"};   // by value
inline int stepDifficulty(int v, int d) {
    int pos = 0; for (int i = 0; i < kNumDifficulties; ++i) if (kDifficultyOrder[i] == v) pos = i;
    return kDifficultyOrder[(pos + d + kNumDifficulties) % kNumDifficulties];
}

// Options > Video: Gamma / Brightness sliders, kLevels steps. Step kDefaultLevel = 1.0 (the picture untouched), 0.1 per step.
constexpr int kLevels = 11, kDefaultLevel = 4;
inline float levelValue(int i) { return 0.6f + 0.1f * float(i < 0 ? 0 : i >= kLevels ? kLevels - 1 : i); }

// Options > Keyboard: the keys the game reads itself (scancodes live in MenuSettings::keys, 0 = unbound).
enum Bind { bFwd, bBack, bLeft, bRight, bJump, bDuck, bWalk, bUse, bBuy, bDrop, bChat, kNumBinds };
constexpr const char* kBindNames[kNumBinds] = {"Move forward", "Move back", "Move left", "Move right", "Jump", "Duck", "Walk", "Use / pick up", "Buy menu", "Drop weapon", "Chat"};

constexpr int kMaxVolume = 10;                                                     // volume steps: 0..10 = 0..100 %
constexpr int kMaxNameLen = 15;                                                    // same as bot::kMaxNameLen

// Printable ASCII only, no '=' / ';' (config file), trimmed, at most kMaxNameLen characters; "Player" when nothing is left.
inline std::string sanitizeName(const std::string& in) {
    std::string out;
    for (char c : in) if (c >= 32 && c < 127 && c != '=' && c != ';' && int(out.size()) < kMaxNameLen) out += c;
    while (!out.empty() && out.back() == ' ') out.pop_back();
    size_t a = 0; while (a < out.size() && out[a] == ' ') ++a;
    out = out.substr(a);
    return out.empty() ? std::string("Player") : out;
}

}  // namespace ui
