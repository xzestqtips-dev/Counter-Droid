#pragma once

#include <SDL3/SDL.h>
#include "game/gamemode.h"
#include "render/ui_settings.h"
#include "render/res_file.h"
#include <algorithm>
#include <string>
#include <vector>

struct MenuSettings {
    bool ct = false, fullscreen = false, killFlash = false, showFps = false, leftHand = false;
    int killScope = 0;
    int model = 0;
    int botSkill = 1;
    int mode = 0, perTeam = 5, dmPlayers = 8;
    int opt[gm::kNumOptions] = {2, 2, 2, 1, 1, 0, 0, 0};

    std::string name = "Player";
    int crossColor = 0, crossSize = 2;
    // cl_dynamiccrosshair / cl_crosshair_translucent / cl_crosshair_size auto (saved in config.cfg)
    bool crossDynamic = false, crossTranslucent = false, crossAuto = false,
        crossObserver = true; // cl_observercrosshair
    bool radar = true;        // CS 1.6 radar (top-left), teammates only
    int fov = 0; // index into ui::kFovs
    int volMaster = 8, volFx = 10, volMusic = 6;
    int touchSens = ui::kDefaultSens, mouseSens = ui::kDefaultSens;
    bool invertY = false, rawInput = true;
    int gamma = ui::kDefaultLevel, bright = ui::kDefaultLevel;
    int keys[ui::kNumBinds] = {SDL_SCANCODE_W,      SDL_SCANCODE_S,     SDL_SCANCODE_A,
                               SDL_SCANCODE_D,      SDL_SCANCODE_SPACE, SDL_SCANCODE_LCTRL,
                               SDL_SCANCODE_LSHIFT, SDL_SCANCODE_E,     SDL_SCANCODE_B,
                               SDL_SCANCODE_G,      SDL_SCANCODE_T,     SDL_SCANCODE_V};
    int res = ui::kDefaultRes, aspect = 0, stretch = 1;
    // Voice page (multiplayer only). volVoice = receive volume, micVol = transmit volume.
    bool voiceEnable = true, voicePtt = false, micBoost = false;
    int volVoice = ui::kMaxVolume, micVol = ui::kDefaultMicVol, micSens = ui::kDefaultMicSens,
        overdrive = 0;
    // Live, not saved: set by the engine for the mic test meter.
    bool micTest = false;
    float micLevel = 0.f;
};

class MainMenu {
public:
    void showTeamPage(); // built-in team page, used when the CS team menu is not installed
    enum class Action {
        None,
        Resume,
        Drop,
        NewGame,
        ChangeMap,
        MainMenu,
        Quit,
        ToggleTeam,
        VguiTeam,
        ToggleFullscreen,
        ToggleDebug,
        ToggleKillFlash,
        ToggleFps,
        ToggleLeftHand,
        CycleMode,
        CycleSize,
        CycleOption,
        CycleSetting,
        EditName,
        NameDone,
        NameCancel,
        MultiCreate,
        MultiFind,
        MultiConnect,
        EditIp,
        IpDone,
        IpCancel,
        OptionsApply,
        OptionsCancel,
        BindKey,
        BindDefaults,
        TestMic
    };
    enum class Setting {
        CrossColor,
        CrossSize,
        Fov,
        VolMaster,
        VolFx,
        VolMusic,
        Resolution,
        Aspect,
        Stretch,
        TouchSens,
        MouseSens,
        InvertY,
        RawInput,
        BotSkill,
        Gamma,
        Brightness,
        VoiceEnable,
        VolVoice,
        MicVol,
        MicBoost,
        Overdrive,
        VoicePtt,
        MicSens
    };

    void setInGame(bool g) { inGame_ = g; }

    // The real GameMenu.res page (cs_ui) owns the top level; these open the built-in pages it hands off to.
    bool onMainPage() const { return page_ == kMain || page_ == kPause; }

    void openOptions() {
        page_ = kOptions;
        optTab_ = 0;
        sel_ = 0;
        haveSnap_ = false;
    }

    void openNewGame() {
        page_ = kMode;
        sel_ = modeNextRow();
    }

    void openMaps() {
        page_ = kMap;
        sel_ = mapCur_;
    }

    void openMulti() {
        page_ = kHotspot;
        sel_ = 0;
    }

    void loadResources(const std::string& assets);
    void loadBackground(SDL_Renderer* r, const std::string& assets);

    void show(bool ct = false, int model = 0) {
        page_ = kMain;
        sel_ = 0;
        pickCt_ = appliedCt_ = ct;
        pickModel_ = appliedModel_ = std::clamp(model, 0, 3);
        fromPause_ = modelDirect_ = false;
    }

    void setMaps(const std::vector<std::string>& m, const std::string& cur) {
        maps_ = m;
        mapCur_ = 0;
        for (size_t i = 0; i < m.size(); ++i) {
            if (m[i] == cur) {
                mapCur_ = int(i);
            }
        }
    }

    void setDroppable(const std::string& weaponName) { dropName_ = weaponName; }

    int pickedMap() const { return mapPick_; }

    bool pickedCt() const { return pickCt_; }

    int pickedModel() const { return pickModel_; }

    int previewModel() const { return page_ == kModel ? (pickCt_ ? 4 : 0) + pickModel_ : -1; }

    void setPreview(SDL_Texture* t) { preview_ = t; }

    const MenuSettings& snapshot() const { return snap_; }

    Setting setting() const { return setting_; }

    int settingDir() const { return settingDirOut_; }

    int settingAbs() const { return settingAbs_; }

    // True while the Options > Voice page is showing (the mic test only runs there).
    bool onVoicePage() const { return page_ == kOptions && optTab_ == 7; }

    int bindIndex() const { return bindIdxOut_; }

    int bindScancode() const { return bindKeyOut_; }

    bool capturing() const { return capturing_; }

    Action onBindCode(int code);

    void beginEdit(const std::string& cur) {
        editing_ = true;
        edit_ = cur;
    }

    bool editing() const { return editing_; }

    const std::string& editedName() const { return edit_; }

    void onText(const char* utf8);

    bool lanRouter() const { return lanRouter_; }

    const std::string& lanIp() const { return ip_; }

    bool hostLan() const { return hostLan_; }

    void setHostLan(bool b) { hostLan_ = b; }

    void setLanIp(const std::string& ip) { ip_ = ip; }

    void setNetInfo(const std::string& s) { netInfo_ = s; }

    void setStatus(const std::string& s) { status_ = s; }

    bool editingIp() const { return ipEditing_; }

    int optionIndex() const { return optIdx_; }

    int optionDir() const { return optDirOut_; }

    Action onKey(SDL_Scancode sc);
    void onMove(float px, float py);
    Action onTap(float px, float py);
    void draw(SDL_Renderer* r, int w, int h, float dt, const MenuSettings& s);

private:
    enum Page {
        kMain = 0,
        kOptions = 1,
        kMulti = 2,
        kTeam = 3,
        kModel = 4,
        kMode = 5,
        kPause = 10,
        kMap = 11,
        kHotspot = 12,
        kRouter = 13
    };

    Setting setting_ = Setting::CrossColor;
    int setDir_ = 1, settingDirOut_ = 1;
    bool editing_ = false;
    std::string edit_;
    bool lanRouter_ = false, ipEditing_ = false;
    std::string ip_ = "192.168.43.1", ipEdit_, status_, netInfo_;
    bool hostLan_ = false;
    int mode_ = 0;
    int modeOptions(int* out) const;

    int modeOptCount() const {
        int t[gm::kNumOptions];
        return modeOptions(t);
    }

    int modeNextRow() const { return 5 + modeOptCount(); }

    int optIdx_ = 0, optDir_ = 1, optDirOut_ = 1;

    static constexpr int kOptTabs = 8;

    struct Track {
        float x = 0, w = 0, hit0 = 0, hit1 = 0; // slider track start/usable width, tap area
    };

    std::vector<Track> track_;
    int settingAbs_ = -1, bindIdxOut_ = 0, bindKeyOut_ = 0, capIdx_ = 0, keyScroll_ = 0;
    bool capturing_ = false;
    int optTab_ = 0, optItemCount() const;
    MenuSettings snap_;
    bool haveSnap_ = false;
    void drawOptions(SDL_Renderer* r, int w, int h, int u, const MenuSettings& s);
    Action closeOptions(bool cancel);
    int page_ = kMain, sel_ = 0;
    bool inGame_ = false, pickCt_ = false, appliedCt_ = false;
    int appliedModel_ = 0;
    bool fromPause_ = false, modelDirect_ = false;
    std::vector<std::string> maps_;
    int mapCur_ = 0, mapPick_ = 0;
    std::string dropName_;
    int pauseRows(int* out) const;
    int pauseRowOf(int id) const;
    int pickModel_ = 0;
    SDL_Texture* preview_ = nullptr;
    float t_ = 0;
    SDL_Texture* bg_ = nullptr;

    struct GameItem {
        std::string label;
        int id;
        bool onlyInGame;
    };

    std::vector<GameItem> menu_;
    res::Node layout_[4];
    std::vector<int> mainIds() const;
    std::vector<SDL_FRect> rows_;
    int rowCount() const;
    Action activate(int row, bool tap = false);

    void setSel(int i) {
        sel_ = i;
        if (page_ == kModel && i < 4) {
            pickModel_ = i;
        }
    }

    void back();
};
