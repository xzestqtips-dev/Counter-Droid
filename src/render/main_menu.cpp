#include "render/main_menu.h"
#include "platform/gamefs.h"
#include "platform/bindcodes.h"
#include "render/retro_ui.h"
#include "render/crosshair.h"
#include "stb_image.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

using namespace retro;

namespace {
enum PauseId { pResume = 0, pDrop, pRestart, pMap, pTeam, pModel, pOptions, pMain, pQuit };

enum MainId {
    idResume = 0,
    idNew = 1,
    idMulti = 2,
    idOptions = 3,
    idQuit = 4,
    idDisconnect = 5,
    idDrop = 6,
    idRestart = 7,
    idMap = 8,
    idTeam = 9,
    idModel = 10
};

std::string tr(const std::string &t) {
    static const char *const tab[][2] = {{"GameMenu_ResumeGame", "Resume Game"},
                                         {"GameMenu_Disconnect", "Disconnect"},
                                         {"GameMenu_NewGame", "New Game"},
                                         {"GameMenu_FindServers", "Find Servers"},
                                         {"GameMenu_Options", "Options"},
                                         {"GameMenu_Quit", "Quit"},
                                         {"PlayerName", "Player name"},
                                         {"CrosshairDescription", "Crosshair appearance"},
                                         {"ReverseMouse", "Reverse mouse"},
                                         {"ReverseMouseLabel", "Invert up/down"},
                                         {"RawInput", "Raw input"},
                                         {"MouseSensitivity", "Mouse sensitivity"},
                                         {"Resolution", "Resolution"},
                                         {"DisplayMode", "Aspect ratio"},
                                         {"Windowed", "Windowed"},
                                         {"StretchAspect", "Stretch to fill"},
                                         {"EnableVoice", "Enable voice in this game"},
                                         {"BoostMicrophone", "Boost microphone gain"},
                                         {"TestMicrophone", "Test microphone"},
                                         {"VoiceTransmitVolume", "Voice transmit volume"},
                                         {"VoiceReceiveVolume", "Voice receive volume"},
                                         {"VoiceOverdrive", "Voice overdrive"},
                                         {"PushToTalk", "Push to talk"},
                                         {"MicSensitivity", "Mic sensitivity"}};
    if (t.empty() || t[0] != '#') {
        return t;
    }
    const std::string k = t.substr(t.find('_') == std::string::npos ? 1 : t.find('_', 1) + 1);
    for (const auto &e : tab) {
        if (k == e[0]) {
            return e[1];
        }
    }
    std::string out;
    for (char ch : k) {
        if (!out.empty() && SDL_isupper((unsigned char)ch) &&
            SDL_islower((unsigned char)out.back())) {
            out += ' ';
        }
        out += ch;
    }
    return out;
}

bool hit(const SDL_FRect &c, float px, float py) {
    return px >= c.x && px <= c.x + c.w && py >= c.y && py <= c.y + c.h;
}

float windowFrame(
    SDL_Renderer *r, float x, float y, float w, float h, float U, int u, const char *title) {
    box(r, x, y, w, h, U + 1, kWin, true);
    const float pad = 4 * U, tbH = 12 * U;
    box(r, x + pad / 2, y + pad / 2, w - pad, tbH, 1, kBar, true);
    for (int i = 0; i < 6; ++i) {
        fill(r,
             x + pad / 2 + 1,
             y + pad / 2 + 1 + float(i) * (tbH - 2) / 12.f,
             w - pad - 2,
             (tbH - 2) / 12.f,
             SDL_Color{255, 255, 255, (unsigned char)(26 - i * 4)});
    }
    for (float sx : {x + 1.5f * U, x + w - 2.5f * U}) {
        for (float sy : {y + 1.5f * U, y + h - 2.5f * U}) {
            fill(r, sx, sy, U, U, kWinLite);
            fill(r, sx + U, sy + U, U, U, kWinDark);
        }
    }
    text(r, title, x + pad + 2 * U, y + pad / 2 + (tbH - 8 * U) / 2, u, kBright);
    return y + pad / 2 + tbH + pad;
}

void scanlines(SDL_Renderer *r, float x, float y, float w, float h, float U) {
    for (float sy = y + 2; sy < y + h - 2; sy += 2 * U) {
        fill(r, x + 1, sy, w - 2, std::max(1.f, U / 2), SDL_Color{0, 0, 0, 38});
    }
}

enum OptKind { okValue, okName, okSlider, okAction };

struct OptItem {
    const char *group;
    const char *label;
    int kind;
    int id;
};

using S_ = MainMenu::Setting;
using A_ = MainMenu::Action;

const OptItem kOptMulti[] = {{"res", "NameEntry", okName, 0},
                             {"res", "CrosshairSizeComboBox", okValue, int(S_::CrossSize)},
                             {"res", "CrosshairColorComboBox", okValue, int(S_::CrossColor)}};
const OptItem kOptMouse[] = {{"res", "ReverseMouse", okValue, int(S_::InvertY)},
                             {"res", "RawInput", okValue, int(S_::RawInput)},
                             {"res", "Slider", okValue, int(S_::MouseSens)}};
const OptItem kOptVideo[] = {{"res", "Resolution", okValue, int(S_::Resolution)},
                             {"res", "AspectRatio", okValue, int(S_::Aspect)},
                             {"res", "Windowed", okAction, int(A_::ToggleFullscreen)},
                             {"res", "StretchAspect", okValue, int(S_::Stretch)},
                             {"res", "Gamma", okValue, int(S_::Gamma)},
                             {"res", "Brightness", okValue, int(S_::Brightness)}};

const OptItem kOptKeys[] = {{"Keys", "", okAction, 0},
                            {"Keys", "", okAction, 0},
                            {"Keys", "", okAction, 0},
                            {"Keys", "", okAction, 0},
                            {"Keys", "", okAction, 0},
                            {"Keys", "", okAction, 0},
                            {"Keys", "", okAction, 0},
                            {"Keys", "", okAction, 0},
                            {"Keys", "", okAction, 0},
                            {"Keys", "", okAction, 0},
                            {"Keys", "", okAction, 0},
                            {"Keys", "", okAction, 0},
                            {"Keys", "", okAction, 0}};
static_assert(sizeof kOptKeys / sizeof kOptKeys[0] == ui::kNumBinds + 1,
              "one row per binding + Use Defaults");
constexpr int kTabKeys = 1;

inline int layoutOf(int tab) {
    return tab == 0 ? 0 : tab == 2 ? 1 : tab == 3 ? 2 : tab == 7 ? 3 : -1;
}

const OptItem kOptGame[] = {{"Game", "Team", okAction, int(A_::ToggleTeam)},
                            {"Game", "Kill messages", okAction, int(A_::ToggleDebug)},
                            {"Game", "Bot difficulty", okValue, int(S_::BotSkill)},
                            {"Game", "Flash on kill", okAction, int(A_::ToggleKillFlash)},
                            {"Game", "FPS counter", okAction, int(A_::ToggleFps)},
                            {"Game", "Left hand", okAction, int(A_::ToggleLeftHand)},
                            {"Game", "Field of view", okValue, int(S_::Fov)}};
const OptItem kOptTouch[] = {{"Look", "Touch sensitivity", okValue, int(S_::TouchSens)}};
const OptItem kOptAudio[] = {{"Volume", "Master volume", okSlider, int(S_::VolMaster)},
                             {"Volume", "Sound effects", okSlider, int(S_::VolFx)},
                             {"Volume", "Music", okSlider, int(S_::VolMusic)}};
// Voice page: labels are the fieldNames in OptionsSubVoice.res (in its tabPosition order).
// PushToTalk and MicSens are not in the original page; loadResources() adds their controls.
const OptItem kOptVoice[] = {{"res", "voice_modenable", okValue, int(S_::VoiceEnable)},
                             {"res", "#GameUI_MicrophoneVolume", okSlider, int(S_::MicVol)},
                             {"res", "VoiceReceive", okSlider, int(S_::VolVoice)},
                             {"res", "TestMicrophone", okAction, int(A_::TestMic)},
                             {"res", "VoiceOverdrive", okSlider, int(S_::Overdrive)},
                             {"res", "MicBoost", okValue, int(S_::MicBoost)},
                             {"res", "PushToTalk", okValue, int(S_::VoicePtt)},
                             {"res", "MicSens", okSlider, int(S_::MicSens)}};
constexpr int kTabVoice = 7;

int sliderValue(const MenuSettings &s, int id) {
    switch (S_(id)) {
    case S_::VolMaster:
        return s.volMaster;
    case S_::VolFx:
        return s.volFx;
    case S_::VolMusic:
        return s.volMusic;
    case S_::VolVoice:
        return s.volVoice;
    case S_::MicVol:
        return s.micVol;
    case S_::Overdrive:
        return s.overdrive;
    case S_::MicSens:
        return s.micSens;
    default:
        return 0;
    }
}

#define TAB(a)                                                                                     \
    n = int(sizeof a / sizeof a[0]);                                                               \
    return a

const OptItem *optItems(int tab, int &n) {
    switch (tab) {
    case 0:
        TAB(kOptMulti);
    case 1:
        TAB(kOptKeys);
    case 2:
        TAB(kOptMouse);
    case 3:
        TAB(kOptVideo);
    case 4:
        TAB(kOptGame);
    case 5:
        TAB(kOptTouch);
    case kTabVoice:
        TAB(kOptVoice);
    default:
        TAB(kOptAudio);
    }
}

#undef TAB
} // namespace

const char *const kOptTabNames[8] = {
    "Multiplayer", "Keyboard", "Mouse", "Video", "Advanced", "Touch", "Audio", "Voice"};
const char *const kTeamNames[2] = {"Terrorists", "Counter-Terrorists"};
const char *const kModelNames[2][4] = {
    {"Phoenix Connexion", "Elite Crew", "Arctic Avengers", "Guerilla Warfare"},
    {"Seal Team 6", "GSG-9", "SAS", "GIGN"}};

std::vector<int> MainMenu::mainIds() const {
    std::vector<int> v;
    for (const GameItem &m : menu_) {
        if ((inGame_ || !m.onlyInGame) && (m.id != idMap || maps_.size() > 1)) {
            v.push_back(m.id);
        }
    }
    if (v.empty()) {
        v = {idNew, idMulti, idOptions, idQuit};
    }
    return v;
}

int MainMenu::pauseRows(int *out) const {
    int n = 0;
    out[n++] = pResume;
    out[n++] = pDrop;
    out[n++] = pRestart;
    if (maps_.size() > 1) {
        out[n++] = pMap;
    }
    out[n++] = pTeam;
    out[n++] = pModel;
    out[n++] = pOptions;
    out[n++] = pMain;
    out[n++] = pQuit;
    return n;
}

int MainMenu::pauseRowOf(int id) const {
    int r[10];
    const int n = pauseRows(r);
    for (int i = 0; i < n; ++i) {
        if (r[i] == id) {
            return i;
        }
    }
    return 0;
}

int MainMenu::optItemCount() const {
    int n;
    optItems(optTab_, n);
    return n;
}

int MainMenu::rowCount() const {
    switch (page_) {
    case kPause: {
        int r[10];
        return pauseRows(r);
    }
    case kMap:
        return int(maps_.size()) + 1;
    case kMulti:
        return 3;
    case kHotspot:
    case kRouter:
        return 6;
    case kMain:
        return int(mainIds().size());
    case kOptions:
        return kOptTabs + optItemCount() + 3;
    case kMode:
        return 6 + modeOptCount();
    case kTeam:
        return 3;
    case kModel:
        return 6;
    default:
        return 3;
    }
}

int MainMenu::modeOptions(int *out) const {
    static const int classic[] = {gm::OptRoundTime,
                                  gm::OptFreezeTime,
                                  gm::OptWinRounds,
                                  gm::OptStartMoney,
                                  gm::OptFriendlyFire,
                                  gm::OptBotKnives};
    static const int dmatch[] = {
        gm::OptFragLimit, gm::OptTimeLimit, gm::OptStartMoney, gm::OptBotKnives};
    static const int tdm[] = {gm::OptFragLimit,
                              gm::OptTimeLimit,
                              gm::OptStartMoney,
                              gm::OptFriendlyFire,
                              gm::OptBotKnives};
    static const int lms[] = {
        gm::OptRoundTime, gm::OptFreezeTime, gm::OptStartMoney, gm::OptBotKnives};
    static const int vip[] = {gm::OptRoundTime,
                              gm::OptFreezeTime,
                              gm::OptWinRounds,
                              gm::OptStartMoney,
                              gm::OptFriendlyFire,
                              gm::OptBotKnives};
    const int *src = classic;
    int n = int(sizeof classic / sizeof classic[0]);
    switch (gm::modeFromIndex(mode_)) {
    case gm::Mode::Deathmatch:
        src = dmatch;
        n = int(sizeof dmatch / sizeof dmatch[0]);
        break;
    case gm::Mode::TeamDeathmatch:
        src = tdm;
        n = int(sizeof tdm / sizeof tdm[0]);
        break;
    case gm::Mode::LastManStanding:
        src = lms;
        n = int(sizeof lms / sizeof lms[0]);
        break;
    case gm::Mode::Vip:
        src = vip;
        n = int(sizeof vip / sizeof vip[0]);
        break;
    default:
        break;
    }
    for (int i = 0; i < n; ++i) {
        out[i] = src[i];
    }
    return n;
}

void MainMenu::back() {
    const int from = page_;
    auto toPause = [&](int id) {
        page_ = kMain;
        const std::vector<int> v = mainIds();
        sel_ = 0;
        const int want = id == pMap     ? int(idMap)
                         : id == pTeam  ? int(idTeam)
                         : id == pModel ? int(idModel)
                                        : int(idOptions);
        for (size_t i = 0; i < v.size(); ++i) {
            if (v[i] == want) {
                sel_ = int(i);
            }
        }
        pickCt_ = appliedCt_;
        pickModel_ = appliedModel_;
        fromPause_ = modelDirect_ = false;
    };
    if (from == kHotspot || from == kRouter) {
        status_.clear();
    }
    if (from == kMap) {
        toPause(pMap);
        return;
    }
    if (from == kModel && fromPause_ && modelDirect_) {
        toPause(pModel);
        return;
    }
    if (from == kTeam && fromPause_) {
        toPause(pTeam);
        return;
    }
    if (from == kModel) {
        page_ = kTeam;
        sel_ = pickCt_ ? 1 : 0;
        return;
    }
    if (from == kTeam) {
        page_ = kMode;
        sel_ = modeNextRow();
        return;
    }
    if (from == kOptions) {
        haveSnap_ = false;
    }
    if (inGame_ && from == kOptions) {
        toPause(pOptions);
        return;
    }
    page_ = kMain;
    const int want = from == kOptions ? int(idOptions) : from == kMode ? int(idNew) : int(idMulti);
    const std::vector<int> ids = mainIds();
    sel_ = 0;
    for (size_t i = 0; i < ids.size(); ++i) {
        if (ids[i] == want) {
            sel_ = int(i);
        }
    }
}

MainMenu::Action MainMenu::closeOptions(bool cancel) {
    const bool had = haveSnap_;
    back();
    return cancel && had ? Action::OptionsCancel : Action::OptionsApply;
}

MainMenu::Action MainMenu::activate(int row, bool tap) {
    if (page_ == kPause) {
        int ids[10];
        pauseRows(ids);
        switch (ids[std::clamp(row, 0, rowCount() - 1)]) {
        case pResume:
            return Action::Resume;
        case pDrop:
            return dropName_.empty() ? Action::None : Action::Drop;
        case pRestart:
            return Action::NewGame;
        case pMap:
            page_ = kMap;
            sel_ = mapCur_;
            return Action::None;
        case pTeam:
            return Action::VguiTeam;
        case pModel:
            fromPause_ = modelDirect_ = true;
            page_ = kModel;
            sel_ = pickModel_;
            return Action::None;
        case pOptions:
            page_ = kOptions;
            optTab_ = 0;
            sel_ = 0;
            haveSnap_ = false;
            return Action::None;
        case pMain:
            return Action::MainMenu;
        default:
            return Action::Quit;
        }
    }
    if (page_ == kMap) {
        if (row >= int(maps_.size())) {
            back();
            return Action::None;
        }
        mapPick_ = row;
        return Action::ChangeMap;
    }
    if (page_ == kMode) {
        if (row == 0) {
            mode_ = (mode_ + 1) % gm::kNumModes;
            return Action::CycleMode;
        }
        if (row == 1) {
            return Action::CycleSize;
        }
        const int n = modeOptCount();
        if (row == 2) {
            setting_ = Setting::BotSkill;
            settingDirOut_ = optDir_;
            return Action::CycleSetting;
        }
        if (row < 3 + n) {
            int ids[gm::kNumOptions];
            modeOptions(ids);
            optIdx_ = ids[row - 3];
            optDirOut_ = optDir_;
            return Action::CycleOption;
        }
        if (row == 3 + n) {
            hostLan_ = !hostLan_;
            return Action::None;
        }
        if (row == 4 + n) {
            back();
            return Action::None;
        }
        page_ = kTeam;
        sel_ = pickCt_ ? 1 : 0;
        return Action::None;
    }
    if (page_ == kTeam) {
        if (row == 2) {
            back();
            return Action::None;
        }
        pickCt_ = row == 1;
        page_ = kModel;
        modelDirect_ = false;
        sel_ = pickModel_;
        return Action::None;
    }
    if (page_ == kModel) {
        if (row < 4) {
            setSel(row);
            return tap ? Action::None : Action::NewGame;
        }
        if (row == 4) {
            back();
            return Action::None;
        }
        return Action::NewGame;
    }
    if (page_ == kMain) {
        switch (mainIds()[size_t(row)]) {
        case idResume:
            return Action::Resume;
        case idMulti:
            page_ = kHotspot;
            sel_ = 0;
            status_.clear();
            return Action::None;
        case idNew:
            page_ = kMode;
            sel_ = modeNextRow();
            return Action::None;
        case idOptions:
            page_ = kOptions;
            optTab_ = 0;
            sel_ = 0;
            haveSnap_ = false;
            return Action::None;
        case idQuit:
            return Action::Quit;
        case idDisconnect:
            return Action::MainMenu;
        case idDrop:
            return dropName_.empty() ? Action::None : Action::Drop;
        case idRestart:
            return Action::NewGame;
        case idMap:
            page_ = kMap;
            sel_ = mapCur_;
            return Action::None;
        case idTeam:
            fromPause_ = true;
            modelDirect_ = false;
            page_ = kTeam;
            sel_ = pickCt_ ? 1 : 0;
            return Action::None;
        case idModel:
            fromPause_ = modelDirect_ = true;
            page_ = kModel;
            sel_ = pickModel_;
            return Action::None;
        }
    } else if (page_ == kOptions) {
        const int n = optItemCount();
        if (row < kOptTabs) {
            optTab_ = row;
            return Action::None;
        }
        if (row >= kOptTabs + n) {
            const int b = row - kOptTabs - n;
            if (b == 0) {
                return closeOptions(false);
            }
            if (b == 1) {
                return closeOptions(true);
            }
            haveSnap_ = false;
            return Action::OptionsApply;
        }
        if (optTab_ == kTabKeys) {
            if (row - kOptTabs >= ui::kNumBinds) {
                return Action::BindDefaults;
            }
            capturing_ = true;
            capIdx_ = row - kOptTabs;
            return Action::None;
        }
        int cnt;
        const OptItem &it = optItems(optTab_, cnt)[row - kOptTabs];
        if (it.kind == okName) {
            return Action::EditName;
        }
        if (it.kind == okAction) {
            return Action(it.id);
        }
        setting_ = Setting(it.id);
        settingDirOut_ = setDir_;
        settingAbs_ = -1;
        return Action::CycleSetting;
    } else if (page_ == kMulti) {
        if (row == 0) {
            page_ = kHotspot;
            sel_ = 0;
            status_.clear();
        } else if (row == 1) {
            page_ = kRouter;
            sel_ = 0;
            status_.clear();
        } else {
            back();
        }
    } else if ((page_ == kHotspot || page_ == kRouter) && row >= 4) {
        page_ = row == 4 ? kHotspot : kRouter;
        sel_ = row;
        status_.clear();
    } else if (page_ == kHotspot) {
        lanRouter_ = false;
        if (row == 0) {
            return Action::MultiCreate;
        }
        if (row == 1) {
            ipEditing_ = true;
            ipEdit_ = ip_;
            return Action::EditIp;
        }
        if (row == 2) {
            return Action::MultiConnect;
        }
        back();
    } else if (page_ == kRouter) {
        lanRouter_ = true;
        if (row == 0) {
            return Action::MultiCreate;
        }
        if (row == 1) {
            return Action::MultiFind;
        }
        if (row == 2) {
            return Action::MultiConnect;
        }
        back();
    }
    return Action::None;
}

void MainMenu::onText(const char *t) {
    if (ipEditing_ && t) {
        for (; *t; ++t) {
            const char c = *t;
            if (((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                 c == '.' || c == '-' || c == ':') &&
                ipEdit_.size() < 40) {
                ipEdit_ += c;
            }
        }
        return;
    }
    if (!editing_ || !t) {
        return;
    }
    for (; *t; ++t) {
        const unsigned char c = static_cast<unsigned char>(*t);
        if (c >= 32 && c < 127 && c != '=' && c != ';' && int(edit_.size()) < ui::kMaxNameLen) {
            edit_ += char(c);
        }
    }
}

MainMenu::Action MainMenu::onBindCode(int code) {
    if (!capturing_ || code <= 0) {
        return Action::None;
    }
    capturing_ = false;
    bindIdxOut_ = capIdx_;
    bindKeyOut_ = code;
    return Action::BindKey;
}

MainMenu::Action MainMenu::onKey(SDL_Scancode sc) {
    if (capturing_) {
        capturing_ = false;
        if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_UNKNOWN) {
            return Action::None;
        }
        bindIdxOut_ = capIdx_;
        bindKeyOut_ = int(sc);
        return Action::BindKey;
    }
    if (ipEditing_) {
        if (sc == SDL_SCANCODE_ESCAPE) {
            ipEditing_ = false;
            return Action::IpCancel;
        }
        if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) {
            ipEditing_ = false;
            if (!ipEdit_.empty()) {
                ip_ = ipEdit_;
            }
            return Action::IpDone;
        }
        if (sc == SDL_SCANCODE_BACKSPACE && !ipEdit_.empty()) {
            ipEdit_.pop_back();
        }
        return Action::None;
    }
    if (editing_) {
        if (sc == SDL_SCANCODE_ESCAPE) {
            editing_ = false;
            return Action::NameCancel;
        }
        if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) {
            editing_ = false;
            return Action::NameDone;
        }
        if (sc == SDL_SCANCODE_BACKSPACE && !edit_.empty()) {
            edit_.pop_back();
        }
        return Action::None;
    }
    const int n = rowCount();
    if (sc == SDL_SCANCODE_ESCAPE && page_ == kOptions) {
        return closeOptions(true);
    }
    if (sc == SDL_SCANCODE_ESCAPE) {
        if (page_ == kPause) {
            return Action::Resume;
        }
        if (page_ != kMain) {
            back();
        } else if (inGame_) {
            return Action::Resume;
        }
        return Action::None;
    }
    if (page_ == kModel && (sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_RIGHT)) {
        const int d = sc == SDL_SCANCODE_RIGHT ? 1 : -1;
        setSel(sel_ < 4 ? (sel_ + 4 + d) % 4 : (sel_ == 4 ? 5 : 4));
        return Action::None;
    }
    if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_W) {
        setSel((sel_ + n - 1) % n);
        return Action::None;
    }
    if (sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_S) {
        setSel((sel_ + 1) % n);
        return Action::None;
    }
    if (page_ == kOptions && (sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_RIGHT)) {
        const int d = sc == SDL_SCANCODE_RIGHT ? 1 : -1, items = optItemCount();
        if (sel_ < kOptTabs) {
            optTab_ = (optTab_ + d + kOptTabs) % kOptTabs;
            sel_ = optTab_;
            return Action::None;
        }
        if (sel_ < kOptTabs + items && optTab_ == kTabKeys) {
            return Action::None;
        }
        if (sel_ < kOptTabs + items) {
            setDir_ = d;
            const Action act = activate(sel_);
            setDir_ = 1;
            return act;
        }
        const int b = sel_ - kOptTabs - items;
        setSel(kOptTabs + items + (b + d + 3) % 3);
        return Action::None;
    }
    if (page_ == kMode && (sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_RIGHT)) {
        const int n = modeOptCount();
        if (sel_ < 4 + n) {
            optDir_ = sc == SDL_SCANCODE_RIGHT ? 1 : -1;
            const Action act = activate(sel_);
            optDir_ = 1;
            return act;
        }
        setSel(sel_ == 4 + n ? 5 + n : 4 + n);
        return Action::None;
    }
    if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER || sc == SDL_SCANCODE_SPACE) {
        return activate(sel_);
    }
    if ((page_ == kMain || page_ == kPause || page_ == kMap || page_ == kTeam || page_ == kModel ||
         page_ == kMulti || page_ == kHotspot || page_ == kRouter) &&
        sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) {
        const int i = int(sc - SDL_SCANCODE_1);
        if (page_ == kTeam && i < 2) {
            sel_ = i;
            return activate(i);
        }
        if (page_ == kMap && i < int(maps_.size())) {
            sel_ = i;
            return activate(i);
        }
        if (page_ == kModel && i < 4) {
            setSel(i);
            return Action::None;
        }
        if ((page_ == kMain || page_ == kPause || page_ == kMulti || page_ == kHotspot ||
             page_ == kRouter) &&
            i < n) {
            sel_ = i;
            return activate(i);
        }
    }
    return Action::None;
}

void MainMenu::onMove(float px, float py) {
    for (size_t i = 0; i < rows_.size(); ++i) {
        if (hit(rows_[i], px, py)) {
            setSel(int(i));
            return;
        }
    }
}

MainMenu::Action MainMenu::onTap(float px, float py) {
    if (editing_) {
        editing_ = false;
        return Action::NameDone;
    }
    if (ipEditing_) {
        ipEditing_ = false;
        if (!ipEdit_.empty()) {
            ip_ = ipEdit_;
        }
        return Action::IpDone;
    }
    if (capturing_) {
        capturing_ = false;
        return Action::None;
    }
    for (size_t i = 0; i < rows_.size(); ++i) {
        if (hit(rows_[i], px, py)) {
            setSel(int(i));
            if (page_ == kOptions && optTab_ != kTabKeys && int(i) >= kOptTabs &&
                int(i) < kOptTabs + optItemCount()) {
                int cnt;
                const OptItem &it = optItems(optTab_, cnt)[int(i) - kOptTabs];
                const Track &tr_ = i < track_.size() ? track_[i] : Track{};
                if (it.kind == okSlider && tr_.w > 0 && px >= tr_.hit0 && px <= tr_.hit1) {
                    setting_ = Setting(it.id);
                    settingDirOut_ = 1;
                    settingAbs_ = int(
                        std::clamp((px - tr_.x) / tr_.w, 0.f, 1.f) * float(ui::kMaxVolume) + .5f);
                    return Action::CycleSetting;
                }
                if (optTab_ == 3 &&
                    (it.id == int(Setting::Gamma) || it.id == int(Setting::Brightness))) {
                    const SDL_FRect &q = rows_[i];
                    const float f = std::clamp((px - (q.x + q.w * .04f)) / (q.w * .92f), 0.f, 1.f);
                    setting_ = Setting(it.id);
                    settingDirOut_ = 1;
                    settingAbs_ = int(f * float(ui::kLevels - 1) + .5f);
                    return Action::CycleSetting;
                }
            }
            return activate(int(i), true);
        }
    }
    return Action::None;
}

void MainMenu::loadBackground(SDL_Renderer *r, const std::string &assets) {
    if (bg_) {
        SDL_DestroyTexture(bg_);
        bg_ = nullptr;
    }
    SDL_Surface *all = SDL_CreateSurface(1280, 1024, SDL_PIXELFORMAT_RGBA32);
    if (!all) {
        return;
    }
    int loaded = 0;
    for (int i = 0; i < 20; ++i) {
        size_t n = 0;
        void *d = gfs::load(
            (assets + "resource/background/bg_new-" + std::to_string(i) + ".tga").c_str(), &n);
        if (!d) {
            continue;
        }
        int tw = 0, th = 0, ch = 0;
        unsigned char *px =
            stbi_load_from_memory(static_cast<const unsigned char *>(d), int(n), &tw, &th, &ch, 4);
        SDL_free(d);
        if (!px) {
            continue;
        }
        SDL_Surface *t = SDL_CreateSurfaceFrom(tw, th, SDL_PIXELFORMAT_RGBA32, px, tw * 4);
        const SDL_Rect dst{(i % 5) * 256, (i / 5) * 256, tw, th};
        SDL_SetSurfaceBlendMode(t, SDL_BLENDMODE_NONE);
        if (SDL_BlitSurface(t, nullptr, all, &dst)) {
            ++loaded;
        }
        SDL_DestroySurface(t);
        stbi_image_free(px);
    }
    if (loaded == 20) {
        bg_ = SDL_CreateTextureFromSurface(r, all);
        if (bg_) {
            SDL_SetTextureScaleMode(bg_, SDL_SCALEMODE_LINEAR);
        }
    }
    SDL_DestroySurface(all);
}

void MainMenu::showTeamPage() {
    fromPause_ = true;
    modelDirect_ = false;
    page_ = kTeam;
    sel_ = pickCt_ ? 1 : 0;
}

void MainMenu::loadResources(const std::string &assets) {
    const std::string dir = assets + "resource/";
    retro::loadFont(dir + "menu.ttf");
    menu_.clear();
    const res::Node gm_ = res::load(dir + "GameMenu.res");
    for (const res::Node &n : gm_.kids) {
        const std::string cmd = n.str("command");
        const int id = cmd == "ResumeGame"                        ? idResume
                       : cmd == "Disconnect"                      ? idDisconnect
                       : cmd == "OpenCreateMultiplayerGameDialog" ? idNew
                       : cmd == "OpenServerBrowser"               ? idMulti
                       : cmd == "OpenOptionsDialog"               ? idOptions
                       : cmd == "Quit"                            ? idQuit
                       : cmd == "engine drop"                     ? idDrop
                       : cmd == "engine restart"                  ? idRestart
                       : cmd == "engine changemap"                ? idMap
                       : cmd == "engine jointeam"                 ? idTeam
                       : cmd == "engine joinclass"                ? idModel
                                                                  : -1;
        if (id >= 0) {
            menu_.push_back({tr(n.str("label")), id, n.num("OnlyInGame") != 0});
        }
    }
    static const char *const files[4] = {"OptionsSubMultiplayer.res",
                                         "OptionsSubMouse.res",
                                         "OptionsSubVideo.res",
                                         "OptionsSubVoice.res"};
    for (int i = 0; i < 4; ++i) {
        layout_[i] = res::load(dir + files[i]);
    }
    {
        // Push to talk and Mic sensitivity go into the space the Miles label leaves free.
        auto ctl = [](const char *key,
                      std::initializer_list<std::pair<const char *, const char *>> kv) {
            res::Node n;
            n.key = key;
            for (const auto &p : kv) {
                res::Node k;
                k.key = p.first;
                k.value = p.second;
                n.kids.push_back(k);
            }
            return n;
        };
        std::vector<res::Node> &v = layout_[3].kids;
        v.push_back(ctl("PushToTalk",
                        {{"ControlName", "CheckButton"},
                         {"fieldName", "PushToTalk"},
                         {"xpos", "33"},
                         {"ypos", "240"},
                         {"wide", "250"},
                         {"tall", "28"},
                         {"labelText", "#GameUI_PushToTalk"}}));
        v.push_back(ctl("MicSensLabel",
                        {{"ControlName", "Label"},
                         {"fieldName", "MicSensLabel"},
                         {"xpos", "246"},
                         {"ypos", "206"},
                         {"wide", "180"},
                         {"tall", "16"},
                         {"labelText", "#GameUI_MicSensitivity"}}));
        v.push_back(ctl("MicSens",
                        {{"ControlName", "CCvarSlider"},
                         {"fieldName", "MicSens"},
                         {"xpos", "246"},
                         {"ypos", "222"},
                         {"wide", "160"},
                         {"tall", "34"}}));
    }
}

void MainMenu::draw(SDL_Renderer *r, int w, int h, float dt, const MenuSettings &s) {
    t_ += dt;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    const int u = std::clamp(h / 180, 2, 7);
    const float U = float(u);
    const int n = rowCount();
    sel_ = std::clamp(sel_, 0, n - 1);
    rows_.clear();
    char buf[96];

    if (page_ == kPause) {
        fill(r, 0, 0, float(w), float(h), SDL_Color{0, 0, 0, 110});
        int ids[10];
        const int pn = pauseRows(ids);
        const int wu = std::clamp(std::min(u, int((float(h) - 16.f) / (float(pn) * 18.f + 50.f))),
                                  1,
                                  std::min(6, std::max(1, int((w - 16) / 352))));
        const float V = float(wu), pad = 4 * V, ww = 250 * V, rowH2 = 18 * V;
        const float wellH = float(pn) * rowH2 + 4 * V,
                    wh = 20 * V + 14 * V + (netInfo_.empty() ? 0.f : 12 * V) + wellH + 12 * V;
        const float wx = std::floor((float(w) - ww) * .5f), wy = std::floor((float(h) - wh) * .5f);
        float cy = windowFrame(r, wx, wy, ww, wh, V, wu, "Game Paused");
        const std::string sub = std::string(gm::name(gm::modeFromIndex(s.mode))) + " - " +
                                (maps_.empty() ? "" : maps_[size_t(mapCur_)] + " - ") +
                                (s.ct ? "Counter-Terrorist" : "Terrorist");
        text(r, sub.c_str(), wx + pad + V, cy, std::max(1, wu - 1), kDim);
        cy += 14 * V;
        if (!netInfo_.empty()) {
            text(r, netInfo_.c_str(), wx + pad + V, cy, std::max(1, wu - 1), kBright);
            cy += 12 * V;
        }
        box(r, wx + pad, cy, ww - 2 * pad, wellH, std::max(1.f, V / 2), kWell, false);
        scanlines(r, wx + pad, cy, ww - 2 * pad, wellH, V);
        static const char *const names[10] = {"Resume Game",
                                              "Drop Weapon",
                                              "Restart Match",
                                              "Change Map",
                                              "Change Team",
                                              "Player Model",
                                              "Options",
                                              "Main Menu",
                                              "Quit"};
        for (int i = 0; i < pn; ++i) {
            const SDL_FRect rc{wx + pad + 2 * V,
                               cy + 2 * V + float(i) * rowH2,
                               ww - 2 * pad - 4 * V,
                               rowH2 - 2 * V};
            rows_.push_back(rc);
            const bool on = i == sel_;
            if (on) {
                box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, V / 2), kSel, true);
            }
            const float ty = rc.y + (rc.h - 8 * V) / 2;
            if (on && std::fmod(t_, 0.8f) < 0.5f) {
                text(r, ">", rc.x + 4 * V, ty, wu, kBright);
            }
            const bool off = ids[i] == pDrop && dropName_.empty();
            text(r, names[ids[i]], rc.x + 14 * V, ty, wu, off ? kDim : (on ? kBright : kOrange));
            std::string val;
            if (ids[i] == pDrop && !dropName_.empty()) {
                val = dropName_;
                for (char &c : val) {
                    c = char(std::toupper((unsigned char)c));
                }
            }
            if (ids[i] == pMap && !maps_.empty()) {
                val = maps_[size_t(mapCur_)];
            } else if (ids[i] == pTeam) {
                val = kTeamNames[pickCt_ ? 1 : 0];
            } else if (ids[i] == pModel) {
                val = kModelNames[pickCt_ ? 1 : 0][pickModel_];
            }
            if (!val.empty()) {
                text(r,
                     val.c_str(),
                     rc.x + rc.w - 4 * V,
                     ty,
                     std::max(1, wu - 1),
                     on ? kBright : kDim,
                     2);
            }
        }
        return;
    }

    if (!inGame_ && bg_) {
        const float k = std::max(float(w) / 1280.f, float(h) / 1024.f);
        const SDL_FRect d{
            (float(w) - 1280.f * k) * .5f, (float(h) - 1024.f * k) * .5f, 1280.f * k, 1024.f * k};
        SDL_RenderTexture(r, bg_, nullptr, &d);
    }
    if (page_ != kMain) {
        fill(r, 0, 0, float(w), float(h), SDL_Color{0, 0, 0, 120});
    }

    const SDL_Color white{255, 255, 255, 255}, soft{216, 216, 216, 255};

    if (page_ == kMain) {
        const float x0 = 14 * U;
        const float rowH =
            std::min(8.f * float(u) + 6 * U, float(h) * .72f / float(std::max(n, 1)));
        const int su = std::max(1, std::min(u, int(rowH / 11.f)));
        const float ly = float(h) - 10 * U - float(n) * rowH;
        if (inGame_) {
            fill(r, 0, 0, float(w), float(h), SDL_Color{0, 0, 0, 100});
        }
        text(r, "COUNTER-STRIKE", x0, ly - 8.f * float(su + 1) - 8 * U, su + 1, white);
        std::vector<std::string> names;
        for (int id : mainIds()) {
            std::string label = "?";
            for (const GameItem &m : menu_) {
                if (m.id == id) {
                    label = m.label;
                }
            }
            if (menu_.empty()) {
                label = id == idNew       ? "New Game"
                        : id == idMulti   ? "Find Servers"
                        : id == idOptions ? "Options"
                                          : "Quit";
            }
            names.push_back(label);
        }
        for (int i = 0; i < n; ++i) {
            const bool on = i == sel_;
            const SDL_FRect rc{x0 - 4 * U, ly + float(i) * rowH, 120 * U, rowH - 1};
            rows_.push_back(rc);
            if (on) {
                fill(r, rc.x, rc.y, rc.w, rc.h, SDL_Color{142, 137, 35, 150});
            }
            text(r,
                 names[size_t(i)],
                 x0,
                 rc.y + (rc.h - 8.f * float(su)) / 2,
                 su,
                 on ? white : soft);
        }
        return;
    }
    if (page_ == kOptions) {
        drawOptions(r, w, h, u, s);
        return;
    }

    float dx = 0, dy = 0, G = 1;
    int ts = 1;
    auto dialog = [&](const char *title, float cw, float ch) {
        G = std::min((float(w) - 16) / cw, (float(h) - 16) / ch);
        ts = std::max(1, int(G * 1.15f));
        dx = std::floor((float(w) - cw * G) * .5f);
        dy = std::floor((float(h) - ch * G) * .5f);
        box(r, dx, dy, cw * G, ch * G, std::max(1.f, G * .6f), kWin, true);
        text(r, title, dx + 10 * G, dy + 7 * G, ts, white);
    };
    auto rect = [&](float x, float y, float wd, float ht) {
        return SDL_FRect{dx + x * G, dy + y * G, wd * G, ht * G};
    };
    auto label = [&](const std::string &t, float x, float y, SDL_Color c, int align = 0) {
        text(r, t, dx + x * G, dy + y * G, ts, c, align);
    };
    auto panel = [&](float x, float y, float wd, float ht, SDL_Color c, bool raised) {
        const SDL_FRect q = rect(x, y, wd, ht);
        box(r, q.x, q.y, q.w, q.h, std::max(1.f, G * .5f), c, raised);
    };
    auto button = [&](size_t row, const std::string &t, float x, float y, float wd, float ht) {
        const SDL_FRect q = rect(x, y, wd, ht);
        if (rows_.size() <= row) {
            rows_.resize(row + 1, SDL_FRect{0, 0, 0, 0});
        }
        rows_[row] = q;
        box(r, q.x, q.y, q.w, q.h, std::max(1.f, G * .5f), sel_ == int(row) ? kSel : kBar, true);
        text(r,
             t,
             q.x + q.w * .5f,
             q.y + (q.h - 8.f * float(ts)) / 2,
             ts,
             sel_ == int(row) ? white : soft,
             1);
    };

    if (page_ == kMode) {
        mode_ = s.mode;
        int ids[gm::kNumOptions];
        const int no = modeOptions(ids);
        const int N = 4 + no;
        const float rowH = 19, ch = 68 + float(N) * rowH + 34;
        dialog("Create Server", 420, ch);
        panel(10, 34, 70, 18, kWin, true);
        label("Game", 45, 39, white, 1);
        panel(10, 51, 400, float(N) * rowH + 14, kWin, true);
        for (int i = 0; i < N; ++i) {
            std::string lab, val;
            if (i == 0) {
                lab = "Game mode";
                val = gm::name(gm::modeFromIndex(mode_));
            } else if (i == 1) {
                const bool ts = gm::teamSized(gm::modeFromIndex(mode_));
                lab = ts ? "Players per team" : "Max players";
                val = std::to_string(ts ? std::clamp(s.perTeam, 1, gm::kMaxPerTeam)
                                        : std::clamp(s.dmPlayers, 2, gm::kMaxDmPlayers));
            } else if (i == 2) {
                lab = "Bot difficulty";
                val = ui::kDifficultyNames[std::clamp(s.botSkill, 0, ui::kNumDifficulties - 1)];
            } else if (i == N - 1) {
                lab = "Server type";
                val = hostLan_ ? "LAN" : "Single player";
            } else {
                lab = gm::optionName(ids[i - 3]);
                val = gm::optionValue(ids[i - 3], s.opt[ids[i - 3]]);
            }
            const float y = 58 + float(i) * rowH;
            const SDL_FRect q = rect(18, y, 384, rowH - 2);
            rows_.push_back(q);
            label(lab, 22, y + 4, i == sel_ ? white : soft);
            panel(220, y, 180, rowH - 3, i == sel_ ? kSel : kWellDark, false);
            label(val, 310, y + 4, i == sel_ ? white : soft, 1);
        }
        button(size_t(N), "Cancel", 330, ch - 28, 80, 20);
        button(size_t(N + 1), "Start", 242, ch - 28, 80, 20);
    } else if (page_ == kHotspot || page_ == kRouter || page_ == kMulti) {
        const bool hot = page_ != kRouter;
        dialog("Servers", 480, 300);
        rows_.assign(6, SDL_FRect{0, 0, 0, 0});
        button(4, "LAN Hotspot", 10, 30, 100, 20);
        button(5, "LAN Router", 112, 30, 100, 20);
        panel(10, 50, 460, 200, kWellDark, false);
        panel(12, 52, 456, 16, kBar, true);
        label("Servers", 18, 56, soft);
        label("Map", 250, 56, soft);
        label("Players", 340, 56, soft);
        label("Latency", 420, 56, soft);
        const std::string ip = ipEditing_ ? ipEdit_ + ((int(t_ * 2.f) & 1) ? " " : "_") : ip_;
        if (!status_.empty()) {
            label(status_, 240, 140, kDim, 1);
        }
        if (hot) {
            button(1, "Address: " + ip, 10, 260, 220, 22);
        } else {
            button(1, "Refresh", 10, 260, 100, 22);
        }
        button(0, "Create server", 244, 260, 112, 22);
        button(2, "Connect", 360, 260, 110, 22);
        button(3, "Close", 390, 30, 80, 18);
    } else if (page_ == kTeam) {
        dialog("SELECT TEAM", 480, 300);
        rows_.assign(3, SDL_FRect{0, 0, 0, 0});
        button(0, "1  TERRORIST FORCES", 16, 48, 180, 24);
        button(1, "2  CT FORCES", 16, 78, 180, 24);
        button(2, "CANCEL", 16, 150, 180, 24);
        panel(210, 48, 254, 236, kWellDark, false);
        label("Map: " + (maps_.empty() ? std::string("de_dust2") : maps_[size_t(mapCur_)]),
              222,
              60,
              white);
        const bool ct = sel_ == 1;
        label(ct ? "Counter-Terrorists" : "Terrorists", 222, 86, kBright);
    } else if (page_ == kModel) {
        const int team = pickCt_ ? 1 : 0;
        dialog("CHOOSE A CLASS", 480, 300);
        rows_.assign(6, SDL_FRect{0, 0, 0, 0});
        for (int i = 0; i < 4; ++i) {
            button(size_t(i),
                   std::to_string(i + 1) + "  " + kModelNames[team][i],
                   16,
                   48 + float(i) * 30,
                   180,
                   24);
        }
        button(4, "Back", 16, 222, 86, 24);
        button(5, "OK", 110, 222, 86, 24);
        panel(210, 48, 254, 236, kWellDark, false);
        if (preview_) {
            const SDL_FRect d = rect(252, 52, 170, 227);
            SDL_RenderTexture(r, preview_, nullptr, &d);
        }
        label(kModelNames[team][pickModel_], 337, 268, kBright, 1);
    } else if (page_ == kMap) {
        const int total = int(maps_.size()), vis = std::min(total, 8);
        dialog("Change Map", 300, 80 + float(vis) * 22);
        rows_.assign(size_t(total) + 1, SDL_FRect{0, 0, 0, 0});
        const int first =
            std::clamp(std::min(sel_, total - 1) - vis / 2, 0, std::max(0, total - vis));
        for (int k = 0; k < vis; ++k) {
            button(size_t(first + k), maps_[size_t(first + k)], 12, 32 + float(k) * 22, 276, 20);
        }
        button(size_t(total), "Cancel", 208, 46 + float(vis) * 22, 80, 22);
    }
}

void MainMenu::drawOptions(SDL_Renderer *r, int w, int h, int u, const MenuSettings &s) {
    if (!haveSnap_) {
        snap_ = s;
        haveSnap_ = true;
    }
    fill(r, 0, 0, float(w), float(h), SDL_Color{0, 0, 0, 110});
    const int wu =
        std::clamp(std::min(u, std::min(int((w - 16) / 380), int((h - 16) / 184))), 1, 6);
    const float V = float(wu);
    const int fs = std::max(1, wu - (wu > 2 ? 0 : 0));
    const float ww = 380 * V, wh = 184 * V, pad = 4 * V;
    const float wx = std::floor((float(w) - ww) * .5f), wy = std::floor((float(h) - wh) * .5f);
    float cy = windowFrame(r, wx, wy, ww, wh, V, wu, "Options");

    const float tabH = 13 * V, bodyTop = cy + tabH, bodyH = 112 * V + 10 * V;
    float tx = wx + pad + 2 * V;
    float selX = 0, selW = 0;
    float tabPad = 5 * V;
    {
        float sum = 0;
        for (int t = 0; t < kOptTabs; ++t) {
            sum += textW(kOptTabNames[t], fs);
        }
        const float avail = ww - 2 * pad - 4 * V - float(kOptTabs - 1) * V * .5f;
        tabPad = std::clamp((avail - sum) / float(kOptTabs), 1.5f * V, 5 * V);
    }
    for (int t = 0; t < kOptTabs; ++t) {
        const float tw = textW(kOptTabNames[t], fs) + tabPad, on = t == optTab_;
        const SDL_FRect rc{tx, on ? cy - V : cy + V, tw, on ? tabH + V : tabH - V};
        rows_.push_back(rc);
        box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, V / 2), on ? kWin : kBar, true);
        text(r,
             kOptTabNames[t],
             rc.x + rc.w * .5f,
             rc.y + (rc.h - 8 * V) / 2 - (on ? 0 : 0),
             fs,
             sel_ == t ? kBright : (on ? kOrange : kDim),
             1);
        if (sel_ == t) {
            box(r,
                rc.x + 2 * V,
                rc.y + 2 * V,
                rc.w - 4 * V,
                rc.h - 3 * V,
                1,
                SDL_Color{0, 0, 0, 0},
                false);
        }
        if (on) {
            selX = rc.x;
            selW = rc.w;
        }
        tx += tw + V * .5f;
    }
    box(r, wx + pad, bodyTop, ww - 2 * pad, bodyH, std::max(1.f, V / 2), kWin, true);
    fill(r, selX + V / 2, bodyTop, selW - V, std::max(1.f, V / 2) + 1, kWin);

    int n;
    const OptItem *it = optItems(optTab_, n);
    const float gx = wx + pad + 4 * V, gw = ww - 2 * pad - 8 * V, rowH = 17 * V;
    float y = bodyTop + 8 * V;
    track_.assign(size_t(kOptTabs + n + 3), Track{});
    if (layoutOf(optTab_) >= 0) {
        rows_.resize(size_t(kOptTabs + n), SDL_FRect{0, 0, 0, 0});
        const float k = std::min((ww - 2 * pad - 2 * V) / 512.f, bodyH / 300.f);
        const float ox = wx + (ww - 512.f * k) * .5f, oy = bodyTop + 2 * V;
        const int ts = std::max(k >= 1.1f ? 2 : 1, int(k));
        for (const res::Node &c : layout_[layoutOf(optTab_)].kids) {
            const std::string type = c.str("ControlName"), name = c.str("fieldName");
            if (c.str("visible") == "0" || type == "BuildModeDialog") {
                continue;
            }
            const SDL_FRect rc{ox + float(c.num("xpos")) * k,
                               oy + float(c.num("ypos")) * k,
                               float(c.num("wide")) * k,
                               float(c.num("tall")) * k};
            const float ty = rc.y + (rc.h - 8.f * float(ts)) / 2;
            int idx = -1;
            for (int i = 0; i < n; ++i) {
                if (name == it[i].label) {
                    idx = i;
                }
            }
            const bool on = idx >= 0 && sel_ == kOptTabs + idx;
            if (type == "Label") {
                static const char *const shown[] = {"#GameUI_PlayerName",
                                                    "#GameUI_CrosshairDescription",
                                                    "#GameUI_MouseSensitivity",
                                                    "#GameUI_Resolution",
                                                    "#GameUI_DisplayMode",
                                                    "#GameUI_VoiceTransmitVolume",
                                                    "#GameUI_VoiceReceiveVolume",
                                                    "#GameUI_VoiceOverdrive",
                                                    "#GameUI_MicSensitivity"};
                for (const char *t : shown) {
                    if (c.str("labelText") == t) {
                        text(r, tr(t), rc.x, ty, ts, kOrange);
                    }
                }
                continue;
            }
            if (type == "ImagePanel" && name == "MicMeter" && c.key == "MicMeter") {
                // The original draws mic_meter_dead/live images; draw the same bars.
                const int bars = std::max(1, c.num("barCount")),
                          lit = int(s.micLevel * float(bars) + .5f);
                const float pitch = rc.w / float(bars);
                for (int b = 0; b < bars; ++b) {
                    fill(r,
                         rc.x + float(b) * pitch,
                         rc.y,
                         std::max(1.f, pitch - std::max(1.f, k)),
                         rc.h,
                         s.micTest && b < lit ? kOrange : SDL_Color{60, 64, 52, 255});
                }
                continue;
            }
            if (idx < 0) {
                continue;
            }
            rows_[size_t(kOptTabs + idx)] = rc;
            const int id = it[idx].id;
            std::string val;
            if (it[idx].kind == okName) {
                val = editing_ ? edit_ + ((int(t_ * 2.f) & 1) ? " " : "_") : s.name;
            } else if (it[idx].kind == okAction) {
                val = id == int(Action::TestMic) ? "" : s.fullscreen ? "" : "X";
            } else {
                switch (Setting(id)) {
                case Setting::CrossColor:
                    val =
                        ui::kCrossColors[std::clamp(s.crossColor, 0, ui::kNumCrossColors - 1)].name;
                    break;
                case Setting::Fov:
                    val = std::to_string(ui::kFovs[std::clamp(s.fov, 0, ui::kNumFovs - 1)]);
                    break;
                case Setting::CrossSize:
                    val = ui::kCrossSizes[std::clamp(s.crossSize, 0, ui::kNumCrossSizes - 1)];
                    break;
                case Setting::Resolution: {
                    const int ri = std::clamp(s.res, 0, ui::kNumRes - 1);
                    val = ri == 0 ? "Native" : std::string(ui::kRes[ri].label);
                    break;
                }
                case Setting::Aspect:
                    val = s.aspect ? "Widescreen" : "Normal (4:3)";
                    break;
                case Setting::Stretch:
                    val = s.stretch ? "X" : "";
                    break;
                case Setting::InvertY:
                    val = s.invertY ? "X" : "";
                    break;
                case Setting::RawInput:
                    val = s.rawInput ? "X" : "";
                    break;
                case Setting::VoiceEnable:
                    val = s.voiceEnable ? "X" : "";
                    break;
                case Setting::MicBoost:
                    val = s.micBoost ? "X" : "";
                    break;
                case Setting::VoicePtt:
                    val = s.voicePtt ? "X" : "";
                    break;
                case Setting::MouseSens: {
                    char sb[16];
                    std::snprintf(sb, sizeof sb, "< %.2fx >", double(ui::sensScale(s.mouseSens)));
                    val = sb;
                    break;
                }
                default:
                    break;
                }
            }
            if (type == "CCvarSlider" || it[idx].kind == okSlider) {
                const bool lvl = id == int(Setting::Gamma) || id == int(Setting::Brightness);
                const int maxv = lvl ? ui::kLevels - 1 : ui::kMaxVolume;
                const int lv = lvl ? std::clamp(id == int(Setting::Gamma) ? s.gamma : s.bright,
                                                0,
                                                ui::kLevels - 1)
                                   : std::clamp(sliderValue(s, id), 0, ui::kMaxVolume);
                auto cap = [](std::string t) {
                    for (size_t q = 1; q < t.size(); ++q) {
                        t[q] = char(std::tolower((unsigned char)t[q]));
                    }
                    return t;
                };
                if (on) {
                    box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, V / 2), kSel, true);
                }
                if (lvl) {
                    text(r,
                         tr("#GameUI_" + name),
                         rc.x + 4 * k,
                         rc.y + 3 * k,
                         ts,
                         on ? kBright : kOrange);
                }
                const float tkx = rc.x + 6 * k, tkw = rc.w - 12 * k, th = std::max(2.f, 3 * k),
                            tky = rc.y + rc.h * (lvl ? .48f : .66f);
                box(r, tkx, tky, tkw, th, 1, kInset, false);
                const float kw = std::max(3.f, 5 * k),
                            kx = tkx + (tkw - kw) * float(lv) / float(maxv);
                box(r, kx, tky - 4 * k, kw, th + 8 * k, 1, on ? kBright : kBar, true);
                if (lvl) {
                    text(r,
                         cap(tr(c.str("leftText"))),
                         tkx,
                         rc.y + rc.h - 9.f * float(ts),
                         ts,
                         kDim);
                    text(r,
                         cap(tr(c.str("rightText"))),
                         tkx + tkw,
                         rc.y + rc.h - 9.f * float(ts),
                         ts,
                         kDim,
                         2);
                } else {
                    text(r,
                         std::to_string(lv * 10) + "%",
                         tkx + tkw,
                         rc.y + k,
                         ts,
                         on ? kBright : kDim,
                         2);
                }
                track_[size_t(kOptTabs + idx)] = {tkx, tkw - kw, rc.x, rc.x + rc.w};
                continue;
            }
            if (type.find("CheckButton") != std::string::npos) {
                const float b = 12 * k, by = rc.y + (rc.h - b) / 2;
                if (on) {
                    box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, V / 2), kSel, true);
                }
                box(r, rc.x + 2 * k, by, b, b, std::max(1.f, k), kWellDark, false);
                text(r, val, rc.x + 2 * k + b * .5f, ty, ts, kBright, 1);
                text(r, tr(c.str("labelText")), rc.x + b + 8 * k, ty, ts, on ? kBright : kOrange);
            } else if (type == "Button") {
                box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, V / 2), on ? kSel : kBar, true);
                text(r,
                     s.micTest ? "Stop test" : tr(c.str("labelText")),
                     rc.x + rc.w * .5f,
                     ty,
                     ts,
                     on ? kBright : kOrange,
                     1);
            } else {
                box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, V / 2), on ? kSel : kWellDark, false);
                text(r, val, rc.x + rc.w * .5f, ty, ts, on ? kBright : kDim, 1);
            }
        }
        if (optTab_ == 0) {
            for (const res::Node &c : layout_[0].kids) {
                if (c.str("fieldName") == "CrosshairImage") {
                    const float px = ox + float(c.num("xpos")) * k,
                                py = oy + float(c.num("ypos")) * k, sz = float(c.num("wide")) * k;
                    box(r, px, py, sz, sz, std::max(1.f, V / 2), kInset, false);
                    ui::drawCrosshair(
                        r, px + sz * .5f, py + sz * .5f, V, s.crossColor, s.crossSize);
                }
            }
        }
    } else if (optTab_ == kTabKeys) {
        const int nb = ui::kNumBinds, vis = 7;
        const float hdrH = 11 * V, lrow = 11 * V, lw = std::max(1.f, V / 2);
        rows_.resize(size_t(kOptTabs + n), SDL_FRect{0, 0, 0, 0});
        const int cur = sel_ - kOptTabs;
        if (cur >= 0 && cur < nb) {
            if (cur < keyScroll_) {
                keyScroll_ = cur;
            }
            if (cur >= keyScroll_ + vis) {
                keyScroll_ = cur - vis + 1;
            }
        }
        keyScroll_ = std::clamp(keyScroll_, 0, std::max(0, nb - vis));
        const float lx = gx, ly = bodyTop + 6 * V, sbw = 5 * V;
        box(r, lx, ly, gw, hdrH + float(vis) * lrow + 2 * V, lw, kWellDark, false);
        fill(r, lx + V, ly + V, gw - 2 * V, hdrH - V, kBar);
        text(r, "Action", lx + 5 * V, ly + V + (hdrH - V - 8 * V) / 2, fs, kBright);
        text(r, "Key", lx + gw * .55f, ly + V + (hdrH - V - 8 * V) / 2, fs, kBright);
        for (int q = 0; q < vis && keyScroll_ + q < nb; ++q) {
            const int idx = keyScroll_ + q;
            const SDL_FRect rc{lx + V, ly + hdrH + float(q) * lrow + V, gw - 2 * V - sbw, lrow};
            rows_[size_t(kOptTabs + idx)] = rc;
            const bool on = sel_ == kOptTabs + idx, wait = capturing_ && capIdx_ == idx;
            if (on) {
                fill(r, rc.x, rc.y, rc.w, rc.h, kSel);
            }
            const float ty = rc.y + (rc.h - 8 * V) / 2;
            text(r, ui::kBindNames[idx], rc.x + 4 * V, ty, fs, on ? kBright : kOrange);
            std::string kn = s.keys[idx] > 0 ? bind::name(s.keys[idx]) : "";
            for (char &ch : kn) {
                ch = char(std::toupper((unsigned char)ch));
            }
            if (wait) {
                kn = (int(t_ * 2.f) & 1) ? "PRESS A KEY" : "";
            }
            text(r,
                 kn.empty() && !wait ? "-" : kn,
                 lx + gw * .55f,
                 ty,
                 fs,
                 wait ? kBright : (on ? kBright : kDim));
        }
        if (nb > vis) {
            const float bx = lx + gw - sbw - V, bh = float(vis) * lrow,
                        th = bh * float(vis) / float(nb),
                        tp = (bh - th) * float(keyScroll_) / float(nb - vis);
            fill(r, bx, ly + hdrH + V, sbw, bh, kInset);
            fill(r, bx, ly + hdrH + V + tp, sbw, th, kBar);
        }
        const SDL_FRect db{lx + gw - 70 * V, ly + hdrH + float(vis) * lrow + 6 * V, 70 * V, 13 * V};
        rows_[size_t(kOptTabs + nb)] = db;
        const bool don = sel_ == kOptTabs + nb;
        box(r, db.x, db.y, db.w, db.h, lw, don ? kSel : kBar, true);
        text(r,
             "Use Defaults",
             db.x + db.w * .5f,
             db.y + (db.h - 8 * V) / 2,
             fs,
             don ? kBright : kOrange,
             1);
    } else {
        for (int i = 0; i < n;) {
            int j = i;
            while (j < n && std::string(it[j].group) == it[i].group) {
                ++j;
            }
            const float gh = 10 * V + float(j - i) * rowH + 4 * V;
            const float bx = gx, by = y + 4 * V;
            const SDL_Color edge = kWinDark, hi = kWinLite;
            const float lw = std::max(1.f, V / 2);
            const float tw = textW(it[i].group, fs) + 6 * V;
            for (int k = 0; k < 2; ++k) {
                const float o = k ? lw : 0.f;
                const SDL_Color c = k ? hi : edge;
                fill(r, bx + o, by + o, 5 * V, lw, c);
                fill(r, bx + 5 * V + tw + o, by + o, gw - 5 * V - tw, lw, c);
                fill(r, bx + o, by + o, lw, gh, c);
                fill(r, bx + gw + o - lw, by + o, lw, gh, c);
                fill(r, bx + o, by + gh + o, gw, lw, c);
            }
            text(r, it[i].group, bx + 8 * V, by - 4 * V + V, fs, kBright);
            for (int k = i; k < j; ++k) {
                const int row = kOptTabs + k;
                const SDL_FRect rc{
                    bx + 3 * V, by + 8 * V + float(k - i) * rowH, gw - 6 * V, rowH - V};
                rows_.push_back(rc);
                const bool on = sel_ == row;
                if (on) {
                    box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, V / 2), kSel, true);
                }
                const float ty = rc.y + (rc.h - 8 * V) / 2;
                text(r, it[k].label, rc.x + 4 * V, ty, fs, on ? kBright : kOrange);

                const float fw = std::min(150 * V, rc.w * .55f), fx = rc.x + rc.w - fw - 3 * V,
                            fy = rc.y + 2 * V, fh = rc.h - 4 * V;
                box(r, fx, fy, fw, fh, std::max(1.f, V / 2), kWellDark, false);
                std::string val;
                bool arrows = false;
                const int id = it[k].id;
                if (it[k].kind == okName) {
                    val = editing_ ? edit_ + ((int(t_ * 2.f) & 1) ? " " : "_") : s.name;
                } else if (it[k].kind == okSlider) {
                    const int v = std::clamp(sliderValue(s, id), 0, ui::kMaxVolume);
                    const float tkx = fx + 3 * V, tkw = fw - 30 * V, tky = fy + fh * .5f - V;
                    box(r, tkx, tky, tkw, 2 * V, 1, kInset, false);
                    fill(r,
                         tkx + 1,
                         tky + 1,
                         std::max(0.f, (tkw - 2) * float(v) / float(ui::kMaxVolume)),
                         2 * V - 2,
                         kOrange);
                    box(r,
                        tkx + (tkw - 3 * V) * float(v) / float(ui::kMaxVolume),
                        fy + 2 * V,
                        3 * V,
                        fh - 4 * V,
                        1,
                        on ? kBright : kBar,
                        true);
                    text(r,
                         std::to_string(v * 10) + "%",
                         fx + fw - 3 * V,
                         fy + (fh - 8 * V) / 2,
                         fs,
                         on ? kBright : kDim,
                         2);
                    track_[size_t(row)] = {tkx, tkw - 3 * V, fx, fx + fw};
                    continue;
                } else if (it[k].kind == okValue) {
                    arrows = true;
                    switch (Setting(id)) {
                    case Setting::CrossColor:
                        val = ui::kCrossColors[std::clamp(s.crossColor, 0, ui::kNumCrossColors - 1)]
                                  .name;
                        break;
                    case Setting::Fov:
                        val = std::to_string(ui::kFovs[std::clamp(s.fov, 0, ui::kNumFovs - 1)]);
                        break;
                    case Setting::CrossSize:
                        val = ui::kCrossSizes[std::clamp(s.crossSize, 0, ui::kNumCrossSizes - 1)];
                        break;
                    case Setting::Resolution: {
                        const int ri = std::clamp(s.res, 0, ui::kNumRes - 1);
                        val = ri == 0 ? "Native" : std::string(ui::kRes[ri].label);
                        break;
                    }
                    case Setting::Aspect:
                        val = s.aspect ? "Widescreen" : "Normal (4:3)";
                        break;
                    case Setting::Stretch:
                        val = s.stretch ? "On" : "Off";
                        break;
                    case Setting::TouchSens:
                    case Setting::MouseSens: {
                        char sb[16];
                        std::snprintf(
                            sb,
                            sizeof sb,
                            "%.2fx",
                            double(ui::sensScale(id == int(Setting::TouchSens) ? s.touchSens
                                                                               : s.mouseSens)));
                        val = sb;
                        break;
                    }
                    case Setting::InvertY:
                        val = s.invertY ? "On" : "Off";
                        break;
                    case Setting::RawInput:
                        val = s.rawInput ? "On" : "Off";
                        break;
                    case Setting::BotSkill:
                        val = ui::kDifficultyNames[std::clamp(
                            s.botSkill, 0, ui::kNumDifficulties - 1)];
                        break;
                    case Setting::VoiceEnable:
                        val = s.voiceEnable ? "On" : "Off";
                        break;
                    case Setting::MicBoost:
                        val = s.micBoost ? "On (x3)" : "Off";
                        break;
                    case Setting::VoicePtt:
                        val = s.voicePtt ? "Push to talk" : "Open mic";
                        break;
                    default:
                        break;
                    }
                } else if (id == int(Action::TestMic)) {
                    const int bars = 19, lit = int(s.micLevel * float(bars) + .5f);
                    const float bw = (fw - 6 * V) / float(bars);
                    for (int b = 0; b < bars; ++b) {
                        fill(r,
                             fx + 3 * V + float(b) * bw,
                             fy + 2 * V,
                             std::max(1.f, bw - V),
                             fh - 4 * V,
                             s.micTest && b < lit ? kOrange : SDL_Color{60, 64, 52, 255});
                    }
                    if (!s.micTest) {
                        text(r, "Click to test", fx + fw * .5f, fy + (fh - 8 * V) / 2, fs, kDim, 1);
                    }
                    continue;
                } else {
                    arrows = true;
                    switch (Action(id)) {
                    case Action::ToggleTeam:
                        val = s.ct ? "Counter-Terrorist" : "Terrorist";
                        break;
                    case Action::ToggleDebug:
                        val = s.killScope ? "My team" : "Everyone";
                        break;
                    case Action::ToggleKillFlash:
                        val = s.killFlash ? "On" : "Off";
                        break;
                    case Action::ToggleFps:
                        val = s.showFps ? "On" : "Off";
                        break;
                    case Action::ToggleLeftHand:
                        val = s.leftHand ? "On" : "Off";
                        break;
                    case Action::ToggleFullscreen:
                        val = s.fullscreen ? "On" : "Off";
                        break;
                    default:
                        break;
                    }
                }
                const SDL_Color vc = on ? kBright : kDim;
                if (arrows && on) {
                    text(r, "<", fx + 3 * V, fy + (fh - 8 * V) / 2, fs, kOrange);
                    text(r, ">", fx + fw - 3 * V, fy + (fh - 8 * V) / 2, fs, kOrange, 2);
                }
                text(r, val, fx + fw * .5f, fy + (fh - 8 * V) / 2, fs, vc, 1);
            }
            if (optTab_ == 0 && std::string(it[i].group) == "Crosshair") {
                const float pw = 44 * V, ph = 30 * V,
                            px = bx + gw - pw - 3 * V - std::min(150 * V, (gw - 6 * V) * .55f) -
                                 6 * V,
                            py = by + 10 * V + (float(j - i) * rowH - ph) * .5f;
                if (px > bx + 70 * V) {
                    box(r, px, py, pw, ph, std::max(1.f, V / 2), kWellDark, false);
                    fill(r, px + V, py + V, pw - 2 * V, ph - 2 * V, kInset);
                    ui::drawCrosshair(
                        r, px + pw * .5f, py + ph * .5f, V, s.crossColor, s.crossSize);
                }
            }
            y += gh + 8 * V;
            i = j;
        }
    }

    static const char *const bn[3] = {"OK", "Cancel", "Apply"};
    const float bw = 54 * V, bh = 15 * V, by = wy + wh - pad - bh - 2 * V;
    float bx = wx + ww - pad - 3 * bw - 2 * 3 * V - 2 * V;
    for (int b = 0; b < 3; ++b) {
        const SDL_FRect rc{bx, by, bw, bh};
        rows_.push_back(rc);
        const bool on = sel_ == kOptTabs + n + b;
        box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, V / 2), on ? kSel : kBar, true);
        text(r, bn[b], rc.x + rc.w * .5f, rc.y + (rc.h - 8 * V) / 2, fs, on ? kBright : kOrange, 1);
        bx += bw + 3 * V;
    }
}
