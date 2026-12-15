#pragma once
// Old-school main menu: big title on a dark left sidebar over the (slowly turning) map, a plain list
//   [Resume Game]  Multiplayer  New Game  Options  Quit
// (Resume only shows while a game is in progress), plus two olive windows: Options and Multiplayer (LAN Hotspot / LAN Router: create, find and join a server).
// Input: Up/Down (W/S) + Enter/Space, number keys, mouse hover/click, touch taps, Esc = back (or resume).
// New Game opens two more windows: Choose Team (Counter-Terrorist / Terrorist), then Player Models (pick one of the team's 4,
// with a live preview the engine renders into a texture, see previewModel() / setPreview()), then Play starts the game.
// The menu never touches the game: it returns an Action and the engine does the work.
#include <SDL3/SDL.h>
#include "game/gamemode.h"
#include "render/ui_settings.h"
#include "render/res_file.h"
#include <algorithm>
#include <string>
#include <vector>

struct MenuSettings { bool ct = false, fullscreen = false, killFlash = false, showFps = false, leftHand = false; int killScope = 0;   /* kill messages in chat: 0 everyone, 1 my team */ int model = 0; int botSkill = 1; int mode = 0, perTeam = 5, dmPlayers = 8; int opt[gm::kNumOptions] = {2, 2, 2, 1, 1, 0, 0, 0};
    // Options pages: multiplayer name, crosshair, sound (stored; there is no audio yet), video
    std::string name = "Player";
    int crossColor = 0, crossSize = 2;
    int volMaster = 8, volFx = 10, volMusic = 6;          // 0..ui::kMaxVolume
    int touchSens = ui::kDefaultSens, mouseSens = ui::kDefaultSens;   // Options > Touch: look speed of finger / mouse, ui::sensScale()
    bool invertY = false, rawInput = true;                // invert the vertical look; raw input = mouse motion without the system's acceleration
    int gamma = ui::kDefaultLevel, bright = ui::kDefaultLevel;   // Options > Video sliders, ui::levelValue()
    int keys[ui::kNumBinds] = {SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D, SDL_SCANCODE_SPACE, SDL_SCANCODE_LCTRL, SDL_SCANCODE_LSHIFT,
                               SDL_SCANCODE_E, SDL_SCANCODE_B, SDL_SCANCODE_G, SDL_SCANCODE_T};   // Options > Keyboard (ui::Bind order)
    int res = ui::kDefaultRes, aspect = 0, stretch = 1;   // aspect: 0 Normal (4:3) / 1 Widescreen; stretch: 1 = fill the whole screen (no black bars), 0 = keep the picture's shape with bars
};   // opt = value-table indices of Options > Game options (gm::applyOptions)   // model: 0..3 within the team; botSkill 0 best .. 4 bad, 5 expert, 6 mixed (ui::kDifficulty*); mode = gm::Mode index (0 Classic, 1 Deathmatch, 2 Team Deathmatch, 3 Last Man Standing, 4 VIP), perTeam (Classic, you included), dmPlayers (Deathmatch, you included)

class MainMenu {
public:
    enum class Action { None, Resume, Drop, NewGame, ChangeMap, MainMenu, Quit, ToggleTeam, ToggleFullscreen, ToggleDebug, ToggleKillFlash, ToggleFps, ToggleLeftHand, CycleMode, CycleSize, CycleOption, CycleSetting, EditName, NameDone, NameCancel,
                        MultiCreate, MultiFind, MultiConnect, EditIp, IpDone, IpCancel,
                        OptionsApply, OptionsCancel, BindKey, BindDefaults };   // Options window buttons: OK / Apply keep what is set (it is already applied), Cancel: the engine puts snapshot() back   // Multiplayer > LAN Hotspot / LAN Router (see lanRouter() / lanIp())
    enum class Setting { CrossColor, CrossSize, VolMaster, VolFx, VolMusic, Resolution, Aspect, Stretch, TouchSens, MouseSens, InvertY, RawInput, BotSkill, Gamma, Brightness };
    void setInGame(bool g) { inGame_ = g; }
    void loadResources(const std::string& assets);      // GameMenu.res and the Options layouts from assets/resource/
    void loadBackground(SDL_Renderer* r, const std::string& assets);   // call once after the renderer exists (and again if it is recreated)
    void show(bool ct = false, int model = 0) { page_ = kMain; sel_ = 0; pickCt_ = appliedCt_ = ct; pickModel_ = appliedModel_ = std::clamp(model, 0, 3); fromPause_ = modelDirect_ = false; }
    // The maps the pause window can switch to (Change Map shows only when there is more than one) and the one that is loaded.
    void setMaps(const std::vector<std::string>& m, const std::string& cur) { maps_ = m; mapCur_ = 0; for (size_t i = 0; i < m.size(); ++i) if (m[i] == cur) mapCur_ = int(i); }
    // Pause window: the weapon the Drop Weapon button would throw (e.g. "ak47"); empty = nothing droppable (knife, dead ...): the row is greyed out.
    void setDroppable(const std::string& weaponName) { dropName_ = weaponName; }
    int pickedMap() const { return mapPick_; }   // call when the menu (re)appears
    // The team / model chosen in the New Game flow (valid when onKey / onTap returned NewGame).
    bool pickedCt() const { return pickCt_; }
    int pickedModel() const { return pickModel_; }
    // Player Models page: which PlayerView model (0..3 T, 4..7 CT) to preview, or -1 when that page is not showing.
    // The engine renders it into a texture each frame and hands it back here (the texture stays owned by the engine).
    int previewModel() const { return page_ == kModel ? (pickCt_ ? 4 : 0) + pickModel_ : -1; }
    void setPreview(SDL_Texture* t) { preview_ = t; }
    const MenuSettings& snapshot() const { return snap_; }   // after OptionsCancel: the settings as they were when the Options window opened (or was last applied)
    Setting setting() const { return setting_; }   // after CycleSetting: which one, and which way (+1 / -1)
    int settingDir() const { return settingDirOut_; }
    int settingAbs() const { return settingAbs_; }   // a slider clicked at a spot: the level to set (0..), else -1 = step by settingDir()
    // Options > Keyboard: after BindKey, which action (ui::Bind) and the scancode pressed for it.
    int bindIndex() const { return bindIdxOut_; }
    int bindScancode() const { return bindKeyOut_; }
    // Player-name editing: EditName -> the engine calls beginEdit() + SDL_StartTextInput; text arrives through onText(); Enter = NameDone, Esc = NameCancel.
    void beginEdit(const std::string& cur) { editing_ = true; edit_ = cur; }
    bool editing() const { return editing_; }
    const std::string& editedName() const { return edit_; }
    void onText(const char* utf8);
    // Multiplayer: LAN Hotspot (Create Server / Router IP / Connect to Server) and LAN Router (Create Server / Find Server / Connect to Server).
    // The menu only reports the choice (MultiCreate / MultiFind / MultiConnect); the engine does the networking and may show feedback with setStatus().
    bool lanRouter() const { return lanRouter_; }                    // which sub-menu the last Multi* action came from
    const std::string& lanIp() const { return ip_; }                 // the host IP typed under Router IP (Hotspot)
    bool hostLan() const { return hostLan_; }                        // New Game > Server: LAN host (the engine opens a LAN server when the game starts)
    void setLanIp(const std::string& ip) { ip_ = ip; }
    void setNetInfo(const std::string& s) { netInfo_ = s; }          // pause window: "Router IP x  Ping n ms" line (empty = hidden)
    void setStatus(const std::string& s) { status_ = s; }            // one line shown next to Back on the LAN pages
    bool editingIp() const { return ipEditing_; }
    int optionIndex() const { return optIdx_; }   // after CycleOption: which game option, and which way (+1 / -1)
    int optionDir() const { return optDirOut_; }
    Action onKey(SDL_Scancode sc);
    void onMove(float px, float py);
    Action onTap(float px, float py);
    void draw(SDL_Renderer* r, int w, int h, float dt, const MenuSettings& s);
private:
    enum Page { kMain = 0, kOptions = 1, kMulti = 2, kTeam = 3, kModel = 4, kMode = 5, kPause = 10, kMap = 11, kHotspot = 12, kRouter = 13 };
    Setting setting_ = Setting::CrossColor; int setDir_ = 1, settingDirOut_ = 1;
    bool editing_ = false; std::string edit_;
    bool lanRouter_ = false, ipEditing_ = false; std::string ip_ = "192.168.43.1", ipEdit_, status_, netInfo_;   // 192.168.43.1 = the usual Android hotspot gateway
    bool hostLan_ = false;                                     // New Game page: "Server" row, false = single player, true = host a LAN server
    int mode_ = 0;                                             // Game Mode page: the mode shown (a gm::Mode index; set each draw / on CycleMode), each mode lists its own options
    int modeOptions(int* out) const;                           // the gm::Opt ids shown for the current mode; returns how many
    int modeOptCount() const { int t[gm::kNumOptions]; return modeOptions(t); }
    int modeNextRow() const { return 5 + modeOptCount(); }     // rows: Mode, Size, Difficulty, options..., Server, Back, Next
    int optIdx_ = 0, optDir_ = 1, optDirOut_ = 1;
    // Options: one window like CS 1.6's, tabs on top (Multiplayer / Game / Touch / Audio / Video), grouped controls, OK / Cancel / Apply at the bottom.
    // rows: the tabs, then the controls of the tab, then OK, Cancel, Apply. Changes apply at once; Cancel restores snap_.
    static constexpr int kOptTabs = 7;   // Multiplayer, Keyboard, Mouse, Video, Advanced, Touch, Audio
    int settingAbs_ = -1, bindIdxOut_ = 0, bindKeyOut_ = 0, capIdx_ = 0, keyScroll_ = 0; bool capturing_ = false;   // capturing_: waiting for the key to bind
    int optTab_ = 0, optItemCount() const;
    MenuSettings snap_; bool haveSnap_ = false;
    void drawOptions(SDL_Renderer* r, int w, int h, int u, const MenuSettings& s);
    Action closeOptions(bool cancel);
    int page_ = kMain, sel_ = 0;
    bool inGame_ = false, pickCt_ = false, appliedCt_ = false;
    int appliedModel_ = 0;
    bool fromPause_ = false, modelDirect_ = false;            // Change Team / Player Model opened from the pause window (modelDirect_: model page without the team page)
    std::vector<std::string> maps_; int mapCur_ = 0, mapPick_ = 0;
    std::string dropName_;
    int pauseRows(int* out) const;                            // the row ids of the pause window; returns how many
    int pauseRowOf(int id) const;
    int pickModel_ = 0;
    SDL_Texture* preview_ = nullptr;
    float t_ = 0;
    SDL_Texture* bg_ = nullptr;
    struct GameItem { std::string label; int id; bool onlyInGame; };
    std::vector<GameItem> menu_;                               // from GameMenu.res
    res::Node layout_[3];                                      // OptionsSubMultiplayer / Mouse / Video .res
    std::vector<int> mainIds() const;                          // the entries showing now
    std::vector<SDL_FRect> rows_;                              // hit boxes of the current page, from the last draw
    int rowCount() const;
    Action activate(int row, bool tap = false);   // tap: a touch / click on a model row only selects it (Enter plays)
    void setSel(int i) { sel_ = i; if (page_ == kModel && i < 4) pickModel_ = i; }   // the preview follows the highlight
    void back();
};
