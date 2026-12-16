#pragma once
#include "net/interp.h"
#include <SDL3/SDL.h>
#include <map>
#include <vector>
#include "platform/input.h"
#include "platform/touch.h"
#include "game/game.h"
#include "render/viewmodel.h"
#include "render/brass_view.h"
#include "render/drop_view.h"
#include "render/world_raster.h"
#include "render/decal.h"
#include "render/player_view.h"
#include "render/puff.h"
#include "render/buy_menu.h"
#include "render/main_menu.h"
#include "render/gpu_world.h"
#include "render/damage_indicator.h"
#include "render/red_screen.h"
#include "render/game_hud.h"
#include "render/chat.h"
#include "net/net.h"
#include "audio/audio.h"

class Engine {
public:
    bool init(int w, int h, const char* title);
    void event(const SDL_Event& e);
    void frame();                    // advance fixed ticks + render
    void shutdown();
    bool wantsQuit = false;
private:
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;   // SDL's GL / GLES renderer: 2D (HUD, menus, touch, viewmodel)
    gw::GpuWorld gpu_;                   // GL 3.0 / GLES 3.0 world renderer in the same context; CPU rasteriser if unavailable
    std::vector<gw::MeshItem> meshItems_;
    Input input_;
    TouchControls touch_;
    unsigned killCount_ = 0;           // varies the kill message wording
    unsigned dlSeed_ = 0;              // varies the muzzle dlight radius frame to frame
    Net net_;                          // LAN multiplayer (host / join / find, chat, movement, combat, rounds, drops)
    Chat chat_;                        // Minecraft-style chat (T to open); kill messages land here
    Game game_;
    MainMenu mainMenu_;                  // title screen / pause menu: Multiplayer, New Game, Options, Quit
    MenuSettings settings_;
    bool showMenu_ = true, inGame_ = false;   // the game starts on the main menu; the game world is frozen while it shows
    float menuSpin_ = 0;                 // the map slowly turns behind the menu
    void runMenu(MainMenu::Action a);
    void refreshNative();              // device's native resolution -> resList_ (what Video > Resolution offers); resets a too-big choice to Native
    int nativeW_ = 0, nativeH_ = 0, loadResW_ = 0; std::vector<int> resList_;
    bool keyIs(SDL_Scancode sc, int bind) const { return sc != SDL_SCANCODE_UNKNOWN && int(sc) == settings_.keys[bind]; }   // Options > Keyboard
    void skyStep(int faces);
    std::string skyName_, skyDir_; int skyNext_ = 6;   // skybox faces still to load (6 = none)
    void applyLook();      // Options > Touch: sensitivities, invert, raw input -> Input / SDL
    void applyVideo();                 // window size / fullscreen mode from settings_.res / settings_.fullscreen
    void loadSettings();               // <pref path>/config.cfg: name, crosshair, volumes, video
    void saveSettings() const;
    void loadLoadout();                // <pref path>/loadout.cfg: favorite + last loadout, autobuy on / off
    void saveLoadout() const;
    void drawModelPreview(float dt);     // Player Models page: the selected model, turning, into previewTex_
    pv::Actor previewActor_{};
    uint64_t chatTapNs_ = 0;             // time of the last tap on the chat area (double tap opens the chat)
    wr::Framebuffer previewFb_;
    SDL_Texture* previewTex_ = nullptr;
    float previewT_ = 0;
    void deathCam(wr::Camera& cam);
    // Spectating (while dead): the camera follows a living player you pick (Left / Right, click, or the < > buttons); until you pick one it follows your killer.
    int specFpId_ = -1, specFpPrev_ = -1, specShots_ = 0; bool specReload_ = false; float specMute_ = 0.f; int hudWatch_ = -1;   // first-person view of the player you watch: his actor id, previous frame's id, his shot counter / reload state
    int specId_ = -1; bool specManual_ = false; std::string specName_; SDL_FRect specBtn_[2] = {}, newRoundBtn_ = {};
    std::vector<const bot::Bot*> specList() const;
    void specCycle(int dir);
    void drawSpectatorUi(int w, int h);
    void buildStandIns();                // dummies on the spawn points of the loaded map
    void scanMaps();                     // maps_ = every maps/<name>.glb (+ maps/maps.txt), curMap_ included
    std::string assets_, curMap_;
    std::vector<std::string> maps_;
    pv::Actor selfBody_; bool selfWasDead_ = false;   // your own body: shown as a corpse while you are dead
    int playerModel_ = 0;                // the local player's model: 0..3 T, 4..7 CT (chosen in the Player Models menu)
    DamageIndicator pain_;
    RedScreen red_;                      // red tint that scales with damage taken, drains slowly out of combat
    GameHud hud_;
    SDL_Texture* scope_[4] = {};   // nw, ne, sw, se
    BuyMenu buyMenu_;                    // B / touch "shop" button: CS 1.6 buy menu + money HUD
    void runBuy(const std::string& cmd);
    bool mouseCaptured_ = false, menuWasOpen_ = false;   // relative mouse mode is released while the buy menu is open
    audio::Audio audio_;                 // SDL3 mixer: assets/sound/*.wav (weapons/, player/)
    uint32_t sndRng_ = 0xA11D10C5u;
    ViewModel viewModel_;                // first-person v_*.mdl weapon (assets/models/), no bobbing
    DropView dropView_;                  // weapons lying on the ground (assets/models/w_*.mdl)
    BrassView brassView_;                // ejected shell casings (pshell/rshell/rshell_big/shotgunshell .mdl)
    wr::Camera worldCam_{};              // camera the last world frame was rendered with (casings use the same one)
    bool worldCamOk_ = false;
    float vmLight_[3] = {1.f, 1.f, 1.f};  // smoothed lightmap light under the player, tints the first-person weapon
    puff::Sprites puffSpr_;              // assets/sprites/wall_puff1..4.spr
    pv::PlayerView playerView_;          // assets/models/player/
    std::vector<int> hp_;                // last seen stand-in health per actor (detects damage for flinches)
    std::vector<pv::Actor> actors_;      // everything drawn as a third-person player this frame: stand-ins + bots (rebuilt by collectActors)
    std::vector<pv::Actor> standIns_;    // the old static models on the spawn points (CS16_STANDINS=1); they are the game's killable targets
    struct BotAnim { pv::Actor a; int hp = 100, shots = 0; float flinch = 0, shoot = 0; bool alive = true; };
    std::map<int, BotAnim> botAnim_;     // per bot (by id): own animation clock / state, so bots walk, shoot, flinch and die
    std::vector<pv::Actor> standInsMaster_;
    unsigned painSeen_ = 0;
    void setStandIns(bool on);
    void collectActors();
    void animateBots(float dt);
    decal::Textures decalTex_;           // assets/decals.wad: {shot1..5 bullet holes
    wr::Skybox sky_;                     // assets/sky/des/{ft,bk,lf,rt,up,dn}.png
    wr::Framebuffer worldFb_;            // software-rendered map, upscaled with nearest filtering
    SDL_Texture* worldTex_ = nullptr;
    int worldTexW_ = 0, worldTexH_ = 0;
    void drawWorld(int w, int h);
    void netSync(float dt);
    void leaveSession();                                           // drop the LAN session's actors / state (after a disconnect, or Main Menu)
    bool wasNet_ = false;
    bool joinPending_ = false, findJoin_ = false;   // client: enter the game once the host's rules arrive / connect once the search finds a host
    bool joinHidden_ = false; float joinReadyT_ = 0.f;   // during the join countdown the others do not see you yet
    void joinUpdate();
    void joinServer(const std::string& ip, int port);
    bool switchMap(const std::string& name);                       // load maps/<name>.glb if it is in the list (Change Map, or the host's map in a LAN game)
    void applyNetCfg(const Net::CfgMsg& m);                        // client: the host's rules (and map)
    bool hasNetCfg_ = false; Net::CfgMsg netCfg_; unsigned sentMatch_ = 0; bool forceRestart_ = false;              // LAN: report your movement, create / move / remove the actors of the other players
    struct NetActor { int actor = 0; bool ct = false; int model = 0; unsigned lastSeq = 0; netinterp::Buffer buf; };
    std::map<int, NetActor> netActor_;   // net player id -> Game actor id
    void drawTopDown(int w, int h);
    Uint64 last_ = 0;
    double accum_ = 0;
    int dmgSum_ = 0; float dmgT_ = 0.f;   // damage dealt: running total shown under the crosshair, seconds left until it vanishes
    // Gamepad -> menus: while the main / pause / buy menu is up the pad's buttons and left stick become key presses for it (see Engine::event).
    void padMenuKey(SDL_Scancode sc);                     // press + release of a synthetic key through event()
    SDL_Scancode padHeld_ = SDL_SCANCODE_UNKNOWN; float padHeldT_ = 0.f; bool padStick_[4] = {};   // held D-pad / stick direction (auto-repeat), stick up/down/left/right latches
    float flashT_ = 0.f; bool flashHs_ = false;           // Options > Flash on kill: seconds left of the screen flash, red for a headshot
    float fps_ = 0.f, fpsAcc_ = 0.f; int fpsFrames_ = 0; // Options > FPS counter

    static constexpr double kTick = 1.0 / 100.0;   // GoldSrc-style 100 Hz sim
};
