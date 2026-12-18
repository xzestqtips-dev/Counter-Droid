#pragma once
#include "net/interp.h"
#include <SDL3/SDL.h>
#include <map>
#include <vector>
#include "platform/input.h"
#include "platform/touch.h"
#include "game/game.h"
#include "game/viewcalc.h"
#include "render/viewmodel.h"
#include "render/brass_view.h"
#include "render/drop_view.h"
#include "render/world_raster.h"
#include "render/decal.h"
#include "render/player_view.h"
#include "render/puff.h"
#include "render/buy_menu.h"
#include "render/vgui_menu.h"
#include "render/main_menu.h"
#include "render/gpu_world.h"
#include "render/damage_indicator.h"
#include "render/kill_feed.h"
#include "render/red_screen.h"
#include "render/game_hud.h"
#include "render/chat.h"
#include "render/crosshair.h"
#include "render/radar.h"
#include "net/net.h"
#include "audio/audio.h"
#include "audio/voice.h"

class Engine {
public:
    bool init(int w, int h, const char* title);
    void event(const SDL_Event& e);
    void frame();
    void shutdown();
    bool wantsQuit = false;

private:
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    gw::GpuWorld gpu_;
    std::vector<gw::MeshItem> meshItems_;
    Input input_;
    TouchControls touch_;
    unsigned killCount_ = 0;
    unsigned dlSeed_ = 0;
    Net net_;
    Chat chat_;
    Game game_;
    MainMenu mainMenu_;
    MenuSettings settings_;
    bool showMenu_ = true, inGame_ = false;
    float menuSpin_ = 0;
    void runMenu(MainMenu::Action a);
    void refreshNative();
    int nativeW_ = 0, nativeH_ = 0, loadResW_ = 0;
    std::vector<int> resList_;

    bool keyIs(SDL_Scancode sc, int bind) const {
        return sc != SDL_SCANCODE_UNKNOWN && int(sc) == settings_.keys[bind];
    }

    // True when this event is the press of the key / mouse button / wheel notch bound to `bind`.
    bool bindHit(const SDL_Event& e, int bind) const {
        const int code = settings_.keys[bind];
        if (code <= 0) {
            return false;
        }
        switch (e.type) {
        case SDL_EVENT_KEY_DOWN: return !e.key.repeat && int(e.key.scancode) == code;
        case SDL_EVENT_MOUSE_BUTTON_DOWN: return ::bind::fromButton(e.button.button) == code;
        case SDL_EVENT_MOUSE_WHEEL: return ::bind::fromWheel(e.wheel) == code;
        default: return false;
        }
    }

    void skyStep(int faces);
    std::string skyName_, skyDir_;
    int skyNext_ = 6;
    void applyLook();
    void applyVideo();
    void loadSettings();
    void saveSettings() const;
    void loadLoadout();
    void saveLoadout() const;
    void drawModelPreview(float dt);
    pv::Actor previewActor_{};
    uint64_t chatTapNs_ = 0;
    wr::Framebuffer previewFb_;
    SDL_Texture* previewTex_ = nullptr;
    float previewT_ = 0;
    void deathCam(wr::Camera& cam);

    int specFpId_ = -1, specFpPrev_ = -1, specShots_ = 0;
    bool specReload_ = false;
    float specMute_ = 0.f;
    int hudWatch_ = -1;
    int specId_ = -1;
    bool specManual_ = false;
    std::string specName_;
    SDL_FRect specBtn_[2] = {}, newRoundBtn_ = {};
    std::vector<const bot::Bot*> specList() const;
    void specCycle(int dir);
    void drawSpectatorUi(int w, int h);
    void buildStandIns();
    void scanMaps();
    std::string assets_, curMap_;
    std::vector<std::string> maps_;
    pv::Actor selfBody_;
    bool selfWasDead_ = false;
    int playerModel_ = 0;
    DamageIndicator pain_;
    KillFeed killFeed_;
    RedScreen red_;
    GameHud hud_;
    std::string notice_;
    float noticeT_ = 0.f;
    bool couldShop_ = false;
    SDL_Texture* scope_[4] = {};
    ui::CrosshairSprite crossSpr_;
    ui::Radar radar_;
    BuyMenu buyMenu_;
    void runBuy(const std::string& cmd);
    void toggleBuy();
    void runVgui(const vgui::Result& r);
    bool mouseCaptured_ = false, menuWasOpen_ = false;
    audio::Audio audio_;
    audio::Voice voice_;
    float duck_ = 1.f;
    void applyVoice();
    void applyVolumes();
    void voiceUpdate(const float ear[3]);
    void drawSpeakers(int w, int h);
    uint32_t sndRng_ = 0xA11D10C5u;
    ViewModel viewModel_;
    DropView dropView_;
    BrassView brassView_;
    wr::Camera worldCam_{};
    bool worldCamOk_ = false;
    // Picture rectangle on screen when the 3D view is letterboxed/pillarboxed (outW_ = 0: full screen).
    int outX_ = 0, outY_ = 0, outW_ = 0, outH_ = 0;
    float vmLight_[3] = {1.f, 1.f, 1.f};
    puff::Sprites puffSpr_;
    pv::PlayerView playerView_;
    std::vector<int> hp_;
    std::vector<pv::Actor> actors_;
    std::vector<pv::Actor> standIns_;

    struct BotAnim {
        pv::Actor a;
        int hp = 100, shots = 0;
        float flinch = 0, shoot = 0;
        bool alive = true;
    };

    std::map<int, BotAnim> botAnim_;
    std::vector<pv::Actor> standInsMaster_;
    unsigned painSeen_ = 0;
    void setStandIns(bool on);
    void collectActors();
    void animateBots(float dt);
    decal::Textures decalTex_;
    wr::Skybox sky_;
    wr::Framebuffer worldFb_;
    SDL_Texture* worldTex_ = nullptr;
    int worldTexW_ = 0, worldTexH_ = 0;
    void drawWorld(int w, int h);
    void netSync(float dt);
    void leaveSession();
    bool wasNet_ = false;
    bool joinPending_ = false, findJoin_ = false;
    bool joinHidden_ = false;
    float joinReadyT_ = 0.f;
    void joinUpdate();
    void joinServer(const std::string& ip, int port);
    bool switchMap(const std::string& name);
    void applyNetCfg(const Net::CfgMsg& m);
    bool hasNetCfg_ = false;
    Net::CfgMsg netCfg_;
    unsigned sentMatch_ = 0;
    bool forceRestart_ = false;

    struct NetActor {
        int actor = 0;
        bool ct = false;
        int model = 0;
        unsigned lastSeq = 0;
        netinterp::Buffer buf;
    };

    std::map<int, NetActor> netActor_;
    void drawTopDown(int w, int h);
    Uint64 last_ = 0;
    viewcalc::ViewCalc viewCalc_; // CS 1.6 view bob + stair smoothing
    double viewClock_ = 0.0;
    float frameDt_ = 0.f;
    double accum_ = 0;
    // The game ticks at a fixed 100 Hz but frames do not line up with it (60 Hz: 1, 2, 1, 2 ticks per frame), so drawing
    // the newest tick state judders. The camera / gun use this copy, blended between the last two ticks by accum_ / kTick.
    PlayerState prevP_, viewP_;
    bool prevPValid_ = false;
    int dmgSum_ = 0;
    float dmgT_ = 0.f;

    void padMenuKey(SDL_Scancode sc);
    SDL_Scancode padHeld_ = SDL_SCANCODE_UNKNOWN;
    float padHeldT_ = 0.f;
    bool padStick_[4] = {};
    float flashT_ = 0.f;
    bool flashHs_ = false;
    float fps_ = 0.f, fpsAcc_ = 0.f;
    int fpsFrames_ = 0;

    static constexpr double kTick = 1.0 / 100.0;
};
