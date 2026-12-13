#include "render/main_menu.h"
#include "render/retro_ui.h"
#include "render/crosshair.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

using namespace retro;

namespace {
enum PauseId { pResume = 0, pDrop, pRestart, pMap, pTeam, pModel, pOptions, pMain, pQuit };
enum MainId { idResume = 0, idMulti = 1, idNew = 2, idOptions = 3, idQuit = 4 };
int mainId(int row, bool inGame) { return inGame ? row : row + 1; }
int mainRow(int id, bool inGame) { return inGame ? id : id - 1; }
const char* kMainNames[] = {"Resume Game", "Multiplayer", "New Game", "Options", "Quit"};
bool hit(const SDL_FRect& c, float px, float py) { return px >= c.x && px <= c.x + c.w && py >= c.y && py <= c.y + c.h; }

// Olive window with a title bar (same look as the buy menu). Returns the content top y.
float windowFrame(SDL_Renderer* r, float x, float y, float w, float h, float U, int u, const char* title) {
    box(r, x, y, w, h, U + 1, kWin, true);
    const float pad = 4 * U, tbH = 12 * U;
    box(r, x + pad / 2, y + pad / 2, w - pad, tbH, 1, kBar, true);
    for (int i = 0; i < 6; ++i) fill(r, x + pad / 2 + 1, y + pad / 2 + 1 + float(i) * (tbH - 2) / 12.f, w - pad - 2, (tbH - 2) / 12.f,
                                     SDL_Color{255, 255, 255, (unsigned char)(26 - i * 4)});
    for (float sx : {x + 1.5f * U, x + w - 2.5f * U}) for (float sy : {y + 1.5f * U, y + h - 2.5f * U}) {
        fill(r, sx, sy, U, U, kWinLite); fill(r, sx + U, sy + U, U, U, kWinDark); }
    text(r, title, x + pad + 2 * U, y + pad / 2 + (tbH - 8 * U) / 2, u, kBright);
    return y + pad / 2 + tbH + pad;
}
void scanlines(SDL_Renderer* r, float x, float y, float w, float h, float U) {
    for (float sy = y + 2; sy < y + h - 2; sy += 2 * U) fill(r, x + 1, sy, w - 2, std::max(1.f, U / 2), SDL_Color{0, 0, 0, 38});
}

// Options window contents (CS 1.6 layout: tabs, group boxes, label + field rows). Consecutive items with the same group name share one box.
enum OptKind { okValue, okName, okSlider, okAction };
struct OptItem { const char* group; const char* label; int kind; int id; };   // id: a MainMenu::Setting (okValue / okSlider) or a MainMenu::Action (okAction)
using S_ = MainMenu::Setting; using A_ = MainMenu::Action;
const OptItem kOptMulti[] = {{"Player", "Name", okName, 0}, {"Crosshair", "Color", okValue, int(S_::CrossColor)}, {"Crosshair", "Size", okValue, int(S_::CrossSize)}};
const OptItem kOptGame[] = {{"Game", "Team", okAction, int(A_::ToggleTeam)}, {"Game", "Kill messages", okAction, int(A_::ToggleDebug)}, {"Game", "Bot difficulty", okValue, int(S_::BotSkill)},
                            {"Game", "Flash on kill", okAction, int(A_::ToggleKillFlash)}, {"Game", "FPS counter", okAction, int(A_::ToggleFps)}};
const OptItem kOptTouch[] = {{"Look", "Touch sensitivity", okValue, int(S_::TouchSens)}, {"Look", "Invert Y axis", okValue, int(S_::InvertY)},
                             {"Mouse", "Mouse sensitivity", okValue, int(S_::MouseSens)}, {"Mouse", "Raw input", okValue, int(S_::RawInput)}};
const OptItem kOptAudio[] = {{"Volume", "Master volume", okSlider, int(S_::VolMaster)}, {"Volume", "Sound effects", okSlider, int(S_::VolFx)}, {"Volume", "Music", okSlider, int(S_::VolMusic)}};
const OptItem kOptVideo[] = {{"Display", "Resolution", okValue, int(S_::Resolution)}, {"Display", "Aspect ratio", okValue, int(S_::Aspect)}, {"Display", "Stretch to fill", okValue, int(S_::Stretch)},
                             {"Display", "Fullscreen", okAction, int(A_::ToggleFullscreen)}};
const OptItem* optItems(int tab, int& n) {
    switch (tab) {
        case 0: n = int(sizeof kOptMulti / sizeof kOptMulti[0]); return kOptMulti;
        case 1: n = int(sizeof kOptGame / sizeof kOptGame[0]); return kOptGame;
        case 2: n = int(sizeof kOptTouch / sizeof kOptTouch[0]); return kOptTouch;
        case 3: n = int(sizeof kOptAudio / sizeof kOptAudio[0]); return kOptAudio;
        default: n = int(sizeof kOptVideo / sizeof kOptVideo[0]); return kOptVideo;
    }
}
}  // namespace

const char* const kOptTabNames[5] = {"Multiplayer", "Game", "Touch", "Audio", "Video"};
const char* const kTeamNames[2] = {"Terrorists", "Counter-Terrorists"};          // indexed by team: 0 = T, 1 = CT
const char* const kModelNames[2][4] = {{"Phoenix Connexion", "Elite Crew", "Arctic Avengers", "Guerilla Warfare"},   // T: terror leet arctic guerilla
                                       {"Seal Team 6", "GSG-9", "SAS", "GIGN"}};                                     // CT: urban gsg9 sas gign

int MainMenu::pauseRows(int* out) const {
    int n = 0;
    out[n++] = pResume; out[n++] = pDrop; out[n++] = pRestart;
    if (maps_.size() > 1) out[n++] = pMap;                       // only when maps were added
    out[n++] = pTeam; out[n++] = pModel; out[n++] = pOptions; out[n++] = pMain; out[n++] = pQuit;
    return n;
}
int MainMenu::pauseRowOf(int id) const { int r[10]; const int n = pauseRows(r); for (int i = 0; i < n; ++i) if (r[i] == id) return i; return 0; }

int MainMenu::optItemCount() const { int n; optItems(optTab_, n); return n; }

int MainMenu::rowCount() const {
    switch (page_) { case kPause: { int r[10]; return pauseRows(r); } case kMap: return int(maps_.size()) + 1; case kMulti: return 3; case kHotspot: case kRouter: return 4; case kMain: return inGame_ ? 5 : 4; case kOptions: return kOptTabs + optItemCount() + 3; case kMode: return 6 + modeOptCount(); case kTeam: return 3; case kModel: return 6; default: return 3; }
}

int MainMenu::modeOptions(int* out) const {
    static const int classic[] = {gm::OptRoundTime, gm::OptFreezeTime, gm::OptWinRounds, gm::OptStartMoney, gm::OptFriendlyFire, gm::OptBotKnives};
    static const int dmatch[]  = {gm::OptFragLimit, gm::OptTimeLimit, gm::OptStartMoney, gm::OptBotKnives};
    const int* src = dm_ ? dmatch : classic; const int n = dm_ ? int(sizeof dmatch / sizeof dmatch[0]) : int(sizeof classic / sizeof classic[0]);
    for (int i = 0; i < n; ++i) out[i] = src[i];
    return n;
}

void MainMenu::back() {
    const int from = page_;
    auto toPause = [&](int id) { page_ = kPause; sel_ = pauseRowOf(id); pickCt_ = appliedCt_; pickModel_ = appliedModel_; fromPause_ = modelDirect_ = false; };
    if (from == kHotspot || from == kRouter) { page_ = kMulti; sel_ = from == kHotspot ? 0 : 1; status_.clear(); return; }
    if (from == kMap) { toPause(pMap); return; }
    if (from == kModel && fromPause_ && modelDirect_) { toPause(pModel); return; }
    if (from == kTeam && fromPause_) { toPause(pTeam); return; }
    if (from == kModel) { page_ = kTeam; sel_ = pickCt_ ? 0 : 1; return; }
    if (from == kTeam) { page_ = kMode; sel_ = modeNextRow(); return; }
    if (from == kOptions) haveSnap_ = false;
    if (inGame_ && from == kOptions) { toPause(pOptions); return; }                      // Options opened from the pause window
    page_ = kMain;
    sel_ = mainRow(from == kOptions ? int(idOptions) : from == kMode ? int(idNew) : int(idMulti), inGame_);
}

// OK keeps the changes, Cancel asks the engine to restore the snapshot taken when the window opened (or was last applied).
MainMenu::Action MainMenu::closeOptions(bool cancel) {
    const bool had = haveSnap_;
    back();                                                                                // clears haveSnap_ and leaves the page
    return cancel && had ? Action::OptionsCancel : Action::OptionsApply;
}

MainMenu::Action MainMenu::activate(int row, bool tap) {
    if (page_ == kPause) {                                                                  // the pause window
        int ids[10]; pauseRows(ids);
        switch (ids[std::clamp(row, 0, rowCount() - 1)]) {
            case pResume: return Action::Resume;
            case pDrop: return dropName_.empty() ? Action::None : Action::Drop;           // throws the weapon in your hands (never the knife)
            case pRestart: return Action::NewGame;                                          // same map, team, model and settings
            case pMap: page_ = kMap; sel_ = mapCur_; return Action::None;
            case pTeam: fromPause_ = true; modelDirect_ = false; page_ = kTeam; sel_ = pickCt_ ? 0 : 1; return Action::None;
            case pModel: fromPause_ = modelDirect_ = true; page_ = kModel; sel_ = pickModel_; return Action::None;
            case pOptions: page_ = kOptions; optTab_ = 0; sel_ = 0; haveSnap_ = false; return Action::None;
            case pMain: return Action::MainMenu;
            default: return Action::Quit;
        }
    }
    if (page_ == kMap) {                                                                    // Change Map: a map = start it, last row = Back
        if (row >= int(maps_.size())) { back(); return Action::None; }
        mapPick_ = row; return Action::ChangeMap;
    }
    if (page_ == kMode) {                                                                   // New Game, step 1: Classic / Deathmatch + how many players
        if (row == 0) { dm_ = !dm_; return Action::CycleMode; }
        if (row == 1) return Action::CycleSize;
        const int n = modeOptCount();
        if (row == 2) { setting_ = Setting::BotSkill; settingDirOut_ = optDir_; return Action::CycleSetting; }                 // Difficulty
        if (row < 3 + n) { int ids[gm::kNumOptions]; modeOptions(ids); optIdx_ = ids[row - 3]; optDirOut_ = optDir_; return Action::CycleOption; }
        if (row == 3 + n) { hostLan_ = !hostLan_; return Action::None; }                  // Server: single player <-> host a LAN server
        if (row == 4 + n) { back(); return Action::None; }
        page_ = kTeam; sel_ = pickCt_ ? 0 : 1; return Action::None;                         // Next
    }
    if (page_ == kTeam) {
        if (row == 2) { back(); return Action::None; }
        pickCt_ = row == 0; page_ = kModel; modelDirect_ = false; sel_ = pickModel_; return Action::None;       // pick a team -> next menu: Player Models
    }
    if (page_ == kModel) {
        if (row < 4) { setSel(row); return tap ? Action::None : Action::NewGame; }
        if (row == 4) { back(); return Action::None; }
        return Action::NewGame;                                                             // Play
    }
    if (page_ == kMain) {
        switch (mainId(row, inGame_)) {
            case idResume: return Action::Resume;
            case idMulti: page_ = kMulti; sel_ = 0; status_.clear(); return Action::None;
            case idNew: page_ = kMode; sel_ = modeNextRow(); return Action::None;
            case idOptions: page_ = kOptions; optTab_ = 0; sel_ = 0; haveSnap_ = false; return Action::None;
            case idQuit: return Action::Quit;
        }
    } else if (page_ == kOptions) {
        const int n = optItemCount();
        if (row < kOptTabs) { optTab_ = row; return Action::None; }                       // a tab
        if (row >= kOptTabs + n) {                                                         // OK / Cancel / Apply
            const int b = row - kOptTabs - n;
            if (b == 0) return closeOptions(false);
            if (b == 1) return closeOptions(true);
            haveSnap_ = false; return Action::OptionsApply;                                // Apply: what is set now becomes the new "before"
        }
        int cnt; const OptItem& it = optItems(optTab_, cnt)[row - kOptTabs];
        if (it.kind == okName) return Action::EditName;
        if (it.kind == okAction) return Action(it.id);
        setting_ = Setting(it.id); settingDirOut_ = setDir_;
        return Action::CycleSetting;
    } else if (page_ == kMulti) {                       // Multiplayer: LAN Hotspot / LAN Router / Back
        if (row == 0) { page_ = kHotspot; sel_ = 0; status_.clear(); } else if (row == 1) { page_ = kRouter; sel_ = 0; status_.clear(); } else back();
    } else if (page_ == kHotspot) {                     // Create Server / Router IP / Connect to Server / Back
        lanRouter_ = false;
        if (row == 0) return Action::MultiCreate;
        if (row == 1) { ipEditing_ = true; ipEdit_ = ip_; return Action::EditIp; }
        if (row == 2) return Action::MultiConnect;
        back();
    } else if (page_ == kRouter) {                      // Create Server / Find Server / Connect to Server / Back
        lanRouter_ = true;
        if (row == 0) return Action::MultiCreate;
        if (row == 1) return Action::MultiFind;
        if (row == 2) return Action::MultiConnect;
        back();
    }
    return Action::None;
}

void MainMenu::onText(const char* t) {
    if (ipEditing_ && t) {                                                                 // Router IP / server: an IPv4 address or a host name, optionally :port (at most 40 characters)
        for (; *t; ++t) {
            const char c = *t;
            if (((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-' || c == ':') && ipEdit_.size() < 40) ipEdit_ += c;
        }
        return;
    }
    if (!editing_ || !t) return;
    for (; *t; ++t) {
        const unsigned char c = static_cast<unsigned char>(*t);
        if (c >= 32 && c < 127 && c != '=' && c != ';' && int(edit_.size()) < ui::kMaxNameLen) edit_ += char(c);
    }
}

MainMenu::Action MainMenu::onKey(SDL_Scancode sc) {
    if (ipEditing_) {                                                                       // typing the router IP
        if (sc == SDL_SCANCODE_ESCAPE) { ipEditing_ = false; return Action::IpCancel; }
        if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) { ipEditing_ = false; if (!ipEdit_.empty()) ip_ = ipEdit_; return Action::IpDone; }
        if (sc == SDL_SCANCODE_BACKSPACE && !ipEdit_.empty()) ipEdit_.pop_back();
        return Action::None;
    }
    if (editing_) {                                                                         // typing a name
        if (sc == SDL_SCANCODE_ESCAPE) { editing_ = false; return Action::NameCancel; }
        if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) { editing_ = false; return Action::NameDone; }
        if (sc == SDL_SCANCODE_BACKSPACE && !edit_.empty()) edit_.pop_back();
        return Action::None;
    }
    const int n = rowCount();
    if (sc == SDL_SCANCODE_ESCAPE && page_ == kOptions) return closeOptions(true);          // Esc = Cancel, like the window's close box
    if (sc == SDL_SCANCODE_ESCAPE) { if (page_ == kPause) return Action::Resume; if (page_ != kMain) back(); else if (inGame_) return Action::Resume; return Action::None; }
    if (page_ == kModel && (sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_RIGHT)) {         // models cycle, Back / Play swap
        const int d = sc == SDL_SCANCODE_RIGHT ? 1 : -1;
        setSel(sel_ < 4 ? (sel_ + 4 + d) % 4 : (sel_ == 4 ? 5 : 4)); return Action::None; }
    if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_W) { setSel((sel_ + n - 1) % n); return Action::None; }
    if (sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_S) { setSel((sel_ + 1) % n); return Action::None; }
    if (page_ == kOptions && (sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_RIGHT)) {
        const int d = sc == SDL_SCANCODE_RIGHT ? 1 : -1, items = optItemCount();
        if (sel_ < kOptTabs) { optTab_ = (optTab_ + d + kOptTabs) % kOptTabs; sel_ = optTab_; return Action::None; }   // on the tabs: switch tab
        if (sel_ < kOptTabs + items) { setDir_ = d; const Action act = activate(sel_); setDir_ = 1; return act; }     // on a control: change the value
        const int b = sel_ - kOptTabs - items; setSel(kOptTabs + items + (b + d + 3) % 3); return Action::None;       // on the buttons: move between them
    }
    if (page_ == kMode && (sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_RIGHT)) {            // values change (Left = previous), Back / Next swap
        const int n = modeOptCount();
        if (sel_ < 4 + n) { optDir_ = sc == SDL_SCANCODE_RIGHT ? 1 : -1; const Action act = activate(sel_); optDir_ = 1; return act; }
        setSel(sel_ == 4 + n ? 5 + n : 4 + n); return Action::None;
    }
    if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER || sc == SDL_SCANCODE_SPACE) return activate(sel_);
    if ((page_ == kMain || page_ == kPause || page_ == kMap || page_ == kTeam || page_ == kModel || page_ == kMulti || page_ == kHotspot || page_ == kRouter) && sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) {
        const int i = int(sc - SDL_SCANCODE_1);
        if (page_ == kTeam && i < 2) { sel_ = i; return activate(i); }
        if (page_ == kMap && i < int(maps_.size())) { sel_ = i; return activate(i); }
        if (page_ == kModel && i < 4) { setSel(i); return Action::None; }                     // number = pick that model (Enter plays)
        if ((page_ == kMain || page_ == kPause || page_ == kMulti || page_ == kHotspot || page_ == kRouter) && i < n) { sel_ = i; return activate(i); }
    }
    return Action::None;
}

void MainMenu::onMove(float px, float py) {
    for (size_t i = 0; i < rows_.size(); ++i) if (hit(rows_[i], px, py)) { setSel(int(i)); return; }
}

MainMenu::Action MainMenu::onTap(float px, float py) {
    if (editing_) { editing_ = false; return Action::NameDone; }                            // a tap finishes the name
    if (ipEditing_) { ipEditing_ = false; if (!ipEdit_.empty()) ip_ = ipEdit_; return Action::IpDone; }   // ... and the IP
    for (size_t i = 0; i < rows_.size(); ++i) if (hit(rows_[i], px, py)) { setSel(int(i)); return activate(int(i), true); }
    return Action::None;
}

void MainMenu::draw(SDL_Renderer* r, int w, int h, float dt, const MenuSettings& s) {
    t_ += dt;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    const int u = std::clamp(h / 180, 2, 7); const float U = float(u);
    const int n = rowCount(); sel_ = std::clamp(sel_, 0, n - 1);
    rows_.clear();
    char buf[96];

    if (page_ == kPause) {                                                                  // the pause window: same olive window as Choose Team
        fill(r, 0, 0, float(w), float(h), SDL_Color{0, 0, 0, 110});
        int ids[10]; const int pn = pauseRows(ids);
        const int wu = std::clamp(std::min(u, int((float(h) - 16.f) / (float(pn) * 18.f + 50.f))), 1, std::min(6, std::max(1, int((w - 16) / 352))));
        const float V = float(wu), pad = 4 * V, ww = 250 * V, rowH2 = 18 * V;
        const float wellH = float(pn) * rowH2 + 4 * V, wh = 20 * V + 14 * V + (netInfo_.empty() ? 0.f : 12 * V) + wellH + 12 * V;
        const float wx = std::floor((float(w) - ww) * .5f), wy = std::floor((float(h) - wh) * .5f);
        float cy = windowFrame(r, wx, wy, ww, wh, V, wu, "Game Paused");
        const std::string sub = std::string(s.mode == 1 ? "Deathmatch" : "Classic") + " - " + (maps_.empty() ? "" : maps_[size_t(mapCur_)] + " - ") + (s.ct ? "Counter-Terrorist" : "Terrorist");
        text(r, sub.c_str(), wx + pad + V, cy, std::max(1, wu - 1), kDim);
        cy += 14 * V;
        if (!netInfo_.empty()) { text(r, netInfo_.c_str(), wx + pad + V, cy, std::max(1, wu - 1), kBright); cy += 12 * V; }   // LAN / hotspot: router IP + ping
        box(r, wx + pad, cy, ww - 2 * pad, wellH, std::max(1.f, V / 2), kWell, false);
        scanlines(r, wx + pad, cy, ww - 2 * pad, wellH, V);
        static const char* const names[10] = {"Resume Game", "Drop Weapon", "Restart Match", "Change Map", "Change Team", "Player Model", "Options", "Main Menu", "Quit"};
        for (int i = 0; i < pn; ++i) {
            const SDL_FRect rc{wx + pad + 2 * V, cy + 2 * V + float(i) * rowH2, ww - 2 * pad - 4 * V, rowH2 - 2 * V};
            rows_.push_back(rc);
            const bool on = i == sel_;
            if (on) box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, V / 2), kSel, true);
            const float ty = rc.y + (rc.h - 8 * V) / 2;
            if (on && std::fmod(t_, 0.8f) < 0.5f) text(r, ">", rc.x + 4 * V, ty, wu, kBright);
            const bool off = ids[i] == pDrop && dropName_.empty();                          // Drop Weapon: greyed out while holding the knife
            text(r, names[ids[i]], rc.x + 14 * V, ty, wu, off ? kDim : (on ? kBright : kOrange));
            std::string val;                                                                // current value, right-aligned
            if (ids[i] == pDrop && !dropName_.empty()) { val = dropName_; for (char& c : val) c = char(std::toupper((unsigned char)c)); }
            if (ids[i] == pMap && !maps_.empty()) val = maps_[size_t(mapCur_)];
            else if (ids[i] == pTeam) val = kTeamNames[pickCt_ ? 1 : 0];
            else if (ids[i] == pModel) val = kModelNames[pickCt_ ? 1 : 0][pickModel_];
            if (!val.empty()) text(r, val.c_str(), rc.x + rc.w - 4 * V, ty, std::max(1, wu - 1), on ? kBright : kDim, 2);
        }
        return;
    }

    // dark sidebar fading out to the right, over the map
    fill(r, 0, 0, float(w), float(h), SDL_Color{0, 0, 0, Uint8(page_ == kMain ? 40 : 120)});
    const float sbW = std::min(float(w) * .55f, 150 * U);
    for (int i = 0; i < 28; ++i) {
        const float f = 1.f - float(i) / 28.f, xa = std::floor(float(i) * sbW / 28.f), xb = std::floor(float(i + 1) * sbW / 28.f);
        fill(r, xa, 0, xb - xa, float(h), SDL_Color{kShade.r, kShade.g, kShade.b, (unsigned char)(215.f * f * f)});     // no overlap = no banding
    }
    const float x0 = 10 * U;

    // title
    const int ts = u + 2;
    if (page_ == kMain) {
    text(r, "CS 1.6", x0, h * .10f, ts, kOrange);
    fill(r, x0, h * .10f + 8.f * float(ts) + 3 * U, textW("CS 1.6", ts), 2 * U, kOrange);
    text(r, "Android edition", x0, h * .10f + 8.f * float(ts) + 8 * U, std::max(1, u - 1), kDim);
    }

    // list
    const int su = u + 1; const float rowH = 8.f * float(su) + 6 * U, ly = h * .38f;
    if (page_ == kMain) {
        const float rowW = 8.f * float(su) * 14.f;
        for (int i = 0; i < n; ++i) {
            const bool on = i == sel_;
            const SDL_FRect rc{x0 - 4 * U, ly + float(i) * rowH, rowW, rowH - 2 * U};
            rows_.push_back(rc);
            if (on) {
                box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, U / 2), kOutline, true);
                if (std::fmod(t_, 0.8f) < 0.5f) text(r, ">", rc.x + U, rc.y + (rc.h - 8.f * float(su)) / 2, su, kBright);
            }
            text(r, kMainNames[mainId(i, inGame_)], rc.x + 8.f * float(su) + 4 * U, rc.y + (rc.h - 8.f * float(su)) / 2, su, on ? kBright : kOrange);
        }
    } else {
        // (the main list is hidden while a window is open)
    }

    if (page_ == kMain) return;

    // ---- windows
    const int wu = std::clamp(std::min(u, int((w - 16) / 352)), 1, 6); const float V = float(wu);
    const float pad = 4 * V;
    // A settings window: n rows (label + value), an optional header area (`topExtra` units tall, drawn by `top`), Back at row n, a hint left of Back.
    auto listWindow = [&](const char* title, int n, const std::string* lab, const std::string* val, const bool* arrows, float topExtra, const char* hint, auto&& top) {
        const int gu = std::clamp(std::min(wu, int((float(h) - 16.f) / (float(n) * 16.f + 70.f + topExtra))), 1, 6); const float G = float(gu);
        // Options and Multiplayer pages fill the whole screen; the rows stretch to use the height.
        const float gp = 4 * G, extraH = topExtra * G;
        const float ww = float(w), wh = float(h);
        const float wx = 0, wy = 0;
        const float availH = wh - (20 * G + extraH + 10 * G + 16 * G + 14 * G + 4 * G);
        const float rowH2 = std::clamp(availH / float(n), 16 * G, 30 * G), wellH = float(n) * rowH2 + 4 * G;
        float cy = windowFrame(r, wx, wy, ww, wh, G, gu, title);
        if (topExtra > 0) { top(wx + gp, cy, ww - 2 * gp, extraH - 4 * G, G); cy += extraH; }
        box(r, wx + gp, cy, ww - 2 * gp, wellH, std::max(1.f, G / 2), kWell, false);
        scanlines(r, wx + gp, cy, ww - 2 * gp, wellH, G);
        for (int i = 0; i < n; ++i) {
            const SDL_FRect rc{wx + gp + 2 * G, cy + 2 * G + float(i) * rowH2, ww - 2 * gp - 4 * G, rowH2 - G};
            rows_.push_back(rc);
            const bool on = i == sel_;
            if (on) box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, G / 2), kSel, true);
            const float ty = rc.y + (rc.h - 8 * G) / 2;
            text(r, lab[i], rc.x + 3 * G, ty, gu, on ? kBright : kOrange);
            if (arrows[i]) std::snprintf(buf, sizeof buf, "< %s >", val[i].c_str()); else std::snprintf(buf, sizeof buf, "%s", val[i].c_str());
            text(r, buf, rc.x + rc.w - 3 * G, ty, gu, on ? kBright : kDim, 2);
        }
        const float bw = 56 * G, bh = 16 * G;
        cy = wy + wh - gp - 2 * G - bh;
        const SDL_FRect b{wx + ww - gp - bw - 2 * G, cy, bw, bh};
        rows_.push_back(b);
        box(r, b.x, b.y, b.w, b.h, std::max(1.f, G / 2), sel_ == n ? kSel : kBar, true);
        text(r, "Back", b.x + b.w * .5f, b.y + (b.h - 8 * G) / 2, gu, sel_ == n ? kBright : kOrange, 1);
        text(r, hint, wx + gp + 2 * G, b.y + (b.h - 8 * G) / 2, std::max(1, gu - 1), kDim);
    };
    auto noTop = [](float, float, float, float, float) {};
    if (page_ == kOptions) {
        drawOptions(r, w, h, u, s);
    } else if (page_ == kMode) {
        dm_ = s.mode == 1;
        const bool dm = dm_;
        int ids[gm::kNumOptions]; const int no = modeOptions(ids);
        const int N = 4 + no;                                                              // rows in the well: Mode, Size, Difficulty, the game options, Server
        const int gu = std::clamp(std::min(wu, int((float(h) - 16.f) / (float(N) * 16.f + 100.f))), 1, 6); const float G = float(gu);   // tall window: shrink on small screens
        const float gp = 4 * G;
        // New Game fills the whole screen like Options and Multiplayer; the rows stretch to use the height.
        const float ww = float(w), wh = float(h), wx = 0.f, wy = 0.f, descH = 24 * G, btnH = 16 * G;
        const float availH = wh - (20 * G + 6 * G + descH + 6 * G + btnH + 8 * G);
        const float rowH2 = std::clamp(availH / float(N), 16 * G, 30 * G), wellH = float(N) * rowH2 + 4 * G;
        float cy = windowFrame(r, wx, wy, ww, wh, G, gu, "New Game");
        box(r, wx + gp, cy, ww - 2 * gp, wellH, std::max(1.f, G / 2), kWell, false);
        scanlines(r, wx + gp, cy, ww - 2 * gp, wellH, G);
        const int ps = std::clamp(s.perTeam, 1, gm::kMaxPerTeam);
        for (int i = 0; i < N; ++i) {
            std::string lab, val;
            if (i == 0) { lab = "Mode"; val = gm::name(dm ? gm::Mode::Deathmatch : gm::Mode::Classic); }
            else if (i == 1) { lab = dm ? "Players" : "Team size"; val = dm ? std::to_string(std::clamp(s.dmPlayers, 2, gm::kMaxDmPlayers)) : std::to_string(ps) + " v " + std::to_string(ps); }
            else if (i == 2) { lab = "Bot difficulty"; val = ui::kDifficultyNames[std::clamp(s.botSkill, 0, ui::kNumDifficulties - 1)]; }
            else if (i == N - 1) { lab = "Server"; val = hostLan_ ? "LAN host (others can join)" : "Single player"; }
            else { lab = gm::optionName(ids[i - 3]); val = gm::optionValue(ids[i - 3], s.opt[ids[i - 3]]); }
            const SDL_FRect rc{wx + gp + 2 * G, cy + 2 * G + float(i) * rowH2, ww - 2 * gp - 4 * G, rowH2 - G};
            rows_.push_back(rc);
            const bool on = i == sel_;
            if (on) box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, G / 2), kSel, true);
            const float ty = rc.y + (rc.h - 8 * G) / 2;
            text(r, lab.c_str(), rc.x + 3 * G, ty, gu, on ? kBright : kOrange);
            std::snprintf(buf, sizeof buf, "< %s >", val.c_str());
            text(r, buf, rc.x + rc.w - 3 * G, ty, gu, on ? kBright : kDim, 2);
        }
        cy += wellH + 6 * G;
        const int ds = std::max(1, gu - 1);
        const std::string d1 = dm ? "Free for all: everyone is an enemy." : "Rounds: last team standing wins.";
        const std::string d2 = dm ? "First to " + std::to_string(gm::kFragLimits[std::clamp(s.opt[gm::OptFragLimit], 0, gm::optionCount(gm::OptFragLimit) - 1)]) + " frags wins the match." : "Dead players wait for the next round.";
        text(r, d1, wx + gp + G, cy + 2 * G, ds, kDim);
        text(r, d2, wx + gp + G, cy + 2 * G + 10 * G, ds, kDim);
        cy = wy + wh - gp - 2 * G - btnH;                                                  // Back / Next sit at the bottom of the screen
        const char* bl[2] = {"Back", "Next"};
        const float bw = 56 * G, gap2 = 6 * G;
        for (int i = 0; i < 2; ++i) {
            const SDL_FRect b{wx + ww - gp - 2 * bw - gap2 + float(i) * (bw + gap2), cy, bw, btnH};
            rows_.push_back(b);
            const bool on = sel_ == N + i;
            box(r, b.x, b.y, b.w, b.h, std::max(1.f, G / 2), on ? kSel : kBar, true);
            text(r, bl[i], b.x + b.w * .5f, b.y + (b.h - 8 * G) / 2, gu, on ? kBright : kOrange, 1);
        }
        text(r, "Left/Right: change", wx + gp + G, cy + (btnH - 8 * G) / 2, std::max(1, gu - 1), kDim);
    } else if (page_ == kMap) {
        const int total = int(maps_.size()), vis = std::min(total, 8);
        const float ww = 300 * V, rowH2 = 18 * V, btnH = 16 * V, wellH = float(vis) * rowH2 + 4 * V;
        const float wh = 20 * V + 14 * V + wellH + 8 * V + btnH + 8 * V;
        const float wx = std::floor((float(w) - ww) * .5f), wy = std::floor((float(h) - wh) * .5f);
        float cy = windowFrame(r, wx, wy, ww, wh, V, wu, "Change Map");
        text(r, "Pick a map - the match restarts on it.", wx + pad + V, cy, std::max(1, wu - 1), kDim);
        cy += 14 * V;
        box(r, wx + pad, cy, ww - 2 * pad, wellH, std::max(1.f, V / 2), kWell, false);
        scanlines(r, wx + pad, cy, ww - 2 * pad, wellH, V);
        rows_.assign(size_t(total) + 1, SDL_FRect{0, 0, 0, 0});                             // row index = map index; rows scrolled out stay unclickable
        const int first = std::clamp(std::min(sel_, total - 1) - vis / 2, 0, total - vis);
        for (int k = 0; k < vis; ++k) {
            const int i = first + k;
            const SDL_FRect rc{wx + pad + 2 * V, cy + 2 * V + float(k) * rowH2, ww - 2 * pad - 4 * V, rowH2 - 2 * V};
            rows_[size_t(i)] = rc;
            const bool on = i == sel_;
            if (on) box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, V / 2), kSel, true);
            const float ty = rc.y + (rc.h - 8 * V) / 2;
            if (on && std::fmod(t_, 0.8f) < 0.5f) text(r, ">", rc.x + 4 * V, ty, wu, kBright);
            text(r, maps_[size_t(i)].c_str(), rc.x + 14 * V, ty, wu, on ? kBright : kOrange);
            if (i == mapCur_) text(r, "current", rc.x + rc.w - 4 * V, ty, std::max(1, wu - 1), on ? kBright : kDim, 2);
        }
        cy += wellH + 8 * V;
        const float bw = 56 * V;
        const SDL_FRect b{wx + ww - pad - bw, cy, bw, btnH};
        rows_[size_t(total)] = b;
        box(r, b.x, b.y, b.w, b.h, std::max(1.f, V / 2), sel_ == total ? kSel : kBar, true);
        text(r, "Back", b.x + b.w * .5f, b.y + (b.h - 8 * V) / 2, wu, sel_ == total ? kBright : kOrange, 1);
        text(r, "Enter: play this map", wx + pad + V, b.y + (b.h - 8 * V) / 2, std::max(1, wu - 1), kDim);
    } else if (page_ == kTeam) {
        const float ww = float(w), wh = float(h), wx = 0.f, wy = 0.f, btnH = 16 * V;
        const float teamH = std::clamp((wh - (20 * V + 14 * V + 4 * V + 8 * V + btnH + 8 * V)) / 2.f, 26 * V, 70 * V);
        float cy = windowFrame(r, wx, wy, ww, wh, V, wu, "Choose Team");
        text(r, fromPause_ ? "Select a team - the match restarts." : "Select the team you want to join.", wx + pad + V, cy, std::max(1, wu - 1), kDim);
        cy += 14 * V;
        const float wellH = 2 * teamH + 4 * V;
        box(r, wx + pad, cy, ww - 2 * pad, wellH, std::max(1.f, V / 2), kWell, false);
        scanlines(r, wx + pad, cy, ww - 2 * pad, wellH, V);
        for (int i = 0; i < 2; ++i) {
            const SDL_FRect rc{wx + pad + 2 * V, cy + 2 * V + float(i) * teamH, ww - 2 * pad - 4 * V, teamH - V};
            rows_.push_back(rc);
            const bool on = i == sel_;
            if (on) box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, V / 2), kSel, true);
            const SDL_Color tc = i == 0 ? kBlue : kRed;
            box(r, rc.x + 4 * V, rc.y + (rc.h - 14 * V) / 2, 14 * V, 14 * V, std::max(1.f, V / 2), SDL_Color{(unsigned char)(tc.r / 2), (unsigned char)(tc.g / 2), (unsigned char)(tc.b / 2), 255}, true);
            text(r, i == 0 ? "CT" : "T", rc.x + 11 * V, rc.y + (rc.h - 8 * V) / 2, wu, tc, 1);
            const float ty = rc.y + (rc.h - 8 * V) / 2;
            if (on && std::fmod(t_, 0.8f) < 0.5f) text(r, ">", rc.x + 22 * V, ty, wu, kBright);
            text(r, kTeamNames[1 - i], rc.x + 34 * V, ty, wu, on ? kBright : kOrange);   // row 0 = CT, row 1 = T
            text(r, "4 models", rc.x + rc.w - 4 * V, ty, std::max(1, wu - 1), on ? kBright : kDim, 2);
        }
        cy = wy + wh - pad - 2 * V - btnH;
        const float bw = 56 * V;
        const SDL_FRect b{wx + ww - pad - bw - 2 * V, cy, bw, btnH};
        rows_.push_back(b);
        box(r, b.x, b.y, b.w, b.h, std::max(1.f, V / 2), sel_ == 2 ? kSel : kBar, true);
        text(r, "Back", b.x + b.w * .5f, b.y + (b.h - 8 * V) / 2, wu, sel_ == 2 ? kBright : kOrange, 1);
        text(r, "Enter / 1-2: pick", wx + pad + V, b.y + (b.h - 8 * V) / 2, std::max(1, wu - 1), kDim);
    } else if (page_ == kModel) {
        const int team = pickCt_ ? 1 : 0;
        const float ww = float(w), wh = float(h), wx = 0.f, wy = 0.f, btnH = 16 * V;
        const float rowH2 = std::clamp((wh - (20 * V + 8 * V + btnH + 8 * V + 4 * V)) / 4.f, 20 * V, 44 * V), wellH = 4 * rowH2 + 4 * V;
        const std::string title = std::string("Player Models - ") + kTeamNames[team];
        float cy = windowFrame(r, wx, wy, ww, wh, V, wu, title.c_str());
        const float lw = std::max(170 * V, ww * 0.4f), gap = 4 * V, pw = ww - 2 * pad - lw - gap;
        box(r, wx + pad, cy, lw, wellH, std::max(1.f, V / 2), kWell, false);
        scanlines(r, wx + pad, cy, lw, wellH, V);
        const SDL_Color tc = pickCt_ ? kBlue : kRed;
        for (int i = 0; i < 4; ++i) {
            const SDL_FRect rc{wx + pad + 2 * V, cy + 2 * V + float(i) * rowH2, lw - 4 * V, rowH2 - V};
            rows_.push_back(rc);
            const bool on = i == sel_, cur = i == pickModel_;
            if (on) box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, V / 2), kSel, true);
            const float ty = rc.y + (rc.h - 8 * V) / 2;
            std::snprintf(buf, sizeof buf, "%d", i + 1);
            text(r, buf, rc.x + 4 * V, ty, wu, cur ? tc : kDim);
            text(r, kModelNames[team][i], rc.x + 16 * V, ty, wu, on ? kBright : kOrange);
            if (cur) text(r, "*", rc.x + rc.w - 4 * V, ty, wu, tc, 2);
        }
        const float px0 = wx + pad + lw + gap;                               // preview well (rendered by the engine, transparent background)
        box(r, px0, cy, pw, wellH, std::max(1.f, V / 2), kWell, false);
        scanlines(r, px0, cy, pw, wellH, V);
        if (preview_) {
            const float ph = wellH - 6 * V, pwid = ph * 0.75f;               // the preview is 3:4
            const SDL_FRect d{std::floor(px0 + (pw - pwid) * .5f), cy + 3 * V, pwid, ph};
            SDL_RenderTexture(r, preview_, nullptr, &d);
        }
        text(r, kModelNames[team][pickModel_], px0 + pw * .5f, cy + wellH - 9 * V, std::max(1, wu - 1), kBright, 1);
        cy = wy + wh - pad - 2 * V - btnH;
        const char* bl[2] = {"Back", "Play"};
        const float bw = 56 * V, gap2 = 6 * V;
        for (int i = 0; i < 2; ++i) {
            const SDL_FRect b{wx + ww - pad - 2 * V - 2 * bw - gap2 + float(i) * (bw + gap2), cy, bw, btnH};
            rows_.push_back(b);
            const bool on = sel_ == 4 + i;
            box(r, b.x, b.y, b.w, b.h, std::max(1.f, V / 2), on ? kSel : kBar, true);
            text(r, bl[i], b.x + b.w * .5f, b.y + (b.h - 8 * V) / 2, wu, on ? kBright : kOrange, 1);
        }
        text(r, "Up/Down: model   Enter: play", wx + pad + V, cy + (btnH - 8 * V) / 2, std::max(1, wu - 1), kDim);
    } else if (page_ == kMulti) {
        const std::string lab[2] = {"LAN Hotspot", "LAN Router"}, val[2] = {"...", "..."};
        const bool arr[2] = {false, false};
        listWindow("Multiplayer", 2, lab, val, arr, 0, "Play on your local network", noTop);
    } else if (page_ == kHotspot) {
        const std::string lab[3] = {"Create Server", "Router IP", "Connect to Server"};
        auto fit = [](const std::string& v) { return v.size() > 22 ? ".." + v.substr(v.size() - 20) : v; };   // a long host name shows its tail (the part you are typing)
        const std::string val[3] = {"Host", ipEditing_ ? fit(ipEdit_) + ((int(t_ * 2.f) & 1) ? " " : "_") : fit(ip_), "Join"};
        const bool arr[3] = {false, false, false};
        listWindow("LAN Hotspot", 3, lab, val, arr, 0, ipEditing_ ? "Type IP or host[:port], Enter = ok" : status_.empty() ? "Enter: select" : status_.c_str(), noTop);
    } else {
        const std::string lab[3] = {"Create Server", "Find Server", "Connect to Server"}, val[3] = {"Host", "Scan", "Join"};
        const bool arr[3] = {false, false, false};
        listWindow("LAN Router", 3, lab, val, arr, 0, status_.empty() ? "Enter: select" : status_.c_str(), noTop);
    }
}

// ---- Options: one window like CS 1.6's ------------------------------------------------------------------------------------------------
//   [ Multiplayer ][ Game ][ Touch ][ Audio ][ Video ]          tabs; the open one is raised and joins the panel below
//   +- Group ------------------------------+          etched group boxes, label on the left, value field on the right
//   |  Label                    [ value  ] |
//   +--------------------------------------+
//                               [ OK ] [ Cancel ] [ Apply ]
void MainMenu::drawOptions(SDL_Renderer* r, int w, int h, int u, const MenuSettings& s) {
    if (!haveSnap_) { snap_ = s; haveSnap_ = true; }                                         // what Cancel goes back to
    fill(r, 0, 0, float(w), float(h), SDL_Color{0, 0, 0, 110});
    const int wu = std::clamp(std::min(u, std::min(int((w - 16) / 340), int((h - 16) / 184))), 1, 6); const float V = float(wu);
    const int fs = std::max(1, wu - (wu > 2 ? 0 : 0));                                       // text scale
    const float ww = 340 * V, wh = 184 * V, pad = 4 * V;
    const float wx = std::floor((float(w) - ww) * .5f), wy = std::floor((float(h) - wh) * .5f);
    float cy = windowFrame(r, wx, wy, ww, wh, V, wu, "Options");

    // ---- tabs
    const float tabH = 13 * V, bodyTop = cy + tabH, bodyH = 112 * V + 10 * V;
    float tx = wx + pad + 2 * V; float selX = 0, selW = 0;
    for (int t = 0; t < kOptTabs; ++t) {
        const float tw = textW(kOptTabNames[t], fs) + 14 * V, on = t == optTab_;
        const SDL_FRect rc{tx, on ? cy - V : cy + V, tw, on ? tabH + V : tabH - V};
        rows_.push_back(rc);
        box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, V / 2), on ? kWin : kBar, true);
        text(r, kOptTabNames[t], rc.x + rc.w * .5f, rc.y + (rc.h - 8 * V) / 2 - (on ? 0 : 0), fs, sel_ == t ? kBright : (on ? kOrange : kDim), 1);
        if (sel_ == t) box(r, rc.x + 2 * V, rc.y + 2 * V, rc.w - 4 * V, rc.h - 3 * V, 1, SDL_Color{0, 0, 0, 0}, false);   // keyboard focus
        if (on) { selX = rc.x; selW = rc.w; }
        tx += tw + V;
    }
    box(r, wx + pad, bodyTop, ww - 2 * pad, bodyH, std::max(1.f, V / 2), kWin, true);
    fill(r, selX + V / 2, bodyTop, selW - V, std::max(1.f, V / 2) + 1, kWin);                 // the open tab runs into the panel
    // ---- controls
    int n; const OptItem* it = optItems(optTab_, n);
    const float gx = wx + pad + 4 * V, gw = ww - 2 * pad - 8 * V, rowH = 17 * V;
    float y = bodyTop + 8 * V;
    for (int i = 0; i < n;) {
        int j = i; while (j < n && std::string(it[j].group) == it[i].group) ++j;                // items i..j-1 share a group
        const float gh = 10 * V + float(j - i) * rowH + 4 * V;
        const float bx = gx, by = y + 4 * V;
        const SDL_Color edge = kWinDark, hi = kWinLite;                                         // etched frame: dark line with a light one under it
        const float lw = std::max(1.f, V / 2);
        const float tw = textW(it[i].group, fs) + 6 * V;
        for (int k = 0; k < 2; ++k) {
            const float o = k ? lw : 0.f; const SDL_Color c = k ? hi : edge;
            fill(r, bx + o, by + o, 5 * V, lw, c); fill(r, bx + 5 * V + tw + o, by + o, gw - 5 * V - tw, lw, c);
            fill(r, bx + o, by + o, lw, gh, c); fill(r, bx + gw + o - lw, by + o, lw, gh, c);
            fill(r, bx + o, by + gh + o, gw, lw, c);
        }
        text(r, it[i].group, bx + 8 * V, by - 4 * V + V, fs, kBright);
        for (int k = i; k < j; ++k) {
            const int row = kOptTabs + k;
            const SDL_FRect rc{bx + 3 * V, by + 8 * V + float(k - i) * rowH, gw - 6 * V, rowH - V};
            rows_.push_back(rc);
            const bool on = sel_ == row;
            if (on) box(r, rc.x, rc.y, rc.w, rc.h, std::max(1.f, V / 2), kSel, true);
            const float ty = rc.y + (rc.h - 8 * V) / 2;
            text(r, it[k].label, rc.x + 4 * V, ty, fs, on ? kBright : kOrange);
            // value field: a sunken box on the right
            const float fw = std::min(150 * V, rc.w * .55f), fx = rc.x + rc.w - fw - 3 * V, fy = rc.y + 2 * V, fh = rc.h - 4 * V;
            box(r, fx, fy, fw, fh, std::max(1.f, V / 2), kWellDark, false);
            std::string val; bool arrows = false;
            const int id = it[k].id;
            if (it[k].kind == okName) val = editing_ ? edit_ + ((int(t_ * 2.f) & 1) ? " " : "_") : s.name;
            else if (it[k].kind == okSlider) {
                const int v = std::clamp(id == int(Setting::VolMaster) ? s.volMaster : id == int(Setting::VolFx) ? s.volFx : s.volMusic, 0, ui::kMaxVolume);
                const float tkx = fx + 3 * V, tkw = fw - 30 * V, tky = fy + fh * .5f - V;
                box(r, tkx, tky, tkw, 2 * V, 1, kInset, false);                                                   // slider: track, fill, knob
                fill(r, tkx + 1, tky + 1, std::max(0.f, (tkw - 2) * float(v) / float(ui::kMaxVolume)), 2 * V - 2, kOrange);
                box(r, tkx + (tkw - 3 * V) * float(v) / float(ui::kMaxVolume), fy + 2 * V, 3 * V, fh - 4 * V, 1, on ? kBright : kBar, true);
                text(r, std::to_string(v * 10) + "%", fx + fw - 3 * V, fy + (fh - 8 * V) / 2, fs, on ? kBright : kDim, 2);
                continue;
            } else if (it[k].kind == okValue) {
                arrows = true;
                switch (Setting(id)) {
                    case Setting::CrossColor: val = ui::kCrossColors[std::clamp(s.crossColor, 0, ui::kNumCrossColors - 1)].name; break;
                    case Setting::CrossSize: val = ui::kCrossSizes[std::clamp(s.crossSize, 0, ui::kNumCrossSizes - 1)]; break;
                    case Setting::Resolution: { const int ri = std::clamp(s.res, 0, ui::kNumRes - 1); val = ri == 0 ? "Native" : std::string(ui::kRes[ri].label); break; }
                    case Setting::Aspect: val = s.aspect ? "Widescreen" : "Normal (4:3)"; break;
                    case Setting::Stretch: val = s.stretch ? "On" : "Off"; break;
                    case Setting::TouchSens: case Setting::MouseSens: {
                        char sb[16]; std::snprintf(sb, sizeof sb, "%.2fx", double(ui::sensScale(id == int(Setting::TouchSens) ? s.touchSens : s.mouseSens)));
                        val = sb; break; }
                    case Setting::InvertY: val = s.invertY ? "On" : "Off"; break;
                    case Setting::RawInput: val = s.rawInput ? "On" : "Off"; break;
                    case Setting::BotSkill: val = ui::kDifficultyNames[std::clamp(s.botSkill, 0, ui::kNumDifficulties - 1)]; break;
                    default: break;
                }
            } else {                                                                                               // okAction: a toggle / cycle
                arrows = true;
                switch (Action(id)) {
                    case Action::ToggleTeam: val = s.ct ? "Counter-Terrorist" : "Terrorist"; break;
                    case Action::ToggleDebug: val = s.killScope ? "My team" : "Everyone"; break;
                    case Action::ToggleKillFlash: val = s.killFlash ? "On" : "Off"; break;
                    case Action::ToggleFps: val = s.showFps ? "On" : "Off"; break;
                    case Action::ToggleFullscreen: val = s.fullscreen ? "On" : "Off"; break;
                    default: break;
                }
            }
            const SDL_Color vc = on ? kBright : kDim;
            if (arrows && on) { text(r, "<", fx + 3 * V, fy + (fh - 8 * V) / 2, fs, kOrange); text(r, ">", fx + fw - 3 * V, fy + (fh - 8 * V) / 2, fs, kOrange, 2); }
            text(r, val, fx + fw * .5f, fy + (fh - 8 * V) / 2, fs, vc, 1);
        }
        if (optTab_ == 0 && std::string(it[i].group) == "Crosshair") {                                              // preview, left of the group's fields
            const float pw = 44 * V, ph = 30 * V, px = bx + gw - pw - 3 * V - std::min(150 * V, (gw - 6 * V) * .55f) - 6 * V, py = by + 10 * V + (float(j - i) * rowH - ph) * .5f;
            if (px > bx + 70 * V) {
                box(r, px, py, pw, ph, std::max(1.f, V / 2), kWellDark, false);
                fill(r, px + V, py + V, pw - 2 * V, ph - 2 * V, kInset);
                ui::drawCrosshair(r, px + pw * .5f, py + ph * .5f, V, s.crossColor, s.crossSize);
            }
        }
        y += gh + 8 * V;
        i = j;
    }
    // ---- OK / Cancel / Apply
    static const char* const bn[3] = {"OK", "Cancel", "Apply"};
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
    const char* hint = optTab_ == 1 ? "Bot difficulty: next New Game" : optTab_ == 2 ? "Raw input off = system mouse acceleration" : optTab_ == 3 ? "Saved; no audio in the game yet" : optTab_ == 4 ? "Stretch fills the screen, no black bars" : editing_ ? "Type, Enter = ok, Esc = cancel" : "";
    text(r, hint, wx + pad + 2 * V, by + (bh - 8 * V) / 2, std::max(1, wu - 1), kDim);
}
