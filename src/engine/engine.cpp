#include "render/vgui_menu.h"
#include "stb_image.h"
#include "platform/gamefs.h"
#include "engine/engine.h"
#include "game/killmsg.h"
#include "net/net.h"
#include "render/crosshair.h"
#include "render/scoreboard.h"
#include "render/retro_ui.h"
#include "audio/weapon_sounds.h"
static void loadMenuTheme(const std::string& assets);
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <cstdio>
#include <string>
#include "render/viewmodel_math.h"
static gm::Config netCfgToConfig(const Net::CfgMsg& m);

static constexpr float kKillFlashHold = 0.25f, kKillFlashFade = 0.2f,
                       kKillFlashTime = kKillFlashHold + kKillFlashFade, kKillFlashAlpha = 128.f;
static constexpr float kDmgShowTime = 1.2f;

bool Engine::init(int w, int h, const char* title) {

    bool simulate = std::getenv("CS16_TOUCH") != nullptr;
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, simulate ? "1" : "0");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return false;
    }

    const char* cpuEnv = std::getenv("CS16_CPU");
    const bool forceCpu = cpuEnv && *cpuEnv && *cpuEnv != '0';
#ifdef __ANDROID__
    const char* glDriver = "opengles2";
#else
    const char* glDriver = "opengl";
#endif
    if (!forceCpu) {
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, glDriver);
    }
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
#ifdef __ANDROID__
    const SDL_WindowFlags winFlags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_FULLSCREEN;
#else
    const SDL_WindowFlags winFlags = SDL_WINDOW_RESIZABLE;
#endif
    if (!SDL_CreateWindowAndRenderer(title, w, h, winFlags, &window_, &renderer_)) {
        SDL_Log("Window/renderer (%s) failed: %s - retrying with SDL's default renderer",
                forceCpu ? "default" : glDriver, SDL_GetError());
        SDL_ResetHint(SDL_HINT_RENDER_DRIVER);
        if (!SDL_CreateWindowAndRenderer(title, w, h, winFlags, &window_, &renderer_)) {
            SDL_Log("Window failed: %s", SDL_GetError());
            return false;
        }
    }

    {
        const char* vs = std::getenv("CS16_VSYNC");
        SDL_SetRenderVSync(renderer_, (vs && *vs == '0') ? 0 : 1);
    }
    {
        const char* rn = SDL_GetRendererName(renderer_);
        const bool glBackend =
            rn && (std::string(rn) == "opengl" || std::string(rn) == "opengles2");
        char why[256] = "CS16_CPU set";
        if (!forceCpu && !glBackend) {
            std::snprintf(why, sizeof why, "SDL renderer is '%s', not GL", rn ? rn : "?");
        }
        if (!forceCpu && glBackend && gpu_.init(why, sizeof why)) {
            SDL_Log("world renderer: GPU (%s, %s)", rn, (const char*)gl::GetString(gl::VERSION));
        } else {
            SDL_Log("world renderer: CPU rasteriser (%s)", why);
        }
    }
    int nTouch = 0;
    SDL_TouchID* devs = SDL_GetTouchDevices(&nTouch);
    SDL_free(devs);
#ifdef __ANDROID__
    touch_.enabled = true;
    const std::string assets = "cstrike/";
#else
    touch_.enabled = simulate || nTouch > 0;
    const char* base = SDL_GetBasePath();
    const std::string assets = std::string(base ? base : "") + "assets/cstrike/";
#endif
    gfs::init(assets);
    if (touch_.enabled) {
        touch_.loadLayoutFile(assets + "touch/touch_presets/my_touch.cfg");
        touch_.loadTextures(renderer_, assets + "touch/touch_custom/");
        touch_.loadWeaponIcons(renderer_, assets + "touch/weapon_icons/");
    } else {
        SDL_SetWindowRelativeMouseMode(window_, true);
        mouseCaptured_ = true;
    }
    if (!crossSpr_.load(renderer_, assets)) {
        SDL_Log("crosshair: sprites/crosshairs.spr not found, using the drawn crosshair");
    }
    radar_.init(renderer_, assets);
    buyMenu_.init(renderer_, assets);
    vgui::init(renderer_, assets);
    pain_.init(renderer_, assets);
    killFeed_.init(renderer_, assets);
    red_.init(renderer_);
    hud_.init(renderer_, assets);
    {
        const char* q[4] = {"nw", "ne", "sw", "se"};
        for (int i = 0; i < 4; ++i) {
            size_t n = 0;
            void* d = gfs::load((assets + "scope/" + q[i] + ".png").c_str(), &n);
            if (!d) {
                continue;
            }
            int tw, th, ch;
            unsigned char* px =
                stbi_load_from_memory((const unsigned char*)d, int(n), &tw, &th, &ch, 4);
            SDL_free(d);
            if (!px) {
                continue;
            }
            scope_[i] = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32,
                                          SDL_TEXTUREACCESS_STATIC, tw, th);
            if (scope_[i]) {
                SDL_UpdateTexture(scope_[i], nullptr, px, tw * 4);
                SDL_SetTextureBlendMode(scope_[i], SDL_BLENDMODE_BLEND);
            }
            stbi_image_free(px);
        }
    }

    loadMenuTheme(assets);
    assets_ = assets;
    curMap_ = std::getenv("CS16_MAP") ? std::getenv("CS16_MAP") : "de_dust2";
    game_.init(assets, std::getenv("CS16_MAP") ? std::getenv("CS16_MAP") : "de_dust2", false);
    scanMaps();
    mainMenu_.setMaps(maps_, curMap_);
    {
        std::vector<std::pair<std::string, std::string>> modes;
        for (int i = 0; i < gm::kNumModes; ++i) {
            modes.emplace_back(gm::name(gm::modeFromIndex(i)), std::to_string(i));
        }
        vgui::setLists(maps_, modes);
        vgui::setCvarGet([this](const std::string& n) { return menuCvar(n); });
    }
    if (renderer_) {
        mainMenu_.loadBackground(renderer_, assets);
    }
    mainMenu_.loadResources(assets);
    if (audio_.init(assets)) {
        audio_.precacheDirLater("weapons/");
        audio_.precacheDirLater("player/");
        applyVolumes();
    }
    {
        const char* senv = std::getenv("CS16_SKY");
        skyName_ = senv ? senv : "des";
        skyDir_ = assets;
        skyNext_ = skyName_.empty() ? 6 : 0;
    }
    {
        size_t n = 0;
        void* data = gfs::load((assets + "decals.wad").c_str(), &n);
        if (!data) {
            SDL_Log("decals: %sdecals.wad not found, no bullet holes", assets.c_str());
        } else {
            std::vector<uint8_t> bytes((const uint8_t*)data, (const uint8_t*)data + n);
            SDL_free(data);
            std::string err;
            if (!decalTex_.loadWad(std::move(bytes), &err)) {
                SDL_Log("decals: %s", err.c_str());
            }
        }
    }
    for (int i = 0; i < puff::kVariants; ++i) {
        std::string err;
        if (!puffSpr_.s[i].load(assets + "sprites/" + puff::kFiles[i] + ".spr", &err)) {
            SDL_Log("puff: %s", err.c_str());
        }
    }
    playerView_.load(assets + "models/player/", mdl::defaultFileReader());
    buildStandIns();
    setStandIns(true);
    if (const char* md = std::getenv("CS16_MODE")) {
        const char c0 = char(std::tolower(md[0]));
        settings_.mode = c0 == 'd' ? 1 : c0 == 't' ? 2 : c0 == 'l' ? 3 : c0 == 'v' ? 4 : 0;
    }
    if (const char* np = std::getenv("CS16_PLAYERS")) {
        const int n = std::atoi(np);
        if (n > 0) {
            settings_.perTeam = std::clamp(n, 1, gm::kMaxPerTeam);
            settings_.dmPlayers = std::clamp(n, 2, gm::kMaxDmPlayers);
        }
    }
    if (const char* sk = std::getenv("CS16_BOT_SKILL")) {
        const int s = bot::parseSkill(sk);
        if (s >= 0) {
            settings_.botSkill = s;
        }
    }
    loadSettings();
    loadLoadout();
    refreshNative();
    applyVideo();
    applyLook();
    applyVoice();
    game_.setPlayerName(settings_.name);
    gpu_.setSky(&sky_);
    gpu_.setDecalTextures(&decalTex_);
    gpu_.setPuffSprites(&puffSpr_);
    viewModel_.init(renderer_, assets + "models/");
    viewModel_.setGpu(&gpu_);
    brassView_.init(renderer_, assets + "models/");
    dropView_.init(renderer_, assets + "models/");
    viewModel_.setWeapon(game_.arsenal().current());
    last_ = SDL_GetPerformanceCounter();
    return true;
}

void Engine::skyStep(int faces) {
    static const char* faceName[6] = {"ft", "bk", "lf", "rt", "up", "dn"};
    while (faces-- > 0 && skyNext_ < 6) {
        const int i = skyNext_++;
        size_t n = 0;
        // CS 1.6 layout first: gfx/env/<name><face>.png (desft.png, desbk.png ...). The old
        // sky/<name>/<face>.png location still works.
        void* data =
            gfs::load((skyDir_ + "gfx/env/" + skyName_ + faceName[i] + ".png").c_str(), &n);
        if (!data) {
            data =
                gfs::load((skyDir_ + "sky/" + skyName_ + "/" + faceName[i] + ".png").c_str(), &n);
        }
        if (!data) {
            SDL_Log("sky: missing gfx/env/%s%s.png", skyName_.c_str(), faceName[i]);
            skyNext_ = 6;
        } else {
            const bool ok = sky_.setFace(wr::Skybox::Face(i), (const uint8_t*)data, int(n));
            SDL_free(data);
            if (!ok) {
                SDL_Log("sky: bad %s/%s.png", skyName_.c_str(), faceName[i]);
                skyNext_ = 6;
            }
        }
        if (skyNext_ >= 6) {
            sky_.finish();
            gpu_.setSky(&sky_);
        }
    }
}

void Engine::runBuy(const std::string& cmd) {
    if (cmd.empty()) {
        return;
    }
    const unsigned serial = game_.buySerial();
    game_.onCommand(cmd);
    if (game_.takeLoadoutDirty()) {
        saveLoadout();
    }
    if (cmd == "savebuy") {
        buyMenu_.setToast("FAVORITE SAVED", true);
        return;
    }
    if (cmd == "autobuy_toggle") {
        buyMenu_.setToast(game_.autoBuyEnabled() ? "AUTOBUY: ON" : "AUTOBUY: OFF", true);
        return;
    }
    if (game_.buySerial() == serial) {
        return;
    }
    const eco::Result r = game_.lastBuyResult();
    if (r == eco::Result::Ok) {
        buyMenu_.close();
        vgui::close(); // the real CS buy menu closes after a purchase too
        buyMenu_.setToast("PURCHASED", true);
        if (cmd == "primammo" || cmd == "secammo" || cmd == "buyammo1" || cmd == "buyammo2") {
            notice_ = (cmd == "primammo" || cmd == "buyammo1") ? "PRIMARY AMMO BOUGHT"
                                                               : "SECONDARY AMMO BOUGHT";
            noticeT_ = 2.f;
        }
    } else {
        buyMenu_.setToast(eco::message(r), false);
        if (!buyMenu_.isOpen()) {
            notice_ = eco::message(r);
            noticeT_ = 3.f;
        }
    }
}

void Engine::toggleBuy() {
    if (vgui::isOpen()) {
        vgui::close();
        return;
    }
    int w, h;
    SDL_GetCurrentRenderOutputSize(renderer_, &w, &h);
    if (!buyMenu_.isOpen() && vgui::openBuy(game_, w, h)) {
        return;
    }
    loadMenuTheme(assets_);
    buyMenu_.toggle();
}

void Engine::runVgui(const vgui::Result& r) {
    if (!r.buy.empty()) {
        runBuy(r.buy);
    }
    if (r.team == 1 || r.team == 2 || r.team == 5) {
        settings_.ct = r.team == 5 ? SDL_rand(2) != 0 : r.team == 2;
        game_.switchTeam(settings_.ct);
    }
    if (r.model >= 1 && r.model <= 4) {
        settings_.model = r.model - 1;
    } else if (r.model == 6) { // auto select
        settings_.model = SDL_rand(4);
    }
    if (r.team || r.model) {
        playerModel_ = (settings_.ct ? 4 : 0) + settings_.model;
        game_.setPlayerModel(playerModel_);
        net_.setLocal(settings_.ct, playerModel_);
    }
}

namespace {
std::string fmtNum(float v) {
    char b[32];
    SDL_snprintf(b, sizeof b, "%g", double(v));
    return b;
}

// cs_ui offers five crosshair colors; the engine has seven. Nearest match both ways.
constexpr const char* kDlgColors[5] = {"50 250 50", "250 50 50", "50 50 250", "250 250 50",
                                       "50 250 250"};
constexpr int kDlgToEngine[5] = {0, 1, 2, 3, 4};

int nearestColor(int r, int g, int b, const int* rgbSrc, int n, int stride) {
    int best = 0, bd = 1 << 30;
    for (int i = 0; i < n; ++i) {
        const int dr = r - rgbSrc[i * stride], dg = g - rgbSrc[i * stride + 1],
                  db = b - rgbSrc[i * stride + 2], d = dr * dr + dg * dg + db * db;
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return best;
}
} // namespace

// Current value of a console variable used by the real Options / Create Server dialogs.
std::string Engine::menuCvar(const std::string& n) const {
    const MenuSettings& s = settings_;
    if (n == "sensitivity") return fmtNum(float(s.mouseSens + 1) * 20.f / float(ui::kNumSens));
    if (n == "m_pitch") return s.invertY ? "-0.022" : "0.022";
    if (n == "m_rawinput") return s.rawInput ? "1" : "0";
    if (n == "volume") return fmtNum(float(s.volMaster) / float(ui::kMaxVolume));
    if (n == "brightness") return fmtNum(ui::levelValue(s.bright));
    if (n == "gamma") return fmtNum(1.8f + 1.2f * float(s.gamma) / float(ui::kLevels - 1));
    if (n == "voice_enable") return s.voiceEnable ? "1" : "0";
    if (n == "voice_scale") return fmtNum(float(s.volVoice) / float(ui::kMaxVolume));
    if (n == "voice_micvolume") return fmtNum(float(s.micVol) / float(ui::kMaxVolume));
    if (n == "cl_crosshair_size") {
        if (s.crossAuto) return "auto";
        return s.crossSize <= 1 ? "small" : s.crossSize == 2 ? "medium" : "large";
    }
    if (n == "cl_crosshair_color") {
        const ui::CrossColor& c = ui::kCrossColors[std::clamp(s.crossColor, 0, ui::kNumCrossColors - 1)];
        int src[15];
        for (int i = 0; i < 5; ++i) {
            const ui::CrossColor& d = ui::kCrossColors[kDlgToEngine[i]];
            src[i * 3] = d.r, src[i * 3 + 1] = d.g, src[i * 3 + 2] = d.b;
        }
        return kDlgColors[nearestColor(c.r, c.g, c.b, src, 5, 3)];
    }
    if (n == "cl_crosshair_translucent") return s.crossTranslucent ? "1" : "0";
    if (n == "cl_dynamiccrosshair") return s.crossDynamic ? "1" : "0";
    if (n == "hostname") return s.name + "'s server";
    if (n == "map") return curMap_;
    if (n == "gamemode") return std::to_string(s.mode);
    if (n == "maxplayers") {
        return std::to_string(gm::teamSized(gm::modeFromIndex(s.mode)) ? 2 * s.perTeam : s.dmPlayers);
    }
    if (n == "bot_difficulty") return s.botSkill <= 1 ? "0" : s.botSkill == 2 ? "1" : s.botSkill <= 4 ? "2" : "3";
    return "";
}

// Options "OK" / "Apply": only the cvars that changed are sent.
void Engine::applyMenuCvars(const CvarList& values) {
    MenuSettings& s = settings_;
    for (const auto& [k, v] : values) {
        const float f = float(SDL_atof(v.c_str()));
        const bool on = v == "1";
        if (k == "sensitivity") {
            s.mouseSens = s.touchSens =
                std::clamp(int(SDL_roundf(f * float(ui::kNumSens) / 20.f)) - 1, 0, ui::kNumSens - 1);
        } else if (k == "m_pitch") {
            s.invertY = f < 0.f;
        } else if (k == "m_rawinput") {
            s.rawInput = on;
        } else if (k == "volume") {
            s.volMaster = std::clamp(int(SDL_roundf(f * ui::kMaxVolume)), 0, ui::kMaxVolume);
        } else if (k == "brightness") {
            s.bright = std::clamp(int(SDL_roundf((f - 0.6f) / 0.1f)), 0, ui::kLevels - 1);
        } else if (k == "gamma") {
            s.gamma = std::clamp(int(SDL_roundf((f - 1.8f) / 1.2f * float(ui::kLevels - 1))), 0,
                                 ui::kLevels - 1);
        } else if (k == "voice_enable") {
            s.voiceEnable = on;
        } else if (k == "voice_scale") {
            s.volVoice = std::clamp(int(SDL_roundf(f * ui::kMaxVolume)), 0, ui::kMaxVolume);
        } else if (k == "voice_micvolume") {
            s.micVol = std::clamp(int(SDL_roundf(f * ui::kMaxVolume)), 0, ui::kMaxVolume);
        } else if (k == "cl_crosshair_size") {
            s.crossAuto = v == "auto";
            if (!s.crossAuto) {
                s.crossSize = v == "small" ? 1 : v == "medium" ? 2 : 3;
            }
        } else if (k == "cl_crosshair_color") {
            int r = 50, g = 250, b = 50;
            SDL_sscanf(v.c_str(), "%d %d %d", &r, &g, &b);
            int src[3 * ui::kNumCrossColors];
            for (int i = 0; i < ui::kNumCrossColors; ++i) {
                src[i * 3] = ui::kCrossColors[i].r, src[i * 3 + 1] = ui::kCrossColors[i].g,
                src[i * 3 + 2] = ui::kCrossColors[i].b;
            }
            s.crossColor = nearestColor(r, g, b, src, ui::kNumCrossColors, 3);
        } else if (k == "cl_crosshair_translucent") {
            s.crossTranslucent = on;
        } else if (k == "cl_dynamiccrosshair") {
            s.crossDynamic = on;
        }
        // m_filter, hisound, r_detailtextures, cl_himodels and gl_vsync have no engine equivalent.
    }
    applyLook();
    applyVoice();
    saveSettings();
}

// Create Server "Start".
void Engine::startFromDialog(const CvarList& values) {
    MenuSettings& s = settings_;
    std::string map;
    int maxPlayers = 0;
    for (const auto& [k, v] : values) {
        if (k == "map") {
            map = v;
        } else if (k == "gamemode") {
            s.mode = std::clamp(SDL_atoi(v.c_str()), 0, gm::kNumModes - 1);
        } else if (k == "maxplayers") {
            maxPlayers = SDL_atoi(v.c_str());
        } else if (k == "bot_difficulty") {
            static const int kSkill[4] = {1, 2, 4, 5}; // Easy, Medium, Hard, Expert
            s.botSkill = kSkill[std::clamp(SDL_atoi(v.c_str()), 0, 3)];
        }
        // hostname, sv_password and the other bot_* cvars have no engine equivalent yet.
    }
    if (maxPlayers > 0) {
        if (gm::teamSized(gm::modeFromIndex(s.mode))) {
            s.perTeam = std::clamp(maxPlayers / 2, 1, gm::kMaxPerTeam);
        } else {
            s.dmPlayers = std::clamp(maxPlayers, 2, gm::kMaxDmPlayers);
        }
    }
    if (map == "random" && !maps_.empty()) {
        map = maps_[size_t(SDL_rand(int(maps_.size())))];
    }
    if (!map.empty() && map != curMap_) {
        switchMap(map);
        net_.setMap(curMap_);
    }
    mainMenu_.setHostLan(!inGame_); // Create Server opens a LAN game, like the original listen server
    forceRestart_ = true;
    runMenu(MainMenu::Action::NewGame);
}


// Buttons of the real GameMenu.res page -> the same actions the built-in menu runs.
void Engine::runMainCmd(const std::string& cmd) {
    using A = MainMenu::Action;
    if (cmd == "resumegame") {
        runMenu(A::Resume);
    } else if (cmd == "disconnect") {
        runMenu(A::MainMenu);
    } else if (cmd == "engine jointeam") {
        runMenu(A::VguiTeam);
    } else if (cmd == "engine joinclass") {
        int w, h;
        SDL_GetCurrentRenderOutputSize(renderer_, &w, &h);
        if (vgui::openClass(settings_.ct, w, h)) {
            showMenu_ = false;
        } else {
            runMenu(A::VguiTeam);
        }
    } else if (cmd == "engine drop") {
        if (!game_.droppableName().empty()) {
            runMenu(A::Drop);
        }
    } else if (cmd == "engine restart") {
        runMenu(A::NewGame);
    } else if (cmd == "engine changemap") {
        mainMenu_.openMaps();
    } else if (cmd == "quit") {
        runMenu(A::Quit);
    } else if (cmd == "openserverbrowser") {
        loadMenuTheme(assets_);
        mainMenu_.openMulti();
    }
}

void Engine::runMenu(MainMenu::Action a) {
    using A = MainMenu::Action;
    switch (a) {
    case A::Quit: wantsQuit = true; break;
    case A::Resume: showMenu_ = false; break;
    case A::Drop:
        game_.onCommand("drop");
        showMenu_ = false;
        break;
    case A::MainMenu: {
        const bool wasHost = net_.mode() == Net::Mode::Host, wasNet = net_.active();
        if (wasNet) {
            net_.stop();
            leaveSession();
        }
        inGame_ = false;
        botAnim_.clear();
        selfWasDead_ = false;
        setStandIns(true);
        mainMenu_.setInGame(false);
        mainMenu_.show(settings_.ct, settings_.model);
        if (wasNet) {
            mainMenu_.setStatus(wasHost ? "Server stopped" : "Left the game");
        }
    } break;
    case A::ChangeMap: {
        if (net_.mode() == Net::Mode::Client) {
            mainMenu_.setStatus("Only the host can change the map");
            break;
        }
        const int mi = mainMenu_.pickedMap();
        if (mi >= 0 && mi < int(maps_.size()) && maps_[size_t(mi)] != curMap_) {
            switchMap(maps_[size_t(mi)]);
            net_.setMap(curMap_);
        }
        forceRestart_ = true;
    }
        [[fallthrough]];
    case A::NewGame: {
        skyStep(6);
        chat_.clear();
        chat_.closeBox();
        settings_.ct = mainMenu_.pickedCt();
        settings_.model = mainMenu_.pickedModel();
        playerModel_ = (settings_.ct ? 4 : 0) + settings_.model;
        game_.setPlayerModel(playerModel_);
        net_.setLocal(settings_.ct, playerModel_);
        if (!inGame_ && mainMenu_.hostLan() && net_.mode() == Net::Mode::Off) {
            std::string herr;
            if (!net_.host(settings_.name, curMap_, herr)) {
                mainMenu_.setStatus("Could not host: " + herr);
                SDL_Log("host: %s", herr.c_str());
            }
        }
        const bool restart = forceRestart_ || !inGame_ || !net_.connected();
        forceRestart_ = false;
        if (!restart) {
            game_.switchTeam(settings_.ct);
            buyMenu_.close();
            showMenu_ = false;
            accum_ = 0;
            last_ = SDL_GetPerformanceCounter();
            break;
        }
        if (net_.mode() == Net::Mode::Client && hasNetCfg_ && std::string(netCfg_.map) != curMap_) {
            switchMap(netCfg_.map);
        }
        setStandIns(false);
        botAnim_.clear();
        game_.spectateFor(0.f);
        joinHidden_ = false;
        game_.setNoBots(net_.active());
        game_.setNetRole(net_.mode() == Net::Mode::Host     ? 1
                         : net_.mode() == Net::Mode::Client ? 2
                                                            : 0);
        {
            gm::Config c;
            c.mode = gm::modeFromIndex(settings_.mode);
            c.perTeam = settings_.perTeam;
            c.dmPlayers = settings_.dmPlayers;
            gm::applyOptions(c, settings_.opt);
            if (net_.mode() == Net::Mode::Client && hasNetCfg_) {
                c = netCfgToConfig(netCfg_);
            }
            game_.startMatch(c, settings_.ct, settings_.botSkill);
        }
        {
            float y;
            if (game_.takeSpawnYaw(y)) {
                input_.setAngles(y, 0);
            }
        }
        buyMenu_.close();
        inGame_ = true;
        showMenu_ = false;
        accum_ = 0;
        last_ = SDL_GetPerformanceCounter();
        if (net_.mode() == Net::Mode::Client) {
            game_.spectateFor(5.f);
            joinHidden_ = true;
            joinReadyT_ = 0.f;
            net_.setReady(false);
        } else {
            net_.setReady(true);
        }
        break;
    }
    case A::OptionsApply: break;
    case A::OptionsCancel: {
        const MenuSettings& before = mainMenu_.snapshot();
        const bool fsChanged = before.fullscreen != settings_.fullscreen ||
                               before.res != settings_.res || before.aspect != settings_.aspect ||
                               before.stretch != settings_.stretch;
        settings_.crossColor = before.crossColor;
        settings_.crossSize = before.crossSize;
        settings_.crossDynamic = before.crossDynamic;
        settings_.crossTranslucent = before.crossTranslucent;
        settings_.crossAuto = before.crossAuto;
        settings_.crossObserver = before.crossObserver;
        settings_.radar = before.radar;
        settings_.fov = before.fov;
        settings_.name = before.name;
        game_.setPlayerName(settings_.name);
        settings_.volMaster = before.volMaster;
        settings_.volFx = before.volFx;
        settings_.volMusic = before.volMusic;
        settings_.voiceEnable = before.voiceEnable;
        settings_.voicePtt = before.voicePtt;
        settings_.micBoost = before.micBoost;
        settings_.volVoice = before.volVoice;
        settings_.micVol = before.micVol;
        settings_.micSens = before.micSens;
        settings_.overdrive = before.overdrive;
        settings_.ct = before.ct;
        settings_.killScope = before.killScope;
        settings_.botSkill = before.botSkill;
        settings_.killFlash = before.killFlash;
        settings_.showFps = before.showFps;
        settings_.leftHand = before.leftHand;
        settings_.fullscreen = before.fullscreen;
        settings_.res = before.res;
        settings_.aspect = before.aspect;
        settings_.stretch = before.stretch;
        settings_.gamma = before.gamma;
        settings_.bright = before.bright;
        for (int j = 0; j < ui::kNumBinds; ++j) {
            settings_.keys[j] = before.keys[j];
        }
        settings_.touchSens = before.touchSens;
        settings_.mouseSens = before.mouseSens;
        settings_.invertY = before.invertY;
        settings_.rawInput = before.rawInput;
        applyLook();
        if (fsChanged) {
            applyVideo();
        }
        break;
    }
    case A::TestMic: voice_.setTest(!voice_.testing()); break;
    case A::VguiTeam: {
        int w, h;
        SDL_GetCurrentRenderOutputSize(renderer_, &w, &h);
        if (vgui::openTeam(w, h)) {
            showMenu_ = false;
        } else {
            mainMenu_.showTeamPage();
        }
    } break;
    case A::ToggleTeam: settings_.ct = !settings_.ct; break;
    case A::ToggleFullscreen:
        settings_.fullscreen = !settings_.fullscreen;
        applyVideo();
        break;
    case A::EditName:
        mainMenu_.beginEdit(settings_.name);
        SDL_StartTextInput(window_);
        break;
    case A::NameDone:
        settings_.name = ui::sanitizeName(mainMenu_.editedName());
        game_.setPlayerName(settings_.name);
        SDL_StopTextInput(window_);
        break;
    case A::NameCancel: SDL_StopTextInput(window_); break;
    case A::EditIp: SDL_StartTextInput(window_); break;
    case A::IpDone:
    case A::IpCancel: SDL_StopTextInput(window_); break;
    case A::MultiCreate:
        findJoin_ = joinPending_ = false;
        if (net_.mode() == Net::Mode::Host) {
            net_.stop();
            mainMenu_.setStatus("Server stopped");
            break;
        }
        net_.setLocal(settings_.ct, (settings_.ct ? 4 : 0) + settings_.model);
        {
            std::string err;
            if (!net_.host(settings_.name, curMap_, err)) {
                mainMenu_.setStatus("Could not host: " + err);
                break;
            }
            mainMenu_.setStatus("Server open, waiting for players");
            forceRestart_ = true;
            runMenu(A::NewGame);
        }
        break;
    case A::MultiFind: net_.scan(); break;
    case A::MultiConnect: {
        if (net_.mode() == Net::Mode::Client) {
            net_.stop();
            joinPending_ = false;
            mainMenu_.setStatus("Disconnected");
            break;
        }
        if (findJoin_) {
            net_.stop();
            findJoin_ = false;
            mainMenu_.setStatus("Cancelled");
            break;
        }
        std::string ip = mainMenu_.lanIp();
        int port = Net::kGamePort;
        const bool typed = !mainMenu_.lanRouter() && ip != "192.168.43.1";
        if (typed) {
            if (const size_t colon = ip.rfind(':'); colon != std::string::npos) {
                const int p = std::atoi(ip.c_str() + colon + 1);
                if (p > 0 && p < 65536) {
                    port = p;
                    ip.resize(colon);
                }
            }
            joinServer(ip, port);
        } else if (mainMenu_.lanRouter() && !net_.found().empty()) {
            joinServer(net_.found()[0].ip, net_.found()[0].port);
        } else {
            net_.stop();
            net_.scan();
            findJoin_ = true;
        }
        break;
    }
    case A::CycleSetting: {
        const int d = mainMenu_.settingDir();
        auto step = [d](int v, int n) { return (v + d + n) % n; };
        // Volume-style sliders: a tap sets the value, the arrow keys wrap around.
        auto slide = [&](int v) {
            const int a = mainMenu_.settingAbs();
            return a >= 0 ? std::clamp(a, 0, ui::kMaxVolume) : step(v, ui::kMaxVolume + 1);
        };
        switch (mainMenu_.setting()) {
        case MainMenu::Setting::CrossColor:
            settings_.crossColor = step(settings_.crossColor, ui::kNumCrossColors);
            break;
        case MainMenu::Setting::Fov: settings_.fov = step(settings_.fov, ui::kNumFovs); break;
        case MainMenu::Setting::CrossSize:
            settings_.crossSize = step(settings_.crossSize, ui::kNumCrossSizes);
            break;
        case MainMenu::Setting::VolMaster: settings_.volMaster = slide(settings_.volMaster); break;
        case MainMenu::Setting::VolFx: settings_.volFx = slide(settings_.volFx); break;
        case MainMenu::Setting::VolMusic: settings_.volMusic = slide(settings_.volMusic); break;
        case MainMenu::Setting::VolVoice: settings_.volVoice = slide(settings_.volVoice); break;
        case MainMenu::Setting::MicVol: settings_.micVol = slide(settings_.micVol); break;
        case MainMenu::Setting::MicSens: settings_.micSens = slide(settings_.micSens); break;
        case MainMenu::Setting::Overdrive: settings_.overdrive = slide(settings_.overdrive); break;
        case MainMenu::Setting::VoiceEnable: settings_.voiceEnable = !settings_.voiceEnable; break;
        case MainMenu::Setting::MicBoost: settings_.micBoost = !settings_.micBoost; break;
        case MainMenu::Setting::VoicePtt: settings_.voicePtt = !settings_.voicePtt; break;
        case MainMenu::Setting::Resolution: {
            refreshNative();
            int pos = 0;
            for (size_t i = 0; i < resList_.size(); ++i) {
                if (resList_[i] == settings_.res) {
                    pos = int(i);
                }
            }
            const int n = int(resList_.size());
            settings_.res = resList_[size_t((pos + d + n) % n)];
            applyVideo();
            break;
        }
        case MainMenu::Setting::Aspect: settings_.aspect ^= 1; break;
        case MainMenu::Setting::Stretch: settings_.stretch ^= 1; break;
        case MainMenu::Setting::TouchSens:
            settings_.touchSens = step(settings_.touchSens, ui::kNumSens);
            applyLook();
            break;
        case MainMenu::Setting::MouseSens:
            settings_.mouseSens = step(settings_.mouseSens, ui::kNumSens);
            applyLook();
            break;
        case MainMenu::Setting::InvertY:
            settings_.invertY = !settings_.invertY;
            applyLook();
            break;
        case MainMenu::Setting::RawInput:
            settings_.rawInput = !settings_.rawInput;
            applyLook();
            break;
        case MainMenu::Setting::BotSkill:
            settings_.botSkill = ui::stepDifficulty(settings_.botSkill, d);
            break;
        case MainMenu::Setting::Gamma:
        case MainMenu::Setting::Brightness: {
            int& v = mainMenu_.setting() == MainMenu::Setting::Gamma ? settings_.gamma
                                                                     : settings_.bright;
            v = std::clamp(mainMenu_.settingAbs() >= 0 ? mainMenu_.settingAbs() : v + d, 0,
                           ui::kLevels - 1);
            applyLook();
            break;
        }
        }
        break;
    }
    case A::BindKey: {
        const int i = std::clamp(mainMenu_.bindIndex(), 0, ui::kNumBinds - 1),
                  sc = mainMenu_.bindScancode();
        for (int j = 0; j < ui::kNumBinds; ++j) {
            if (j != i && settings_.keys[j] == sc) {
                settings_.keys[j] = 0;
            }
        }
        settings_.keys[i] = sc;
        applyLook();
        break;
    }
    case A::BindDefaults: {
        const MenuSettings def;
        for (int j = 0; j < ui::kNumBinds; ++j) {
            settings_.keys[j] = def.keys[j];
        }
        applyLook();
        break;
    }
    case A::ToggleKillFlash: settings_.killFlash = !settings_.killFlash; break;
    case A::ToggleFps: settings_.showFps = !settings_.showFps; break;
    case A::ToggleLeftHand: settings_.leftHand = !settings_.leftHand; break;
    case A::ToggleDebug: settings_.killScope ^= 1; break;
    case A::CycleMode: settings_.mode = (settings_.mode + 1) % gm::kNumModes; break;
    case A::CycleSize:
        if (gm::teamSized(gm::modeFromIndex(settings_.mode))) {
            settings_.perTeam = settings_.perTeam % gm::kMaxPerTeam + 1;
        } else {
            settings_.dmPlayers =
                settings_.dmPlayers >= gm::kMaxDmPlayers ? 2 : settings_.dmPlayers + 1;
        }
        break;
    case A::CycleOption: {
        const int i = std::clamp(mainMenu_.optionIndex(), 0, gm::kNumOptions - 1),
                  n = gm::optionCount(i);
        settings_.opt[i] = (settings_.opt[i] + mainMenu_.optionDir() + n) % n;
        break;
    }
    case A::None: break;
    }
    if (a != A::None) {
        applyVoice();
        saveSettings();
    }
}

void Engine::refreshNative() {
    int nw = 0, nh = 0;
    if (window_) {
        SDL_DisplayID did = SDL_GetDisplayForWindow(window_);
        if (!did) {
            did = SDL_GetPrimaryDisplay();
        }
        if (const SDL_DisplayMode* dm = SDL_GetDesktopDisplayMode(did)) {
            nw = std::max(dm->w, dm->h);
            nh = std::min(dm->w, dm->h);
        }
        if (nw <= 0) {
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(window_, &pw, &ph);
            nw = std::max(pw, ph);
            nh = std::min(pw, ph);
        }
    }
    nativeW_ = nw;
    nativeH_ = nh;
    int idx[ui::kNumRes + 1];
    const int n = ui::availableRes(nw, nh, idx);
    resList_.assign(idx, idx + n);
    if (std::find(resList_.begin(), resList_.end(), settings_.res) == resList_.end()) {
        settings_.res = 0;
    }
}

void Engine::applyVideo() {
#ifndef __ANDROID__
    if (!window_) {
        return;
    }
    const ui::Res& rs = ui::kRes[std::clamp(settings_.res, 0, ui::kNumRes - 1)];
    if (settings_.fullscreen) {
        SDL_DisplayMode m;
        if (rs.w > 0 && SDL_GetClosestFullscreenDisplayMode(SDL_GetDisplayForWindow(window_), rs.w,
                                                            rs.h, 0.f, true, &m)) {
            SDL_SetWindowFullscreenMode(window_, &m);
        } else {
            SDL_SetWindowFullscreenMode(window_, nullptr);
        }
        SDL_SetWindowFullscreen(window_, true);
    } else {
        SDL_SetWindowFullscreen(window_, false);
        if (rs.w > 0) {
            SDL_SetWindowSize(window_, rs.w, rs.h);
            SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
        }
    }
#endif
}

static_assert(ui::kDifficultyMixed == bot::kSkillMixed,
              "menu and bot manager agree on the Mixed value");

void Engine::applyLook() {
    input_.setLookOptions(ui::sensScale(settings_.mouseSens), ui::sensScale(settings_.touchSens),
                          settings_.invertY);
    input_.setBinds(settings_.keys, ui::kNumBinds);
    wr::look().gamma = ui::levelValue(settings_.gamma);
    wr::look().bright = ui::levelValue(settings_.bright);
    SDL_SetHint(SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE, settings_.rawInput ? "0" : "1");
}

void Engine::applyVoice() {
    voice_.setEnabled(settings_.voiceEnable);
    voice_.configure(settings_.voicePtt ? audio::Voice::kPushToTalk : audio::Voice::kToggle,
                     ui::micGate(settings_.micSens),
                     ui::micGain(settings_.micVol, settings_.micBoost));
}

// Effects are turned down while someone is talking, by "Voice overdrive" (0 = off).
void Engine::applyVolumes() {
    const float k = float(settings_.overdrive) / float(ui::kMaxVolume);
    const bool talking = settings_.voiceEnable && (voice_.anyTalking() || voice_.selfTalking());
    duck_ += ((talking ? 1.f - 0.85f * k : 1.f) - duck_) * 0.2f;
    constexpr int kStep = 1000;
    audio_.setVolumes(settings_.volMaster * kStep / ui::kMaxVolume,
                      int(float(settings_.volFx * kStep / ui::kMaxVolume) * duck_),
                      settings_.volMusic, kStep);
}

void Engine::loadSettings() {
    char* dir = SDL_GetPrefPath("cs16", "cs16_sdl3");
    if (!dir) {
        return;
    }
    const std::string path = std::string(dir) + "config.cfg";
    SDL_free(dir);
    size_t n = 0;
    void* d = SDL_LoadFile(path.c_str(), &n);
    if (!d) {
        return;
    }
    const std::string text(static_cast<const char*>(d), n);
    SDL_free(d);
    size_t pos = 0;
    while (pos < text.size()) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) {
            e = text.size();
        }
        const std::string line = text.substr(pos, e - pos);
        pos = e + 1;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) {
            v.pop_back();
        }
        const int iv = std::atoi(v.c_str());
        if (k == "name") {
            settings_.name = ui::sanitizeName(v);
        } else if (k == "crossColor") {
            settings_.crossColor = std::clamp(iv, 0, ui::kNumCrossColors - 1);
        } else if (k == "crossSize") {
            settings_.crossSize = std::clamp(iv + 1, 0, ui::kNumCrossSizes - 1);
        } else if (k == "crossDynamic") {
            settings_.crossDynamic = iv != 0;
        } else if (k == "crossTranslucent") {
            settings_.crossTranslucent = iv != 0;
        } else if (k == "radar") {
            settings_.radar = iv != 0;
        } else if (k == "crossObserver") {
            settings_.crossObserver = iv != 0;
        } else if (k == "crossAuto") {
            settings_.crossAuto = iv != 0;
        } else if (k == "crossSizeV2") {
            settings_.crossSize = std::clamp(iv, 0, ui::kNumCrossSizes - 1);
        } else if (k == "fov") {
            settings_.fov = std::clamp(iv, 0, ui::kNumFovs - 1);
        } else if (k == "volMaster") {
            settings_.volMaster = std::clamp(iv, 0, ui::kMaxVolume);
        } else if (k == "volFx") {
            settings_.volFx = std::clamp(iv, 0, ui::kMaxVolume);
        } else if (k == "volMusic") {
            settings_.volMusic = std::clamp(iv, 0, ui::kMaxVolume);
        } else if (k == "voiceEnable") {
            settings_.voiceEnable = iv != 0;
        } else if (k == "voiceMode") {
            settings_.voicePtt = iv != 0;
        } else if (k == "volVoice") {
            settings_.volVoice = std::clamp(iv, 0, ui::kMaxVolume);
        } else if (k == "micVol") {
            settings_.micVol = std::clamp(iv, 0, ui::kMaxVolume);
        } else if (k == "micBoost") {
            settings_.micBoost = iv != 0;
        } else if (k == "micSens") {
            settings_.micSens = std::clamp(iv, 0, ui::kMaxVolume);
        } else if (k == "overdrive") {
            settings_.overdrive = std::clamp(iv, 0, ui::kMaxVolume);
        } else if (k == "resW") {
            loadResW_ = iv;
        } else if (k == "resH") {
            settings_.res = ui::resIndexOf(loadResW_, iv);
        } else if (k == "res") {
            static const int old[8][2] = {{0, 0},      {640, 480},  {800, 600},  {1024, 768},
                                          {1280, 720}, {1366, 768}, {1600, 900}, {1920, 1080}};
            const int o = std::clamp(iv, 0, 7);
            settings_.res = ui::resIndexOf(old[o][0], old[o][1]);
        } else if (k == "aspectMode") {
            settings_.aspect = iv ? 1 : 0;
        } else if (k == "stretch") {
            settings_.stretch = iv ? 1 : 0;
        } else if (k == "touchSens") {
            settings_.touchSens = std::clamp(iv, 0, ui::kNumSens - 1);
        } else if (k == "mouseSens") {
            settings_.mouseSens = std::clamp(iv, 0, ui::kNumSens - 1);
        } else if (k == "invertY") {
            settings_.invertY = iv != 0;
        } else if (k == "rawInput") {
            settings_.rawInput = iv != 0;
        } else if (k == "botSkill") {
            settings_.botSkill = std::clamp(iv, 0, ui::kNumDifficulties - 1);
        } else if (k == "killScope") {
            settings_.killScope = iv ? 1 : 0;
        } else if (k == "killFlash") {
            settings_.killFlash = iv != 0;
        } else if (k == "showFps") {
            settings_.showFps = iv != 0;
        } else if (k == "leftHand") {
            settings_.leftHand = iv != 0;
        } else if (k == "gamma") {
            settings_.gamma = std::clamp(iv, 0, ui::kLevels - 1);
        } else if (k == "bright") {
            settings_.bright = std::clamp(iv, 0, ui::kLevels - 1);
        } else if (k.rfind("key", 0) == 0 && k.size() > 3 && std::isdigit((unsigned char)k[3])) {
            const int bi = std::atoi(k.c_str() + 3);
            if (bi >= 0 && bi < ui::kNumBinds && bind::valid(iv)) {
                settings_.keys[bi] = iv;
            }
        }
    }
}

void Engine::saveSettings() const {
    char* dir = SDL_GetPrefPath("cs16", "cs16_sdl3");
    if (!dir) {
        return;
    }
    const std::string path = std::string(dir) + "config.cfg";
    SDL_free(dir);
    const MenuSettings& s = settings_;
    std::string t =
        "name=" + s.name + "\ncrossColor=" + std::to_string(s.crossColor) +
        "\ncrossSizeV2=" + std::to_string(s.crossSize) +
        "\ncrossDynamic=" + std::to_string(s.crossDynamic ? 1 : 0) +
        "\ncrossTranslucent=" + std::to_string(s.crossTranslucent ? 1 : 0) +
        "\ncrossAuto=" + std::to_string(s.crossAuto ? 1 : 0) +
        "\ncrossObserver=" + std::to_string(s.crossObserver ? 1 : 0) +
        "\nradar=" + std::to_string(s.radar ? 1 : 0) + "\nfov=" + std::to_string(s.fov) +
        "\nvolMaster=" + std::to_string(s.volMaster) + "\nvolFx=" + std::to_string(s.volFx) +
        "\nvolMusic=" + std::to_string(s.volMusic) +
        "\nvoiceEnable=" + std::to_string(s.voiceEnable ? 1 : 0) +
        "\nvoiceMode=" + std::to_string(s.voicePtt ? 1 : 0) +
        "\nvolVoice=" + std::to_string(s.volVoice) + "\nmicVol=" + std::to_string(s.micVol) +
        "\nmicBoost=" + std::to_string(s.micBoost ? 1 : 0) +
        "\nmicSens=" + std::to_string(s.micSens) + "\noverdrive=" + std::to_string(s.overdrive) +
        "\nresW=" + std::to_string(ui::kRes[std::clamp(s.res, 0, ui::kNumRes - 1)].w) +
        "\nresH=" + std::to_string(ui::kRes[std::clamp(s.res, 0, ui::kNumRes - 1)].h) +
        "\naspectMode=" + std::to_string(s.aspect) + "\nstretch=" + std::to_string(s.stretch) +
        "\nkillScope=" + std::to_string(s.killScope) + "\nbotSkill=" + std::to_string(s.botSkill) +
        "\ntouchSens=" + std::to_string(s.touchSens) +
        "\nmouseSens=" + std::to_string(s.mouseSens) +
        "\ninvertY=" + std::to_string(s.invertY ? 1 : 0) +
        "\nrawInput=" + std::to_string(s.rawInput ? 1 : 0) +
        "\nkillFlash=" + std::to_string(s.killFlash ? 1 : 0) +
        "\nshowFps=" + std::to_string(s.showFps ? 1 : 0) +
        "\nleftHand=" + std::to_string(s.leftHand ? 1 : 0) + "\ngamma=" + std::to_string(s.gamma) +
        "\nbright=" + std::to_string(s.bright) + "\n";
    for (int j = 0; j < ui::kNumBinds; ++j) {
        t += "key" + std::to_string(j) + "=" + std::to_string(s.keys[j]) + "\n";
    }
    SDL_SaveFile(path.c_str(), t.data(), t.size());
}

void Engine::loadLoadout() {
    char* dir = SDL_GetPrefPath("cs16", "cs16_sdl3");
    if (!dir) {
        return;
    }
    const std::string path = std::string(dir) + "loadout.cfg";
    SDL_free(dir);
    size_t n = 0;
    void* d = SDL_LoadFile(path.c_str(), &n);
    if (!d) {
        return;
    }
    game_.setLoadoutText(std::string(static_cast<const char*>(d), n));
    SDL_free(d);
}

void Engine::saveLoadout() const {
    char* dir = SDL_GetPrefPath("cs16", "cs16_sdl3");
    if (!dir) {
        return;
    }
    const std::string path = std::string(dir) + "loadout.cfg";
    SDL_free(dir);
    const std::string t = game_.loadoutText();
    SDL_SaveFile(path.c_str(), t.data(), t.size());
}

void Engine::drawModelPreview(float dt) {
    const int model = mainMenu_.previewModel();
    if (model < 0) {
        mainMenu_.setPreview(nullptr);
        return;
    }
    const int W = 144, H = 192;
    previewFb_.resize(W, H);
    std::fill(previewFb_.px.begin(), previewFb_.px.end(), 0u);
    std::fill(previewFb_.invz.begin(), previewFb_.invz.end(), 0.f);
    previewT_ += dt;
    if (previewActor_.model != model) {
        previewActor_ = pv::Actor{};
        previewT_ = 0;
    }
    previewActor_.model = model;
    previewActor_.pos[0] = 125.f;
    previewActor_.pos[1] = previewActor_.pos[2] = 0.f;
    previewActor_.yaw = 180.f + 40.f * std::sin(previewT_ * 1.1f);
    playerView_.drive(previewActor_, true, false, dt);
    const wr::Camera cam{{0.f, 0.f, 0.f}, 0.f, 0.f, 0.f, 29.f};
    const std::vector<pv::Actor> one{previewActor_};
    playerView_.render(nullptr, one, cam, previewFb_);
    if (!previewTex_) {
        previewTex_ =
            SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, W, H);
        if (previewTex_) {
            SDL_SetTextureBlendMode(previewTex_, SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(previewTex_, SDL_SCALEMODE_NEAREST);
        }
    }
    if (previewTex_) {
        SDL_UpdateTexture(previewTex_, nullptr, previewFb_.px.data(), W * 4);
    }
    mainMenu_.setPreview(previewTex_);
}

void Engine::padMenuKey(SDL_Scancode sc) {
    SDL_Event k{};
    k.type = SDL_EVENT_KEY_DOWN;
    k.key.scancode = sc;
    k.key.down = true;
    k.key.repeat = false;
    event(k);
    k.type = SDL_EVENT_KEY_UP;
    k.key.down = false;
    event(k);
}

void Engine::event(const SDL_Event& e) {
    if (vgui::isOpen() && !showMenu_) {
        SDL_Event c = e;
        SDL_ConvertEventToRenderCoordinates(renderer_, &c);
        int w, h;
        SDL_GetCurrentRenderOutputSize(renderer_, &w, &h);
        switch (e.type) {
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_UP:
            if (e.type == SDL_EVENT_FINGER_UP) {
                touch_.event(e); // release the game button that opened the menu
            }
            runVgui(vgui::pointer(e.tfinger.x * w, e.tfinger.y * h, e.type != SDL_EVENT_FINGER_UP));
            return;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (e.button.which != SDL_TOUCH_MOUSEID && e.button.button == SDL_BUTTON_LEFT) {
                runVgui(
                    vgui::pointer(c.button.x, c.button.y, e.type == SDL_EVENT_MOUSE_BUTTON_DOWN));
            }
            return;
        case SDL_EVENT_MOUSE_MOTION:
            if (e.motion.which != SDL_TOUCH_MOUSEID) {
                runVgui(vgui::pointer(c.motion.x, c.motion.y,
                                      (e.motion.state & SDL_BUTTON_LMASK) != 0));
            }
            return;
        case SDL_EVENT_KEY_DOWN:
            if (bindHit(e, ui::bBuy)) {
                vgui::close();
            } else if (!e.key.repeat) {
                runVgui(vgui::key(e.key.scancode));
            }
            return;
        default: break;
        }
    }
    if (showMenu_ || buyMenu_.isOpen()) {
        const bool buy = !showMenu_ && buyMenu_.isOpen();
        auto arrow = [](int b) {
            return b == SDL_GAMEPAD_BUTTON_DPAD_UP      ? SDL_SCANCODE_UP
                   : b == SDL_GAMEPAD_BUTTON_DPAD_DOWN  ? SDL_SCANCODE_DOWN
                   : b == SDL_GAMEPAD_BUTTON_DPAD_LEFT  ? SDL_SCANCODE_LEFT
                   : b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT ? SDL_SCANCODE_RIGHT
                                                        : SDL_SCANCODE_UNKNOWN;
        };
        if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
            const int b = e.gbutton.button;
            SDL_Scancode sc = arrow(b);
            if (sc != SDL_SCANCODE_UNKNOWN) {
                padHeld_ = sc;
                padHeldT_ = 0.f;
            } else if (b == SDL_GAMEPAD_BUTTON_SOUTH) {
                sc = SDL_SCANCODE_RETURN;
            } else if (b == SDL_GAMEPAD_BUTTON_EAST) {
                sc = buy ? SDL_SCANCODE_0 : SDL_SCANCODE_ESCAPE;
            } else if (b == SDL_GAMEPAD_BUTTON_START || b == SDL_GAMEPAD_BUTTON_BACK) {
                sc = SDL_SCANCODE_ESCAPE;
            } else if (b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) {
                sc = SDL_SCANCODE_LEFT;
            } else if (b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                sc = SDL_SCANCODE_RIGHT;
            }
            if (sc != SDL_SCANCODE_UNKNOWN) {
                padMenuKey(sc);
                return;
            }
        } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
            if (arrow(e.gbutton.button) == padHeld_) {
                padHeld_ = SDL_SCANCODE_UNKNOWN;
            }
        } else if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
                   (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX ||
                    e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY)) {
            const float v = float(e.gaxis.value) / 32767.f;
            const bool y = e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY;
            const int neg = y ? 0 : 2, pos = y ? 1 : 3;
            const SDL_Scancode sneg = y ? SDL_SCANCODE_UP : SDL_SCANCODE_LEFT,
                               spos = y ? SDL_SCANCODE_DOWN : SDL_SCANCODE_RIGHT;
            if (v < -0.6f && !padStick_[neg]) {
                padStick_[neg] = true;
                padHeld_ = sneg;
                padHeldT_ = 0.f;
                padMenuKey(sneg);
            } else if (v > 0.6f && !padStick_[pos]) {
                padStick_[pos] = true;
                padHeld_ = spos;
                padHeldT_ = 0.f;
                padMenuKey(spos);
            }
            if (v > -0.35f && padStick_[neg]) {
                padStick_[neg] = false;
                if (padHeld_ == sneg) {
                    padHeld_ = SDL_SCANCODE_UNKNOWN;
                }
            }
            if (v < 0.35f && padStick_[pos]) {
                padStick_[pos] = false;
                if (padHeld_ == spos) {
                    padHeld_ = SDL_SCANCODE_UNKNOWN;
                }
            }
        }
    } else if (padHeld_ != SDL_SCANCODE_UNKNOWN) {
        padHeld_ = SDL_SCANCODE_UNKNOWN;
        for (bool& s : padStick_) {
            s = false;
        }
    }
    const bool esc =
        e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_ESCAPE && !e.key.repeat;
    if (e.type == SDL_EVENT_QUIT) {
        wantsQuit = true;
    }
    if (!showMenu_ && inGame_ && chat_.isOpen()) {
        if (e.type == SDL_EVENT_TEXT_INPUT) {
            chat_.onText(e.text.text);
            return;
        }
        if (e.type == SDL_EVENT_KEY_DOWN) {
            const Chat::Key k = chat_.onKey(e.key.scancode);
            if (k == Chat::Key::Send) {
                const std::string m = chat_.takeSent();
                if (!m.empty()) {
                    if (net_.connected()) {
                        net_.sendChat(m);
                    } else {
                        chat_.add(std::string(game_.dead() ? "*DEAD* " : "") + settings_.name +
                                  " : " + m);
                    }
                }
            }
            if (k != Chat::Key::None) {
                SDL_StopTextInput(window_);
            }
            return;
        }
        if (e.type == SDL_EVENT_MOUSE_WHEEL) {
            chat_.wheel(e.wheel.y);
            return;
        }
        if (e.type == SDL_EVENT_FINGER_DOWN) {
            chat_.closeBox();
            SDL_StopTextInput(window_);
            return;
        }
        if (e.type == SDL_EVENT_MOUSE_MOTION || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
            e.type == SDL_EVENT_FINGER_MOTION) {
            return;
        }
    } else if (!showMenu_ && inGame_ && !buyMenu_.isOpen()) {
        bool openIt = bindHit(e, ui::bChat);
        if (e.type == SDL_EVENT_FINGER_DOWN) {
            int rw, rh;
            SDL_GetCurrentRenderOutputSize(renderer_, &rw, &rh);
            const float fx = e.tfinger.x * float(rw), fy = e.tfinger.y * float(rh);
            openIt = false;
            if (chat_.hit(fx, fy) && !touch_.onControl(fx, fy)) {
                const Uint64 t = e.tfinger.timestamp;
                openIt = chatTapNs_ != 0 && t - chatTapNs_ < 400000000ull;
                chatTapNs_ = openIt ? 0 : t;
            } else {
                chatTapNs_ = 0;
            }
        }
        if (openIt) {
            chat_.openBox();
            SDL_StartTextInput(window_);
            return;
        }
    }
    if (showMenu_) {
        int rw, rh;
        SDL_GetCurrentRenderOutputSize(renderer_, &rw, &rh);
        if (mainMenu_.capturing()) { // Options > Keys: mouse buttons and the wheel can be bound too
            int code = 0;
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.which != SDL_TOUCH_MOUSEID) {
                code = bind::fromButton(e.button.button);
            } else if (e.type == SDL_EVENT_MOUSE_WHEEL) {
                code = bind::fromWheel(e.wheel);
            }
            if (code) {
                runMenu(mainMenu_.onBindCode(code));
                return;
            }
        }
        if (mainMenu_.onMainPage() && vgui::mainMenuActive(inGame_, rw, rh)) {
            vgui::MainAction act;
            bool pointerEvent = false;
            if (e.type == SDL_EVENT_TEXT_INPUT) {
                vgui::mainMenuText(e.text.text);
                return;
            } else if (e.type == SDL_EVENT_MOUSE_WHEEL) {
                vgui::mainMenuWheel(e.wheel.y > 0 ? -1 : 1);
                return;
            } else if (e.type == SDL_EVENT_KEY_DOWN) {
                const SDL_Scancode sc = e.key.scancode;
                if (vgui::mainMenuDialogOpen()) {
                    if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_AC_BACK) {
                        vgui::mainMenuCloseDialog();
                    } else if (sc == SDL_SCANCODE_BACKSPACE) {
                        vgui::mainMenuBackspace();
                    } else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) {
                        vgui::mainMenuEnter();
                    }
                } else if (!e.key.repeat && inGame_ &&
                           (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_AC_BACK)) {
                    act.cmd = "resumegame";
                }
            } else if (e.type == SDL_EVENT_FINGER_DOWN || e.type == SDL_EVENT_FINGER_MOTION ||
                       e.type == SDL_EVENT_FINGER_UP) {
                act = vgui::mainMenuPointer(e.tfinger.x * rw, e.tfinger.y * rh,
                                            e.type != SDL_EVENT_FINGER_UP);
                pointerEvent = true;
            } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
                if (e.button.button == SDL_BUTTON_LEFT) {
                    SDL_Event c = e;
                    SDL_ConvertEventToRenderCoordinates(renderer_, &c);
                    act = vgui::mainMenuPointer(c.button.x, c.button.y,
                                                e.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
                    pointerEvent = true;
                }
            } else if (e.type == SDL_EVENT_MOUSE_MOTION) {
                SDL_Event c = e;
                SDL_ConvertEventToRenderCoordinates(renderer_, &c);
                act = vgui::mainMenuPointer(c.motion.x, c.motion.y,
                                            (c.motion.state & SDL_BUTTON_LMASK) != 0);
                pointerEvent = true;
            }
            if (pointerEvent) { // a text box in a dialog needs the on-screen keyboard
                static bool textOn = false;
                const bool want = vgui::mainMenuWantsText();
                if (want != textOn) {
                    textOn = want;
                    if (want) {
                        SDL_StartTextInput(window_);
                    } else {
                        SDL_StopTextInput(window_);
                    }
                }
            }
            if (act.submit) {
                if (act.cmd == "start") {
                    startFromDialog(act.values);
                } else {
                    applyMenuCvars(act.values);
                }
            } else if (!act.cmd.empty()) {
                runMainCmd(act.cmd);
            }
            return;
        }
        if (e.type == SDL_EVENT_TEXT_INPUT) {
            mainMenu_.onText(e.text.text);
            return;
        }
        if (e.type == SDL_EVENT_KEY_DOWN && (!e.key.repeat || mainMenu_.editing())) {
            runMenu(mainMenu_.onKey(e.key.scancode));
            return;
        }
        if (e.type == SDL_EVENT_FINGER_DOWN) {
            runMenu(mainMenu_.onTap(e.tfinger.x * rw, e.tfinger.y * rh));
            return;
        }
        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
            if (e.button.button == SDL_BUTTON_LEFT) {
                SDL_Event c = e;
                SDL_ConvertEventToRenderCoordinates(renderer_, &c);
                runMenu(mainMenu_.onTap(c.button.x, c.button.y));
            }
            return;
        }
        if (e.type == SDL_EVENT_MOUSE_MOTION) {
            SDL_Event c = e;
            SDL_ConvertEventToRenderCoordinates(renderer_, &c);
            mainMenu_.onMove(c.motion.x, c.motion.y);
            return;
        }
        if (e.type != SDL_EVENT_KEY_UP && e.type != SDL_EVENT_FINGER_UP &&
            e.type != SDL_EVENT_MOUSE_BUTTON_UP) {
            return;
        }
    } else if (esc && !buyMenu_.isOpen()) {
        loadMenuTheme(assets_);
        mainMenu_.setInGame(inGame_);
        mainMenu_.show(settings_.ct, settings_.model);
        showMenu_ = true;
        return;
    }
    if (bindHit(e, ui::bBuy)) {
        if (buyMenu_.isOpen() || game_.canShop()) {
            toggleBuy();
        }
    } else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && buyMenu_.isOpen()) {
        runBuy(buyMenu_.onKey(e.key.scancode, game_));
    }
    if (bindHit(e, ui::bDrop) && inGame_ && !buyMenu_.isOpen()) {
        game_.onCommand("drop");
    }
    if (buyMenu_.isOpen()) {
        int rw, rh;
        SDL_GetCurrentRenderOutputSize(renderer_, &rw, &rh);
        if (touch_.enabled && e.type == SDL_EVENT_FINGER_DOWN) {
            runBuy(buyMenu_.onTap(e.tfinger.x * rw, e.tfinger.y * rh, rw, rh, game_));
            return;
        }
        if (!touch_.enabled && e.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
            e.button.button == SDL_BUTTON_LEFT) {
            SDL_Event c = e;
            SDL_ConvertEventToRenderCoordinates(renderer_, &c);
            runBuy(buyMenu_.onTap(c.button.x, c.button.y, rw, rh, game_));
            return;
        }
        if (e.type == SDL_EVENT_MOUSE_MOTION) {
            SDL_Event c = e;
            SDL_ConvertEventToRenderCoordinates(renderer_, &c);
            buyMenu_.onMove(c.motion.x, c.motion.y, rw, rh, game_);
            return;
        }
        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
            return;
        }
    }
    if (inGame_ && !showMenu_ && game_.dead()) {
        if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
            const SDL_Scancode k = e.key.scancode;
            if ((k == SDL_SCANCODE_N || k == SDL_SCANCODE_RETURN) && game_.newRoundNow()) {
                return;
            }
            if (k == SDL_SCANCODE_LEFT || k == SDL_SCANCODE_A || k == SDL_SCANCODE_Q) {
                specCycle(-1);
                return;
            }
            if (k == SDL_SCANCODE_RIGHT || k == SDL_SCANCODE_D || k == SDL_SCANCODE_E ||
                k == SDL_SCANCODE_SPACE) {
                specCycle(+1);
                return;
            }
        }
        if (!touch_.enabled && e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
            if (e.button.button == SDL_BUTTON_LEFT && game_.canNewRound()) {
                SDL_Event c = e;
                SDL_ConvertEventToRenderCoordinates(renderer_, &c);
                const SDL_FRect& nb = newRoundBtn_;
                if (c.button.x >= nb.x && c.button.x <= nb.x + nb.w && c.button.y >= nb.y &&
                    c.button.y <= nb.y + nb.h) {
                    game_.newRoundNow();
                    return;
                }
            }
            if (e.button.button == SDL_BUTTON_LEFT) {
                specCycle(+1);
            } else if (e.button.button == SDL_BUTTON_RIGHT) {
                specCycle(-1);
            }
            return;
        }
        if (e.type == SDL_EVENT_FINGER_DOWN) {
            int rw, rh;
            SDL_GetCurrentRenderOutputSize(renderer_, &rw, &rh);
            const float fx = e.tfinger.x * float(rw), fy = e.tfinger.y * float(rh);
            {
                const SDL_FRect& nb = newRoundBtn_;
                if (game_.canNewRound() && fx >= nb.x && fx <= nb.x + nb.w && fy >= nb.y &&
                    fy <= nb.y + nb.h) {
                    game_.newRoundNow();
                    return;
                }
            }
            for (int i = 0; i < 2; ++i) {
                const SDL_FRect& b = specBtn_[i];
                if (fx >= b.x && fx <= b.x + b.w && fy >= b.y && fy <= b.y + b.h) {
                    specCycle(i ? +1 : -1);
                    return;
                }
            }
        }
    }
    input_.handleEvent(e);
    touch_.event(e);
}

std::vector<const bot::Bot*> Engine::specList() const {
    std::vector<const bot::Bot*> all, mates;
    for (const auto& b : game_.bots()) {
        if (!b->alive) {
            continue;
        }
        all.push_back(b.get());
        if (!game_.freeForAll() && b->ct == game_.isCT()) {
            mates.push_back(b.get());
        }
    }
    return (!game_.freeForAll() && !mates.empty()) ? mates : all;
}

void Engine::specCycle(int dir) {
    const std::vector<const bot::Bot*> v = specList();
    if (v.empty()) {
        specManual_ = false;
        return;
    }
    int cur = -1, from = specManual_ ? specId_ : (game_.killerBot() ? game_.killerBot()->id : -1);
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i]->id == from) {
            cur = int(i);
        }
    }
    const int n = int(v.size());
    const int idx = cur < 0 ? (dir > 0 ? 0 : n - 1) : ((cur + dir) % n + n) % n;
    specId_ = v[size_t(idx)]->id;
    specManual_ = true;
}

void Engine::drawSpectatorUi(int w, int h) {
    const float u = std::max(1.f, float(h) / 360.f);
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    auto text = [&](const std::string& s, float cx, float cy, float sc, Uint8 r, Uint8 g, Uint8 b) {
        const float len = float(s.size()) * 8.f * sc;
        SDL_SetRenderScale(renderer_, sc, sc);
        SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
        SDL_RenderDebugText(renderer_, (cx - len * .5f) / sc + 1.f, cy / sc + 1.f, s.c_str());
        SDL_SetRenderDrawColor(renderer_, r, g, b, 255);
        SDL_RenderDebugText(renderer_, (cx - len * .5f) / sc, cy / sc, s.c_str());
        SDL_SetRenderScale(renderer_, 1.f, 1.f);
    };
    if (false && game_.joinWait() > 0.f) {
        const std::string s = "JOINING IN " + std::to_string(int(std::ceil(game_.joinWait())));
        text(s, w * .5f, h * .65f, u * 2.f, 255, 235, 140);
    }
    if (false && game_.killedBy().valid && game_.deadFor() < 6.f && !specManual_) {
        const Game::KilledBy& k = game_.killedBy();
        const bot::Bot* kb = game_.killerBot();
        char b[96];
        std::snprintf(b, sizeof b, "KILLED BY %s", k.name.c_str());
        text(b, w * .5f, 6.f * u, u * 1.5f, 255, 90, 70);
        std::snprintf(b, sizeof b, "%s%s  %dm  %s", cs::name(k.weapon),
                      k.headshot ? "  HEADSHOT" : "", k.distance,
                      kb && kb->alive ? (std::to_string(kb->health) + " HP left").c_str()
                                      : "(dead)");
        text(b, w * .5f, 6.f * u + 14.f * u, u, 235, 235, 235);
    }
    if (!specName_.empty()) {
        text("SPECTATING", w * .5f,
             game_.killedBy().valid && game_.deadFor() < 6.f && !specManual_ ? 6.f * u + 26.f * u
                                                                             : 6.f * u,
             u, 190, 196, 170);
        const float top = game_.killedBy().valid && game_.deadFor() < 6.f && !specManual_
                              ? 6.f * u + 26.f * u
                              : 6.f * u;
        const bot::Bot* sb = game_.botManager().byId(specFpId_);
        const std::string hp =
            sb ? " (" + std::to_string(sb->remote ? int(sb->net.health) : sb->health) + ")" : "";
        text(specName_ + hp, w * .5f, top + 12.f * u, u * 1.5f, 255, 235, 140);
        if (game_.modeActive() && !game_.freeForAll()) {
            char score[64];
            const int left = int(std::ceil(game_.phaseTimeLeft()));
            std::snprintf(score, sizeof score, "T %d - %d CT   %d:%02d", game_.teamWins(false),
                          game_.teamWins(true), left / 60, left % 60);
            text(score, w * .5f, top + 27.f * u, u, 235, 235, 235);
        }
    }
    const float bw = 34.f * u, bh = 24.f * u, y = h - bh - 10.f * u, gap = 70.f * u;
    specBtn_[0] = {w * .5f - gap - bw, y, bw, bh};
    specBtn_[1] = {w * .5f + gap, y, bw, bh};
    for (int i = 0; i < 2; ++i) {
        SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 130);
        SDL_RenderFillRect(renderer_, &specBtn_[i]);
        SDL_SetRenderDrawColor(renderer_, 255, 255, 255, 200);
        SDL_RenderRect(renderer_, &specBtn_[i]);
        text(i ? ">" : "<", specBtn_[i].x + bw * .5f, specBtn_[i].y + bh * .5f - 4.f * u * 1.5f,
             u * 1.5f, 255, 255, 255);
    }
    if (game_.canNewRound()) {
        const float nw = 96.f * u, nh = 22.f * u;
        newRoundBtn_ = {w * .5f - nw * .5f, y - nh - 8.f * u, nw, nh};
        SDL_SetRenderDrawColor(renderer_, 150, 30, 20, 190);
        SDL_RenderFillRect(renderer_, &newRoundBtn_);
        SDL_SetRenderDrawColor(renderer_, 255, 255, 255, 220);
        SDL_RenderRect(renderer_, &newRoundBtn_);
        text("NEW ROUND", w * .5f, newRoundBtn_.y + nh * .5f - 4.f * u * 1.25f, u * 1.25f, 255, 255,
             255);
    } else {
        newRoundBtn_ = {};
    }
    text(touch_.enabled ? "tap < > to change player" : "Left/Right or click to change player",
         w * .5f, y + bh * .5f - 4.f * u, u, 220, 220, 220);
}

void Engine::voiceUpdate(const float ear[3]) {
    if (voice_.testing()) { // the mic test only runs on the Options > Voice page
        voice_.setTest(false);
    }
    const int vk = settings_.keys[ui::bVoice];
    const bool key = !chat_.isOpen() && bind::down(vk);
    voice_.key(key);
    const std::string frame = voice_.capture();
    if (!frame.empty()) {
        net_.sendVoice(frame);
    }
    const float master = float(settings_.volMaster) / float(ui::kMaxVolume) *
                         float(settings_.volVoice) / float(ui::kMaxVolume);
    int from;
    std::string data;
    while (net_.popVoice(from, data)) {
        if (!settings_.voiceEnable) {
            continue;
        }
        for (const Net::Player& p : net_.players()) {
            if (p.id != from || !p.hasState) {
                continue;
            }
            // The living cannot hear the dead; spectators hear everyone nearby.
            if (!(p.st.flags & Net::State::kAlive) && !game_.dead()) {
                continue;
            }
            const float dx = p.st.o[0] - ear[0], dy = p.st.o[1] - ear[1], dz = p.st.o[2] - ear[2];
            voice_.play(from, data, std::sqrt(dx * dx + dy * dy + dz * dz), master);
        }
    }
}

void Engine::drawSpeakers(int w, int h) {
    const float sc = std::max(1.f, float(h) / 360.f);
    SDL_SetRenderScale(renderer_, sc, sc);
    float y = float(h) * 0.32f / sc;
    auto line = [&](const std::string& s) {
        const float x = float(w) / sc - float(s.size()) * 8.f - 6.f;
        SDL_SetRenderDrawColor(renderer_, 80, 255, 80, 255);
        SDL_RenderDebugText(renderer_, x, y, s.c_str());
        y += 11.f;
    };
    if (voice_.micOn()) {
        line(voice_.selfTalking() ? "You (talking)" : "Mic on");
    }
    for (const Net::Player& p : net_.players()) {
        if (voice_.talking(p.id)) {
            line(p.name + " )))");
        }
    }
    SDL_SetRenderScale(renderer_, 1.f, 1.f);
}

void Engine::frame() {
    audio_.precacheStep(3.0);
    if (skyNext_ < 6) {
        skyStep(1);
    }
    net_.update();
    {
        std::string line;
        while (net_.popChat(line)) {
            chat_.add(line);
        }
    }
    joinUpdate();
    const bool freeCursor = vgui::isOpen() || buyMenu_.isOpen() || showMenu_ || chat_.isOpen();
    if (freeCursor != menuWasOpen_) {
        menuWasOpen_ = freeCursor;
        if (mouseCaptured_) {
            SDL_SetWindowRelativeMouseMode(window_, !menuWasOpen_);
        }
    }
    Uint64 now = SDL_GetPerformanceCounter();
    double dt = double(now - last_) / double(SDL_GetPerformanceFrequency());
    if (padHeld_ != SDL_SCANCODE_UNKNOWN && (showMenu_ || buyMenu_.isOpen())) {
        padHeldT_ += float(dt > 0.25 ? 0.25 : dt);
        if (padHeldT_ >= 0.4f) {
            padHeldT_ -= 0.1f;
            padMenuKey(padHeld_);
        }
    }
    fpsAcc_ += float(dt > 1.0 ? 1.0 : dt);
    ++fpsFrames_;
    if (fpsAcc_ >= 0.5f) {
        fps_ = float(fpsFrames_) / fpsAcc_;
        fpsAcc_ = 0.f;
        fpsFrames_ = 0;
    }
    if (flashT_ > 0.f) {
        flashT_ -= float(dt > 0.25 ? 0.25 : dt);
    }
    if (dmgT_ > 0.f) {
        dmgT_ -= float(dt > 0.25 ? 0.25 : dt);
        if (dmgT_ <= 0.f) {
            dmgSum_ = 0;
        }
    }
    if (showMenu_) {
        last_ = now;
        accum_ = 0;
        const float mdt = float(dt > 0.25 ? 0.25 : dt);
        menuSpin_ += mdt * 7.f;
        SDL_SetRenderDrawColor(renderer_, 20, 22, 28, 255);
        SDL_RenderClear(renderer_);
        int w, h;
        SDL_GetCurrentRenderOutputSize(renderer_, &w, &h);
        if (const int pm = mainMenu_.previewModel(); pm >= 0) {
            playerView_.setWeapon(pm >= 4 ? "usp" : "glock18");
        }
        if (game_.map()) {
            drawWorld(w, h);
        } else {
            drawTopDown(w, h);
        }
        drawModelPreview(mdt);
        {
            const std::string st = net_.status();
            if (!st.empty()) {
                mainMenu_.setStatus(st);
            }
        }
        if (voice_.testing()) {
            if (mainMenu_.onVoicePage()) {
                voice_.capture(); // drives the level meter; nothing is sent
            } else {
                voice_.setTest(false);
            }
        }
        settings_.micTest = voice_.testing();
        settings_.micLevel = voice_.testLevel();
        mainMenu_.setInGame(inGame_);
        mainMenu_.setNetInfo(inGame_ ? net_.pauseInfo() : std::string());
        mainMenu_.setDroppable(inGame_ ? game_.droppableName() : std::string());
        if (mainMenu_.onMainPage() && vgui::mainMenuActive(inGame_, w, h)) {
            vgui::drawMainMenu(w, h);
        } else {
            mainMenu_.draw(renderer_, w, h, mdt, settings_);
        }
        SDL_RenderPresent(renderer_);
        return;
    }
    accum_ += dt;
    last_ = now;
    if (accum_ > 0.25) {
        accum_ = 0.25;
    }
    {
        int sw, sh;
        SDL_GetCurrentRenderOutputSize(renderer_, &sw, &sh);
        touch_.setScreen(sw, sh);
    }
    while (accum_ >= kTick) {
        float dyaw, dpitch;
        {
            // CS 1.6 scales look speed while zoomed: fov / default_fov * zoom_sensitivity_ratio.
            const int zf = (inGame_ && !game_.dead()) ? game_.arsenal().fov() : 90;
            const float baseFov = float(ui::kFovs[std::clamp(settings_.fov, 0, ui::kNumFovs - 1)]);
            input_.setZoomScale(zf == 90 ? 1.f : float(zf) / baseFov * 1.2f);
        }
        touch_.takeLook(dyaw, dpitch, float(kTick));
        input_.addLook(dyaw, dpitch);
        UserCmd cmd = input_.sample(float(kTick));
        touch_.merge(cmd);
        game_.tick(cmd, float(kTick));
        accum_ -= kTick;
    }
    chat_.update(float(dt > 0.25 ? 0.25 : dt));
    netSync(float(dt > 0.25 ? 0.25 : dt));
    for (const Game::DmgDealt& d : game_.takeDmgDealt()) {
        dmgSum_ = dmgT_ > 0.f ? dmgSum_ + d.dmg : d.dmg;
        dmgT_ = kDmgShowTime;
    }
    for (const Game::RadioMsg& r : game_.takeRadio()) {
        if (r.ffa || r.ct != game_.isCT() || !inGame_) {
            continue;
        }
        chat_.add(r.name + " (RADIO): " + r.text, SDL_Color{150, 225, 150, 255});
    }
    for (const Game::KillEvent& ev : game_.takeKillEvents()) {
        if (ev.killerYou && !ev.victimYou && settings_.killFlash) {
            flashT_ = kKillFlashTime;
            flashHs_ = ev.headshot;
        }
        if (ev.victimYou && net_.connected()) {
            int killer = -1;
            if (!ev.killerYou) {
                if (const bot::Bot* kb = game_.botManager().byName(ev.killer)) {
                    for (const auto& kv : netActor_) {
                        if (kv.second.actor == kb->id) {
                            killer = kv.first;
                        }
                    }
                }
            }
            net_.sendKill(killer, (unsigned char)cs::idFromName(ev.weapon.c_str()), ev.headshot);
        }
        const bool mine = game_.isCT();
        if (settings_.killScope == 1 && !(ev.killerCt == mine || ev.victimYou)) {
            continue;
        }
        if (settings_.killScope == 1 && game_.modeActive() && gm::isFfa(game_.modeConfig().mode) &&
            !(ev.killerYou || ev.victimYou)) {
            continue;
        }
        killFeed_.add(ev.killer, ev.victim, ev.weapon, ev.headshot, ev.killerCt, ev.victimCt);
    }
    {
        const cs::Id pri = game_.arsenal().inSlot(cs::Slot::Primary),
                     sec = game_.arsenal().inSlot(cs::Slot::Pistol);
        touch_.setSlotIcon("slot_primary", pri == cs::Id::None ? "" : cs::name(pri));
        touch_.setSlotIcon("slot_pistol", sec == cs::Id::None ? "" : cs::name(sec));
    }
    if (buyMenu_.isOpen() && !game_.canShop()) {
        buyMenu_.close();
    }
    if (game_.dead() || !inGame_ || (vgui::isBuyOpen() && !game_.canShop())) {
        vgui::close();
    }
    touch_.setSuppressed(inGame_ && game_.dead());
    touch_.setVisible("shop", game_.canShop());
    noticeT_ -= float(dt > 0.25 ? 0.25 : dt);
    {
        const bool shop = inGame_ && game_.canShop();
        if (shop && !couldShop_) {
            notice_ = "You are in the buyzone";
            noticeT_ = 3.f;
        }
        couldShop_ = shop;
    }
    for (std::string& n : game_.takeNotices()) {
        notice_ = std::move(n);
        noticeT_ = 3.f;
    }
    touch_.setVisible("pickup", game_.weaponInReach());
    std::vector<std::string> cmds = touch_.takeCommands();
    for (std::string& c : input_.takeCommands()) {
        cmds.push_back(std::move(c));
    }
    for (const std::string& c : cmds) {
        if (c == "buy") {
            if (buyMenu_.isOpen() || game_.canShop()) {
                toggleBuy();
            }
        } else if (c == "menu" || c == "cancelselect") {
            loadMenuTheme(assets_);
            mainMenu_.setInGame(inGame_);
            mainMenu_.show(settings_.ct, settings_.model);
            showMenu_ = true;
        } else if (c == "voicerecord") {
            voice_.toggle();
        } else {
            game_.onCommand(c);
        }
    }
    {
        float y;
        if (game_.takeSpawnYaw(y)) {
            input_.setAngles(y, 0);
        }
    }
    {
        const PlayerState& ps = game_.player();
        const cs::Events ev = game_.takeEvents();
        const cs::Arsenal& ar = game_.arsenal();
        const bot::Bot* fpb =
            game_.dead() && specFpId_ >= 0 ? game_.botManager().byId(specFpId_) : nullptr;
        if (fpb && !fpb->alive) {
            fpb = nullptr;
        }
        if (fpb) {
            cs::Id wid = fpb->remote ? cs::idFromName(fpb->weapon.c_str()) : fpb->arsenal.current();
            if (wid == cs::Id::None) {
                wid = cs::Id::Knife;
            }
            const bool fpRl = fpb->reloadingNow();
            if (specFpPrev_ != specFpId_) {
                specFpPrev_ = specFpId_;
                specShots_ = fpb->shotsFired;
                specReload_ = fpRl;
                specMute_ = 0.5f;
            }
            if (wid != viewModel_.weapon()) {
                viewModel_.setWeapon(wid);
            }
            cs::Events sev;
            if (fpb->shotsFired != specShots_) {
                specShots_ = fpb->shotsFired;
                sev.animFire = true;
            }
            if (fpRl && !specReload_) {
                sev.animReload = true;
            }
            specReload_ = fpRl;
            viewModel_.feed(sev, fpb->arsenal);
        } else {
            specFpPrev_ = -1;
            if (game_.bomb().actor == kActorPlayer && game_.youCarryBomb()) {
                viewModel_.showC4();
            } else {
                if (ar.current() != viewModel_.weapon() || viewModel_.showingC4()) {
                    viewModel_.setWeapon(ar.current());
                }
                viewModel_.feed(ev, ar);
            }
        }
        viewModel_.update(float(dt > 0.25 ? 0.25 : dt));
        applyVolumes();
        specMute_ = std::max(0.f, specMute_ - float(dt > 0.25 ? 0.25 : dt));
        for (const ViewModel::Snd& s : viewModel_.takeSounds()) {
            if (!fpb) {
                audio_.play(s.name, s.volume * wsnd::kWeaponVol);
            } else if (specMute_ <= 0.f) {
                const float at[3] = {fpb->origin[0], fpb->origin[1],
                                     fpb->origin[2] + fpb->eyeHeight()};
                audio_.play3d(s.name, at, s.volume * wsnd::kWeaponVol, wsnd::kAttnNorm, 1.f);
            }
        }
        wsnd::playPlayerEvents(audio_, ev, ar, sndRng_);
        {
            const float ear[3] = {
                fpb ? fpb->origin[0] : ps.origin[0], fpb ? fpb->origin[1] : ps.origin[1],
                fpb ? fpb->origin[2] + fpb->eyeHeight() : ps.origin[2] + game_.viewHeight()};
            audio_.setListener(ear, fpb ? fpb->yaw : ps.yaw);
            voiceUpdate(ear);
            for (const Game::WorldSound& s : game_.takeWorldSounds()) {
                if (s.local) {
                    audio_.play(s.name, s.volume, s.pitch);
                } else {
                    audio_.play3d(s.name, s.pos, s.volume, s.attenuation, s.pitch);
                }
            }
            for (const Game::ShotSound& s : game_.takeShotSounds()) {
                const std::string n = wsnd::fireSound(s.id, s.silenced, sndRng_);
                if (!n.empty()) {
                    audio_.play3d(n, s.pos, wsnd::kWeaponVol, wsnd::kAttnNorm,
                                  wsnd::firePitch(sndRng_));
                }
            }
        }
        {
            const float eye[3] = {ps.origin[0], ps.origin[1], ps.origin[2] + game_.viewHeight()};
            float port[3], fw[3], rt[3], up[3];
            if (fpb) {
                const cs::Vec3 none{};
                const float feye[3] = {fpb->origin[0], fpb->origin[1],
                                       fpb->origin[2] + fpb->eyeHeight()};
                while (viewModel_.takeEject(feye, fpb->pitch, fpb->yaw, none, port)) {
                    vm::angleVectors(fpb->pitch, fpb->yaw, 0.f, fw, rt, up);
                    if (settings_.leftHand) {
                        for (float& c : rt) {
                            c = -c;
                        }
                    }
                    game_.ejectBrassFrom(brass::shellFor(viewModel_.weapon()), port, fpb->velocity,
                                         fw, rt, up, fpb->yaw);
                }
            } else {
                while (viewModel_.takeEject(eye, ps.pitch, ps.yaw, game_.viewPunch(), port)) {
                    vm::angleVectors(ps.pitch, ps.yaw, 0.f, fw, rt, up);
                    if (settings_.leftHand) {
                        for (float& c : rt) {
                            c = -c;
                        }
                    }
                    game_.ejectBrass(brass::shellFor(viewModel_.weapon()), port, fw, rt, up);
                }
            }
        }
        {
            const float pdt = float(dt > 0.25 ? 0.25 : dt);
            hp_.resize(standIns_.size(), 100);
            for (size_t i = 0; i < standIns_.size(); ++i) {
                const bool has = i < game_.targets().size();
                const int hp = has ? game_.targets()[i].health : 100;
                playerView_.drive(standIns_[i], hp > 0, hp > 0 && hp < hp_[i], pdt);
                hp_[i] = hp;
            }
            animateBots(pdt);
            if (selfWasDead_) {
                selfBody_.time += pdt;
            }
            if (game_.painSerial() != painSeen_) {
                painSeen_ = game_.painSerial();
                const auto& me = game_.player();
                pain_.hurt(game_.painFrom()[0], game_.painFrom()[1], me.origin[0], me.origin[1],
                           me.yaw);
            }
        }
        game_.updateEffects(float(dt > 0.25 ? 0.25 : dt));
    }
    SDL_SetRenderDrawColor(renderer_, 20, 22, 28, 255);
    SDL_RenderClear(renderer_);
    int w, h;
    SDL_GetCurrentRenderOutputSize(renderer_, &w, &h);
    const PlayerState& p = game_.player();
    outW_ = 0;
    if (game_.map()) {
        drawWorld(w, h);
    } else {
        drawTopDown(w, h);
    }
    // With "Stretch" off the picture sits inside black bars: keep the viewmodel, HUD, crosshair and
    // every other in-game layer inside it instead of spilling over the bars.
    const bool boxed = inGame_ && !showMenu_ && outW_ > 0 && (outW_ != w || outH_ != h);
    if (boxed) {
        const SDL_Rect vp{outX_, outY_, outW_, outH_}, clip{0, 0, outW_, outH_};
        SDL_SetRenderViewport(renderer_, &vp);
        SDL_SetRenderClipRect(renderer_, &clip);
        w = outW_;
        h = outH_;
    }
    // The text labels are drawn after the viewmodel (below) so the weapon never covers them.
    auto drawLabels = [&]() {
    if (!(inGame_ && !showMenu_)) {
        return;
    }
    {
        const float hx =
            settings_.aspect == 0 && settings_.stretch ? float(w) / (float(h) * 4.f / 3.f) : 1.f;
        SDL_SetRenderScale(renderer_, 2.f * hx, 2.f);
        const float W = float(w) / hx / 2.f, H = float(h) / 2.f;
        auto centered = [&](const std::string& t, float y, Uint8 r, Uint8 g, Uint8 b) {
            SDL_SetRenderDrawColor(renderer_, r, g, b, 255);
            SDL_RenderDebugText(renderer_, std::floor(W * 0.5f - 4.f * float(t.size())), y,
                                t.c_str());
        };
        if (game_.modeActive()) {
            const gm::Config& cf = game_.modeConfig();
            char b[96];
            const bool teamHud = !gm::isFfa(cf.mode);
            if (teamHud) {
                if (false && cf.mode != gm::Mode::TeamDeathmatch && game_.phase() == gm::Phase::Freeze &&
                    game_.banner().empty()) {
                    std::snprintf(b, sizeof b, "Round %d - freeze time %d", game_.roundNumber(),
                                  int(std::ceil(game_.phaseTimeLeft())));
                    centered(b, H * 0.28f, 255, 235, 140);
                }
                if (false && cf.mode == gm::Mode::Vip && game_.phase() != gm::Phase::MatchEnd &&
                    game_.phase() != gm::Phase::RoundEnd && game_.vipId() >= 0) {
                    if (game_.youAreVip()) {
                        std::snprintf(b, sizeof b, "You are the VIP - stay alive!");
                    } else if (game_.isCT()) {
                        std::snprintf(b, sizeof b, "Protect the VIP: %.15s",
                                      game_.vipName().c_str());
                    } else {
                        std::snprintf(b, sizeof b, "Kill the VIP: %.15s", game_.vipName().c_str());
                    }
                    if (game_.youAreVip() || game_.isCT()) {
                        centered(b, 60.f, 120, 170, 255);
                    } else {
                        centered(b, 60.f, 255, 170, 60);
                    }
                }
            } else {
                const std::vector<Game::Standing> st = game_.standings();
                if (cf.mode == gm::Mode::LastManStanding) {
                    std::snprintf(b, sizeof b, "Last Man Standing - %d alive", game_.lmsAlive());
                } else {
                    std::snprintf(b, sizeof b, "Deathmatch - first to %d frags", cf.fragLimit);
                }
                centered(b, 50.f, 255, 235, 140);
                float ly = 76.f;
                size_t you = 0;
                for (size_t i = 0; i < st.size(); ++i) {
                    if (st[i].you) {
                        you = i;
                    }
                }
                for (size_t i = 0; i < st.size() && i < 5; ++i, ly += 10.f) {
                    std::snprintf(b, sizeof b, "%zu. %-15s %3d", i + 1, st[i].name.c_str(),
                                  st[i].kills);
                    if (st[i].you) {
                        SDL_SetRenderDrawColor(renderer_, 255, 235, 140, 255);
                    } else {
                        SDL_SetRenderDrawColor(renderer_, 210, 214, 200, 255);
                    }
                    SDL_RenderDebugText(renderer_, 56.f, ly, b);
                }
                if (you >= 5) {
                    std::snprintf(b, sizeof b, "%zu. %-15s %3d", you + 1, "You", st[you].kills);
                    SDL_SetRenderDrawColor(renderer_, 255, 235, 140, 255);
                    SDL_RenderDebugText(renderer_, 56.f, ly, b);
                }
            }
            const bool finalBoard = teamHud && game_.phase() == gm::Phase::MatchEnd;
            if (!finalBoard && !game_.banner().empty()) {
                centered(game_.banner(), H * 0.28f, 255, 235, 140);
            }
            if (finalBoard) {
                const Game::MatchSummary ms = game_.matchSummary();
                const float y0 = 66.f, pw = 304.f, lh = 11.f;
                const int maxRows = std::clamp(int((H - y0 - 108.f) / lh), 3, 10);
                const int rows = std::min<int>(maxRows, int(ms.table.size()));
                SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 205);
                const SDL_FRect bg{std::floor(W * 0.5f - pw * 0.5f), y0 - 6.f, pw,
                                   100.f + float(rows) * lh};
                SDL_RenderFillRect(renderer_, &bg);
                float y = y0;
                (void)0;
                y += lh + 3.f;
                if (ms.winner < 0) {
                    centered("DRAW", y, 220, 220, 220);
                } else if (ms.winner == 1) {
                    centered("COUNTER-TERRORISTS WIN", y, 120, 170, 255);
                } else {
                    centered("TERRORISTS WIN", y, 255, 170, 60);
                }
                y += lh;
                std::snprintf(b, sizeof b, "%s   T %d - %d CT",
                              cf.mode == gm::Mode::TeamDeathmatch ? "Score " : "Rounds", ms.wins[0],
                              ms.wins[1]);
                centered(b, y, 210, 214, 200);
                y += lh + 3.f;
                if (false && ms.mvp >= 0) {
                    const auto& e = ms.table[size_t(ms.mvp)];
                    std::snprintf(b, sizeof b, "MVP: %.15s (%s)  %dK %dD", e.name.c_str(),
                                  e.ct ? "CT" : "T", e.kills, e.deaths);
                    centered(b, y, 255, 235, 140);
                    y += lh;
                }
                if (false && ms.mostKills >= 0) {
                    const auto& e = ms.table[size_t(ms.mostKills)];
                    std::snprintf(b, sizeof b, "Most kills: %.15s  %d", e.name.c_str(), e.kills);
                    centered(b, y, 255, 235, 140);
                    y += lh + 3.f;
                }
                const float tx = std::floor(W * 0.5f - 15.f * 8.f - 8.f);
                SDL_SetRenderDrawColor(renderer_, 160, 166, 150, 255);
                SDL_RenderDebugText(renderer_, tx, y, "  Name            Team   K   D");
                y += lh;
                for (int i = 0; i < rows; ++i, y += lh) {
                    const auto& e = ms.table[size_t(i)];
                    std::snprintf(b, sizeof b, "%-2d%-16.15s %-3s %3d %3d", i + 1, e.name.c_str(),
                                  e.ct ? "CT" : "T", e.kills, e.deaths);
                    if (e.you) {
                        SDL_SetRenderDrawColor(renderer_, 255, 235, 140, 255);
                    } else if (e.ct) {
                        SDL_SetRenderDrawColor(renderer_, 150, 190, 255, 255);
                    } else {
                        SDL_SetRenderDrawColor(renderer_, 255, 190, 110, 255);
                    }
                    SDL_RenderDebugText(renderer_, tx, y, b);
                }
                y += 3.f;
                std::snprintf(b, sizeof b, "New match in %d",
                              int(std::ceil(game_.phaseTimeLeft())));
                (void)0;
            } else if (game_.phase() == gm::Phase::MatchEnd) {
                std::snprintf(b, sizeof b, "New match in %d",
                              int(std::ceil(game_.phaseTimeLeft())));
                (void)0;
            }
        }
        if (settings_.showFps) {
            char fb[24];
            std::snprintf(fb, sizeof fb, "%d FPS", int(fps_ + 0.5f));
            SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
            SDL_RenderDebugText(renderer_, W - 8.f * float(std::strlen(fb)) - 5.f, 7.f, fb);
            SDL_SetRenderDrawColor(renderer_, 140, 255, 140, 255);
            SDL_RenderDebugText(renderer_, W - 8.f * float(std::strlen(fb)) - 6.f, 6.f, fb);
        }
        {
            const Game::LookedAt who = game_.lookedAt();
            if (!who.name.empty()) {
                if (who.enemy) {
                    centered("Enemy: " + who.name, H * 0.62f, 255, 90, 70);
                } else {
                    centered("Friend: " + who.name + " Health: " + std::to_string(who.health) + "%",
                             H * 0.62f, 120, 255, 120);
                }
            }
        }
        if (false && game_.youCarryBomb()) {
            const bool there = game_.canPlant();
            centered(there ? "C4 - hold FIRE to plant" : "C4", H - 62.f, there ? 255 : 255,
                     there ? 90 : 200, 60);
        } else if (false && game_.canDefuse()) {
            centered("Hold SCOPE to defuse", H - 62.f, 120, 170, 255);
        }
        if (game_.bomb().actor == kActorPlayer && game_.bombProgress() > 0.f) {
            const SDL_FRect box{W * 0.5f - 60.f, H * 0.55f, 120.f, 6.f};
            const SDL_FRect fill{box.x, box.y, box.w * game_.bombProgress(), box.h};
            SDL_SetRenderDrawColor(renderer_, 255, 200, 60, 255);
            SDL_RenderFillRect(renderer_, &fill);
            SDL_RenderRect(renderer_, &box);
            (void)0;
        }
        if (noticeT_ > 0.f) {
            centered(notice_, H * 0.70f, 255, 235, 140);
        }
        if (false && game_.dead()) {
            centered("YOU DIED", H * 0.5f - 4.f, 255, 60, 60);
            if (game_.roundBased()) {
                centered(game_.modeConfig().mode == gm::Mode::LastManStanding
                             ? "Out - waiting for the last one standing"
                             : "Waiting for the next round",
                         H * 0.5f + 8.f, 190, 196, 170);
            }
        }
        SDL_SetRenderScale(renderer_, 1.f, 1.f);
    }
    };
    {
        float tgt[3] = {1.f, 1.f, 1.f},
              eye[3] = {p.origin[0], p.origin[1], p.origin[2] + game_.viewHeight()};
        if (game_.map() && wr::lightAtPoint(*game_.map(), eye, tgt)) {
            for (float& c : tgt) {
                c = c < 0.15f ? 0.15f : (c > 1.f ? 1.f : c);
            }
        } else {
            for (float& c : tgt) {
                c = 1.f;
            }
        }
        const float k = 1.f - std::exp(-10.f * float(dt > 0.25 ? 0.25 : dt));
        for (int i = 0; i < 3; ++i) {
            vmLight_[i] += (tgt[i] - vmLight_[i]) * k;
        }
    }
    if (worldCamOk_ && game_.map() && !gpu_.ready() && inGame_) {
        dropView_.draw(renderer_, w, h, game_.map(), worldCam_, game_.drops(), &worldFb_);
        dropView_.draw(renderer_, w, h, game_.map(), worldCam_, game_.nadeBodies(), &worldFb_);
        dropView_.draw(renderer_, w, h, game_.map(), worldCam_, game_.bombBody(), &worldFb_);
    }
    if (worldCamOk_ && game_.map() && !gpu_.ready()) {
        brassView_.draw(renderer_, w, h, worldCam_, game_.casings(), vmLight_, &worldFb_);
    }
    const bool spectating = inGame_ && game_.dead();

    const float sx =
        settings_.aspect == 0 && settings_.stretch ? float(w) / (float(h) * 4.f / 3.f) : 1.f;
    const int vw = int(float(w) / sx + .5f);
    viewModel_.stretchX = sx;
    viewModel_.leftHand = settings_.leftHand;
    const bot::Bot* fpb =
        spectating && specFpId_ >= 0 ? game_.botManager().byId(specFpId_) : nullptr;
    const int fpFov = fpb && fpb->alive ? (fpb->remote ? fpb->net.fov : fpb->arsenal.fov()) : 90;
    // GoldSrc draws the view model with the same projection as the world, so the chosen FOV
    // (replacing the unzoomed 90) must reach it too; scope zoom levels pass through unchanged.
    const auto vmFov = [&](int f) {
        return f == 90 ? ui::kFovs[std::clamp(settings_.fov, 0, ui::kNumFovs - 1)] : f;
    };
    if (fpb && fpb->alive) {
        const cs::Vec3 none{};
        viewModel_.draw(renderer_, w, h, fpb->pitch, fpb->yaw, none, vmFov(fpFov), vmLight_);
    } else if (!spectating) {
        viewModel_.draw(renderer_, w, h, p.pitch, p.yaw, game_.viewPunch(),
                        vmFov(game_.arsenal().fov()), vmLight_);
    }
    drawLabels();
    if (inGame_ && !showMenu_ && game_.waterLevel() >= 3) {
        SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer_, 20, 60, 110, 110);
        const SDL_FRect all{0.f, 0.f, float(w), float(h)};
        SDL_RenderFillRect(renderer_, &all);
    }
    if (inGame_ && !showMenu_ && flashT_ > 0.f && settings_.killFlash) {
        const float a = flashT_ >= kKillFlashFade ? 1.f : flashT_ / kKillFlashFade;
        SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer_, 14, 12, 90, Uint8(a * kKillFlashAlpha));
        const SDL_FRect all{0.f, 0.f, float(w), float(h)};
        SDL_RenderFillRect(renderer_, &all);
    }
    if (fpb && fpb->alive ? fpFov <= 40 : game_.arsenal().fov() <= 40 && !spectating) {
        const float cx = w * .5f, cy = h * .5f, rad = h * .5f;
        SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
        const SDL_FRect left{0.f, 0.f, cx - rad * sx, float(h)},
            right{cx + rad * sx, 0.f, w - cx - rad * sx, float(h)};
        SDL_RenderFillRect(renderer_, &left);
        SDL_RenderFillRect(renderer_, &right);
        for (int i = 0; i < 4; ++i) {
            const SDL_FRect d{cx - (i % 2 ? 0.f : rad * sx), cy - (i / 2 ? 0.f : rad), rad * sx,
                              rad};
            if (scope_[i]) {
                SDL_RenderTexture(renderer_, scope_[i], nullptr, &d);
            }
        }
        SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
        SDL_RenderLine(renderer_, 0.f, cy, float(w), cy);
        SDL_RenderLine(renderer_, cx, 0.f, cx, float(h));
    }
    if (inGame_ && !showMenu_ && !game_.dead() && !buyMenu_.isOpen() &&
        game_.arsenal().fov() > 40) {
        static ui::CrosshairDyn crossDyn;
        static Uint64 crossLast = 0;
        const Uint64 crossNow = SDL_GetPerformanceCounter();
        const float crossDt = crossLast
                                  ? std::min(.1f, float(double(crossNow - crossLast) /
                                                        double(SDL_GetPerformanceFrequency())))
                                  : 0.f;
        crossLast = crossNow;
        const PlayerState& cp = game_.player();
        crossDyn.update(game_.arsenal().current(), game_.arsenal().shotsFired(), cp.onGround,
                        cp.ducking, std::hypot(cp.velocity[0], cp.velocity[1]), crossDt);
        const float crossScale = std::max(1.f, float(h) / 480.f);
        const int crossSize = settings_.crossAuto ? ui::autoCrossSize(w) : settings_.crossSize;
        const int crossAlpha = settings_.crossTranslucent ? ui::kCrossTranslucentAlpha : 255;
        const Game::LookedAt aimed = game_.lookedAt();
        const bool onEnemy = aimed.enemy && !aimed.name.empty();
        // cl_dynamiccrosshair 1: the spread crosshair (red over an enemy); 0: the sprite, which
        // switches to the weapon's autoaim cell over an enemy
        if (settings_.crossDynamic ||
            !crossSpr_.draw(renderer_, w * .5f, h * .5f, crossScale, settings_.crossColor, crossSize,
                            game_.arsenal().current(), onEnemy, crossAlpha)) {
            ui::drawCrosshair(renderer_, w * .5f, h * .5f, crossScale,
                              onEnemy ? 1 : settings_.crossColor, crossSize, crossDyn.cur,
                              crossDyn.length(), crossAlpha);
        }
    }
    // cl_observercrosshair: the crosshair while watching a living player in first person
    if (inGame_ && !showMenu_ && settings_.crossObserver && fpb && fpb->alive && fpFov > 40) {
        const float crossScale = std::max(1.f, float(h) / 480.f);
        const int crossSize = settings_.crossAuto ? ui::autoCrossSize(w) : settings_.crossSize;
        const int crossAlpha = settings_.crossTranslucent ? ui::kCrossTranslucentAlpha : 255;
        if (settings_.crossDynamic ||
            !crossSpr_.draw(renderer_, w * .5f, h * .5f, crossScale, settings_.crossColor, crossSize,
                            cs::Id::None, false, crossAlpha)) {
            ui::drawCrosshair(renderer_, w * .5f, h * .5f, crossScale, settings_.crossColor,
                              crossSize, 4.f, 5.f, crossAlpha);
        }
    }
    if (inGame_ && !showMenu_) {
        const float fl = game_.flashAmount(), sm = game_.smokeAmount();
        SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
        const SDL_FRect full{0.f, 0.f, float(w), float(h)};
        if (sm > 0.01f) {
            SDL_SetRenderDrawColor(renderer_, 40, 41, 46, Uint8(sm * 245.f));
            SDL_RenderFillRect(renderer_, &full);
        }
        if (fl > 0.01f) {
            SDL_SetRenderDrawColor(renderer_, 255, 255, 255, Uint8(fl * 255.f));
            SDL_RenderFillRect(renderer_, &full);
        }
    }
    red_.track(game_.health());
    red_.draw(renderer_, w, h, float(dt > 0.25 ? 0.25 : dt));
    if (inGame_ && game_.dead() && !showMenu_) {
        drawSpectatorUi(w, h);
    }
    touch_.draw(renderer_);
    if (!buyMenu_.isOpen()) {
        const auto& a = game_.arsenal();
        const auto& eco = game_.economy();
        const bool gun = a.clip() > 0 || a.reserve() > 0;
        const bool melee = a.current() == cs::Id::Knife || a.current() == cs::Id::HEGrenade ||
                           a.current() == cs::Id::Flashbang || a.current() == cs::Id::Smoke;
        hud_.showClock = game_.modeActive();
        if (hud_.showClock) {
            const gm::Phase ph = game_.phase();
            hud_.roundTime = ph == gm::Phase::Live ? game_.phaseTimeLeft()
                             : ph == gm::Phase::Freeze
                                 ? game_.phaseTimeLeft() + game_.modeConfig().roundTime
                                 : 0.f;
        }
        hud_.stretch = sx;
        const bot::Bot* wb = fpb && fpb->alive ? fpb : nullptr;
        if (hudWatch_ != (wb ? wb->id : -1)) {
            hudWatch_ = wb ? wb->id : -1;
            for (int& l : hud_.last) {
                l = -1;
            }
        }
        hud_.showMoney = !wb;
        if (wb) {
            const bool r = wb->remote;
            const cs::Id cu = wb->arsenal.current();
            const bool wm = r ? wb->net.noAmmo
                              : (cu == cs::Id::Knife || cu == cs::Id::HEGrenade ||
                                 cu == cs::Id::Flashbang || cu == cs::Id::Smoke ||
                                 (wb->arsenal.clip() <= 0 && wb->arsenal.reserve() <= 0));
            hud_.draw(renderer_, w, h, float(dt > 0.25 ? 0.25 : dt),
                      r ? wb->net.health : wb->health, r ? wb->net.armor : wb->eco.armor(),
                      r ? wb->net.helmet : wb->eco.helmet(), 0,
                      wm ? -1 : (r ? wb->net.clip : wb->arsenal.clip()),
                      r ? wb->net.reserve : wb->arsenal.reserve());
        } else {
            hud_.draw(renderer_, w, h, float(dt > 0.25 ? 0.25 : dt), game_.health(), eco.armor(),
                      eco.helmet(), game_.money(), gun && !melee ? a.clip() : -1, a.reserve());
        }
    }
    if (inGame_ && !showMenu_ && settings_.radar && !game_.dead() && !game_.freeForAll()) {
        // CS 1.6 radar: living teammates only (no teammates in free-for-all, so it is hidden there)
        std::vector<ui::RadarDot> mates;
        for (const auto& b : game_.bots()) {
            if (b->alive && b->ct == game_.isCT()) {
                mates.push_back({b->origin[0], b->origin[1]});
            }
        }
        radar_.draw(renderer_, w, h, curMap_, p.origin[0], p.origin[1], p.yaw, game_.isCT(), mates, sx);
    }
    pain_.draw(renderer_, w, h, float(dt > 0.25 ? 0.25 : dt));
    if (inGame_ && !showMenu_) {
        killFeed_.draw(renderer_, w, h, float(dt > 0.25 ? 0.25 : dt));
    }
    if (!showMenu_) {
        vgui::draw(w, h, game_);
    }
    buyMenu_.draw(renderer_, w, h, game_, float(dt > 0.25 ? 0.25 : dt));
    if (inGame_ && !showMenu_ && !buyMenu_.isOpen() &&
        (touch_.scoresHeld() || SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_TAB])) {
        std::vector<ui::ScoreRow> rows;
        const bool online = net_.connected();
        const int ping = net_.pingMs();
        for (const Game::Standing& e : game_.standings()) {
            rows.push_back({e.name, e.kills, e.deaths, e.you, e.ct, e.alive, e.bot,
                            e.bot   ? -1
                            : e.you ? (online && net_.mode() == Net::Mode::Client ? ping : 0)
                                    : (online ? ping : -1)});
        }
        ui::ScoreInfo info;
        info.ffa = game_.freeForAll();
        info.classic = game_.modeActive() && !info.ffa;
        info.rounds = !game_.modeActive() || game_.modeConfig().mode != gm::Mode::TeamDeathmatch;
        info.modeName = game_.modeActive() ? gm::name(game_.modeConfig().mode) : "Deathmatch";
        info.round = game_.roundNumber();
        info.winsT = game_.teamWins(false);
        info.winsCT = game_.teamWins(true);
        ui::drawScoreboard(renderer_, w, h, sx, rows, info);
    }
    if (inGame_) {
        chat_.draw(renderer_, w, h);
        drawSpeakers(w, h);
    }
    if (boxed) {
        SDL_SetRenderClipRect(renderer_, nullptr);
        SDL_SetRenderViewport(renderer_, nullptr);
    }
    SDL_RenderPresent(renderer_);
}

static void loadMenuTheme(const std::string& assets) {
    retro::resetTheme();
    size_t n = 0;
    void* d = gfs::load((assets + "menu.cfg").c_str(), &n);
    if (!d) {
        return;
    }
    const int set = retro::loadTheme(std::string(static_cast<const char*>(d), n));
    SDL_free(d);
    retro::loadScheme(assets + "resource/TrackerScheme.res");
    static int last = -1;
    if (set != last) {
        SDL_Log("menu.cfg: %d colours", set);
        last = set;
    }
}

void Engine::drawWorld(int w, int h) {

    const ui::Res& rs = ui::kRes[std::clamp(settings_.res, 0, ui::kNumRes - 1)];
    int rw = rs.w > 0 ? rs.w : w, rh = rs.h > 0 ? rs.h : h;
    if (nativeW_ > 0) {
        rw = std::min(rw, std::max(nativeW_, w));
        rh = std::min(rh, std::max(nativeH_, h));
    }
    if (!gpu_.ready() && rh > 360) {
        rw = rw * 360 / rh;
        rh = 360;
    }

    const int ih = std::max(rh, 1);
    int iw = settings_.aspect == 1 ? std::max(rw, 1) : (ih * 4 + 1) / 3;

    int ox = 0, oy = 0, ow = w, oh = h;
    if (!settings_.stretch && w > 0 && h > 0) {
        if (w * ih >= h * iw) {
            ow = h * iw / ih;
            ox = (w - ow) / 2;
        } else {
            oh = w * ih / iw;
            oy = (h - oh) / 2;
        }
    }
    gpu_.setOutputOrigin(ox, oy);
    outX_ = ox, outY_ = oy, outW_ = ow, outH_ = oh;
    const PlayerState& p = game_.player();
    const cs::Vec3 punch = game_.viewPunch();
    wr::Camera cam{{p.origin[0], p.origin[1], p.origin[2] + game_.viewHeight()},
                   (showMenu_ && !inGame_) ? 0.f : p.pitch + punch.x,
                   ((showMenu_ && !inGame_) ? p.yaw + menuSpin_ : p.yaw + punch.y),
                   punch.z,
                   float(game_.arsenal().fov())};
    if (inGame_ && !game_.dead()) {
        float so[3];
        game_.cameraShakeOffset(so);
        for (int i = 0; i < 3; ++i) {
            cam.eye[i] += so[i];
        }
    }
    if (game_.dead() && inGame_) {
        deathCam(cam);
    }

    const float k = 0.01745329252f;
    // The chosen FOV replaces the normal 90 only; scope zoom stays as it is.
    if (cam.fov == 90.f) {
        cam.fov = float(ui::kFovs[std::clamp(settings_.fov, 0, ui::kNumFovs - 1)]);
    }
    cam.fov = 2.f * std::atan(std::tan(cam.fov * 0.5f * k) * (float(iw) / ih) / (4.f / 3.f)) / k;
    if (!(showMenu_ && mainMenu_.previewModel() >= 0)) {
        playerView_.setWeapon(cs::name(game_.arsenal().current()));
    }
    collectActors();
    worldCam_ = cam;
    worldCamOk_ = true;
    if (gpu_.ready()) {

        meshItems_.clear();
        playerView_.collect(game_.map(), actors_, cam, float(iw) / float(ih), meshItems_);
        if (!showMenu_) {
            brassView_.collect(cam, game_.casings(), vmLight_, meshItems_);
        }
        if (inGame_) {
            dropView_.collect(game_.map(), cam, game_.drops(), meshItems_);
            dropView_.collect(game_.map(), cam, game_.nadeBodies(), meshItems_);
            dropView_.collect(game_.map(), cam, game_.bombBody(), meshItems_);
        }
        gpu_.setMap(game_.map());
        {
            const float lvl =
                (inGame_ && !showMenu_ && !game_.dead()) ? viewModel_.flashLevel() : 0.f;
            float bp[3], bl = 0.f;
            if (inGame_ && game_.blastLight(bp, bl)) {
                const float col[3] = {1.0f * bl, 0.55f * bl, 0.2f * bl};
                gpu_.setDlight(bp, 380.f, col);
            } else if (lvl > 0.f) {
                float f[3], r[3], u[3];
                vm::angleVectors(cam.pitch, cam.yaw, cam.roll, f, r, u);
                const float pos[3] = {cam.eye[0] + f[0] * 28.f + u[0] * -4.f,
                                      cam.eye[1] + f[1] * 28.f + u[1] * -4.f,
                                      cam.eye[2] + f[2] * 28.f + u[2] * -4.f};
                const float col[3] = {1.0f * lvl, 0.82f * lvl, 0.55f * lvl};
                gpu_.setDlight(pos, 100.f + float(dlSeed_++ & 31), col);
            } else {
                const float z[3] = {0, 0, 0};
                gpu_.setDlight(z, 0.f, z);
            }
        }
        SDL_FlushRenderer(renderer_);
        gpu_.render(cam, ow, oh, iw, ih, &game_.decals(), &game_.puffs(), meshItems_);
        return;
    }
    worldFb_.resize(iw, ih);
    wr::render(*game_.map(), cam, worldFb_, &sky_, &game_.decals(), &decalTex_, &game_.puffs(),
               &puffSpr_);
    playerView_.render(game_.map(), actors_, cam, worldFb_);
    {
        const float lvl = (inGame_ && !showMenu_ && !game_.dead()) ? viewModel_.flashLevel() : 0.f;
        float bp[3], bl = 0.f;
        if (inGame_ && game_.blastLight(bp, bl)) {
            const float col[3] = {1.0f * bl, 0.55f * bl, 0.2f * bl};
            wr::addDlight(worldFb_, cam, bp, 380.f, col);
        } else if (lvl > 0.f) {
            float f[3], r[3], u[3];
            vm::angleVectors(cam.pitch, cam.yaw, cam.roll, f, r, u);
            const float pos[3] = {cam.eye[0] + f[0] * 28.f + u[0] * -4.f,
                                  cam.eye[1] + f[1] * 28.f + u[1] * -4.f,
                                  cam.eye[2] + f[2] * 28.f + u[2] * -4.f};
            const float col[3] = {1.0f * lvl, 0.82f * lvl, 0.55f * lvl};
            wr::addDlight(worldFb_, cam, pos, 100.f + float(dlSeed_++ & 31), col);
        }
    }
    if (!worldTex_ || worldTexW_ != iw || worldTexH_ != ih) {
        if (worldTex_) {
            SDL_DestroyTexture(worldTex_);
        }
        worldTex_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32,
                                      SDL_TEXTUREACCESS_STREAMING, iw, ih);
        if (worldTex_) {
            SDL_SetTextureScaleMode(worldTex_, SDL_SCALEMODE_NEAREST);
        }
        worldTexW_ = iw;
        worldTexH_ = ih;
    }
    if (!worldTex_) {
        return;
    }
    SDL_UpdateTexture(worldTex_, nullptr, worldFb_.px.data(), iw * 4);
    const SDL_FRect dst{float(ox), float(oy), float(ow), float(oh)};
    SDL_RenderTexture(renderer_, worldTex_, nullptr, &dst);
}

static SDL_EnumerationResult collectMapFile(void* ud, const char*, const char* fname) {
    const std::string f = fname ? fname : "";
    if (f.size() > 4 && (f.compare(f.size() - 4, 4, ".glb") == 0 || f.compare(f.size() - 4, 4, ".bsp") == 0)) {
        static_cast<std::vector<std::string>*>(ud)->push_back(f.substr(0, f.size() - 4));
    }
    return SDL_ENUM_CONTINUE;
}

void Engine::scanMaps() {
    maps_.clear();
    SDL_EnumerateDirectory((assets_ + "maps/").c_str(), collectMapFile, &maps_);
    size_t n = 0;
    void* d = SDL_LoadFile((assets_ + "maps/maps.txt").c_str(), &n);
    if (d) {
        std::string line;
        const std::string all(static_cast<const char*>(d), n);
        SDL_free(d);
        for (size_t i = 0; i <= all.size(); ++i) {
            if (i == all.size() || all[i] == '\n') {
                while (!line.empty() &&
                       (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
                    line.pop_back();
                }
                size_t st = line.find_first_not_of(" \t");
                if (st != std::string::npos && line[st] != '#') {
                    maps_.push_back(line.substr(st));
                }
                line.clear();
            } else {
                line += all[i];
            }
        }
    }
    if (!curMap_.empty()) {
        maps_.push_back(curMap_);
    }
    std::sort(maps_.begin(), maps_.end());
    maps_.erase(std::unique(maps_.begin(), maps_.end()), maps_.end());
    SDL_Log("maps: %zu available", maps_.size());
}

void Engine::buildStandIns() {
    actors_.clear();
    standIns_.clear();
    if (game_.map()) {
        int count[2] = {0, 0};
        for (const map::Spawn& sp : game_.map()->spawns()) {
            const float mn[3] = {-16, -16, -36}, mx[3] = {16, 16, 36};
            const float a[3] = {sp.origin[0], sp.origin[1], sp.origin[2] + 36},
                        b[3] = {a[0], a[1], a[2] - 4096};
            const SweepResult r = sweepWorld(game_.world(), a, b, mn, mx);
            const float dx = r.endpos[0] - game_.player().origin[0],
                        dy = r.endpos[1] - game_.player().origin[1];
            if (dx * dx + dy * dy < 48.f * 48.f) {
                continue;
            }
            standIns_.push_back({{r.endpos[0], r.endpos[1], r.endpos[2]},
                                 sp.yaw,
                                 (sp.ct ? 4 : 0) + count[sp.ct]++ % 4});
        }
    }
    standInsMaster_ = standIns_;
}

void Engine::setStandIns(bool on) {
    standIns_ = on ? standInsMaster_ : std::vector<pv::Actor>{};
    std::vector<Target> t;
    for (const pv::Actor& x : standIns_) {
        t.push_back({{x.pos[0], x.pos[1], x.pos[2]}, x.yaw, x.model >= 4});
    }
    game_.setTargets(std::move(t));
    hp_.assign(standIns_.size(), 100);
}

void Engine::animateBots(float dt) {
    std::map<int, BotAnim> keep;
    for (const auto& bp : game_.bots()) {
        const bot::Bot& b = *bp;
        auto it = botAnim_.find(b.id);
        BotAnim ba = it != botAnim_.end() ? it->second : BotAnim{};
        if (it == botAnim_.end()) {
            ba.hp = b.health;
            ba.shots = b.shotsFired;
            ba.alive = b.alive;
        }
        pv::Actor& a = ba.a;
        {
            const float al = float(std::min(1.0, std::max(0.0, accum_ / kTick)));
            const float jump =
                std::hypot(b.origin[0] - b.prevOrigin[0], b.origin[1] - b.prevOrigin[1]) +
                std::fabs(b.origin[2] - b.prevOrigin[2]);
            const bool blend = b.alive && !b.remote && jump < 48.f;
            for (int i = 0; i < 3; ++i) {
                a.pos[i] =
                    blend ? b.prevOrigin[i] + (b.origin[i] - b.prevOrigin[i]) * al : b.origin[i];
            }
            float dy = b.yaw - b.prevYaw;
            while (dy > 180.f) {
                dy -= 360.f;
            }
            while (dy < -180.f) {
                dy += 360.f;
            }
            a.yaw = blend ? b.prevYaw + dy * al : b.yaw;
            a.pitch = blend ? b.prevPitch + (b.pitch - b.prevPitch) * al : b.pitch;
        }
        a.model = b.model;
        a.weapon = b.weapon;
        if (!b.alive) {
            if (ba.alive) {
                ba.alive = false;
                a.variant = (a.variant + 1) % 3;
                playerView_.play(a, b.ducking ? pv::Action::CrouchDeath : pv::Action::Death);
            } else {
                a.time += dt;
            }
        } else {
            if (!ba.alive) {
                ba.alive = true;
                ba.hp = b.health;
                playerView_.play(a, pv::Action::Idle);
            }
            const float spd = b.speed2D();
            if (b.health < ba.hp) {
                a.variant = pv::PlayerView::flinchVariant(b.lastHitGroup, int(a.variant + 1));
                ba.flinch = playerView_.flinchDuration(a);
                playerView_.play(a, pv::Action::Flinch);
            }
            a.gaitTime += dt;
            ba.hp = b.health;
            bool freshShot = false;
            if (b.shotsFired != ba.shots) {
                ba.shots = b.shotsFired;
                ba.shoot = 0.25f;
                freshShot = true;
            }
            a.ducking = b.ducking;
            a.move = spd > 150.f ? 2 : spd > 20.f ? 1 : 0;
            pv::Action want = pv::Action::Idle;
            {
                a.gait = b.ducking ? (spd > 20.f ? pv::Action::CrouchRun : pv::Action::Crouch)
                         : spd > 150.f ? pv::Action::Run
                         : spd > 20.f  ? pv::Action::Walk
                                       : pv::Action::Idle;
            }
            if (ba.flinch > 0.f) {
                want = pv::Action::Flinch;
            } else if (!b.onGround && b.velocity[2] > 120.f && !b.ducking) {
                want = pv::Action::Jump;
            } else if (b.ducking) {
                want = spd > 20.f ? pv::Action::CrouchRun : pv::Action::Crouch;
            } else if (spd > 150.f) {
                want = pv::Action::Run;
            } else if (spd > 20.f) {
                want = pv::Action::Walk;
            } else if (b.reloadingNow()) {
                want = pv::Action::Reload;
            } else if (ba.shoot > 0.f) {
                want = pv::Action::Shoot;
            }
            if (ba.shoot > 0.f && ba.flinch <= 0.f && want != pv::Action::Jump &&
                want != pv::Action::Reload) {
                want = pv::Action::Shoot;
            }
            ba.flinch = std::max(0.f, ba.flinch - dt);
            ba.shoot = std::max(0.f, ba.shoot - dt);
            if (want != a.action || (want == pv::Action::Shoot && freshShot)) {
                playerView_.play(a, want);
            } else {
                a.time += dt;
            }
        }
        keep[b.id] = ba;
    }
    botAnim_.swap(keep);

    game_.clearActorPoses();
    if (const mdl::Model* hm = game_.hitModel()) {
        std::vector<mdl::Mat34> bones;
        for (const auto& kv : botAnim_) {
            if (kv.second.alive && playerView_.poseReference(*hm, kv.second.a, bones)) {
                game_.setActorPose(kv.first, bones, kv.second.a.pos, kv.second.a.yaw);
            }
        }
    }
}

void Engine::deathCam(wr::Camera& cam) {
    constexpr float kHold = 2.5f, kBack = 90.f, kUp = 28.f, kDeg = 57.2957795f,
                    kRad = 0.01745329252f;
    if (!selfWasDead_) {
        collectActors();
    }
    const float t = game_.deadFor();
    const bot::Bot* kb = nullptr;
    if (game_.joinWait() > 0.f && !specManual_) {
        specCycle(+1);
    }
    if (specManual_) {
        kb = game_.botManager().byId(specId_);
        if (!kb || !kb->alive) {
            specCycle(+1);
            kb = specManual_ ? game_.botManager().byId(specId_) : nullptr;
        }
    } else if (t >= kHold) {
        kb = game_.killerBot();
    }
    if (kb && !kb->alive) {
        kb = nullptr;
    }
    specName_ = kb ? kb->name : std::string();
    specFpId_ = kb ? kb->id : -1;
    if (kb) {
        cam.eye[0] = kb->origin[0];
        cam.eye[1] = kb->origin[1];
        cam.eye[2] = kb->origin[2] + kb->eyeHeight();
        cam.yaw = kb->yaw;
        cam.pitch = kb->pitch;
        cam.roll = 0.f;
        cam.fov = float(kb->remote ? kb->net.fov : kb->arsenal.fov());
        return;
    }
    float focus[3], yaw;
    if (kb) {
        for (int i = 0; i < 3; ++i) {
            focus[i] = kb->origin[i];
        }
        focus[2] += 24.f;
        yaw = kb->yaw;
    } else {
        for (int i = 0; i < 3; ++i) {
            focus[i] = selfBody_.pos[i];
        }
        yaw = selfBody_.yaw;
    }
    const float ease = kb || specManual_ ? 1.f : 1.f - std::exp(-4.f * t);
    const float back = kBack * ease, up = kUp * ease + (kb ? 6.f : 0.f);
    const float cy = std::cos(yaw * kRad), sy = std::sin(yaw * kRad);

    float to[3] = {focus[0] - cy * back, focus[1] - sy * back, focus[2] + up};
    float from[3] = {focus[0], focus[1], focus[2]};
    game_.clipCamera(from, to);

    const float dx = focus[0] - to[0], dy = focus[1] - to[1], dz = focus[2] - to[2];
    const float flat = std::sqrt(dx * dx + dy * dy);
    cam.eye[0] = to[0];
    cam.eye[1] = to[1];
    cam.eye[2] = to[2];
    cam.yaw = flat > 1e-3f ? std::atan2(dy, dx) * kDeg : yaw;
    cam.pitch = -std::atan2(dz, flat > 1e-3f ? flat : 1e-3f) * kDeg;
    cam.roll = 0.f;
}

void Engine::collectActors() {
    actors_ = standIns_;
    if (game_.dead() && inGame_) {
        const PlayerState& p = game_.player();
        if (!selfWasDead_) {
            selfWasDead_ = true;
            selfBody_ = pv::Actor{};
            selfBody_.variant = int(game_.deaths()) % 3;
            for (int i = 0; i < 3; ++i) {
                selfBody_.pos[i] = p.origin[i];
            }
            selfBody_.yaw = p.yaw;
            playerView_.play(selfBody_, p.ducking ? pv::Action::CrouchDeath : pv::Action::Death);
        }
        selfBody_.model = playerModel_;
        selfBody_.weapon = "knife";
        if (game_.joinWait() <= 0.f) {
            actors_.push_back(selfBody_);
        }
    } else {
        selfWasDead_ = false;
        specManual_ = false;
        specId_ = -1;
        specFpId_ = -1;
        specName_.clear();
    }
    for (const auto& kv : botAnim_) {
        if (game_.dead() && kv.first == specFpId_) {
            continue;
        }
        actors_.push_back(kv.second.a);
    }
}

void Engine::drawTopDown(int w, int h) {

    const PlayerState& p = game_.player();
    const float sc = 0.5f;
    auto sx = [&](float x) { return w * 0.5f + (x - p.origin[0]) * sc; };
    auto sy = [&](float y) { return h * 0.5f - (y - p.origin[1]) * sc; };
    for (const Box& b : game_.world().boxes) {
        if (b.mn[2] < -1) {
            continue;
        }
        SDL_FRect r{sx(b.mn[0]), sy(b.mx[1]), (b.mx[0] - b.mn[0]) * sc, (b.mx[1] - b.mn[1]) * sc};
        int shade = 70 + int(b.mx[2]);
        SDL_SetRenderDrawColor(renderer_, shade > 255 ? 255 : shade, 90, 110, 255);
        SDL_RenderFillRect(renderer_, &r);
    }
    for (const auto& b : game_.bots()) {
        SDL_FRect r{sx(b->origin[0]) - 8, sy(b->origin[1]) - 8, 16, 16};
        SDL_SetRenderDrawColor(renderer_, b->ct ? 70 : 220, 70, b->ct ? 220 : 60, 255);
        SDL_RenderFillRect(renderer_, &r);
    }
    SDL_FRect me{sx(p.origin[0]) - 8, sy(p.origin[1]) - 8, 16, 16};
    SDL_SetRenderDrawColor(renderer_, 230, 180, 60, 255);
    SDL_RenderFillRect(renderer_, &me);
    float fx = std::cos(p.yaw * 0.0174533f), fy = std::sin(p.yaw * 0.0174533f);
    SDL_RenderLine(renderer_, sx(p.origin[0]), sy(p.origin[1]), sx(p.origin[0]) + fx * 24,
                   sy(p.origin[1]) - fy * 24);
}

static gm::Config netCfgToConfig(const Net::CfgMsg& m) {
    gm::Config c;
    c.mode = gm::modeFromIndex(m.mode);
    c.perTeam = m.perTeam;
    c.dmPlayers = m.dmPlayers;
    c.winRounds = m.winRounds;
    c.fragLimit = m.fragLimit;
    c.timeLimit = m.timeLimit;
    c.freezeTime = m.freezeTime;
    c.roundTime = m.roundTime;
    c.endDelay = m.endDelay;
    c.matchEndDelay = m.matchEndDelay;
    c.startMoney = m.startMoney;
    c.friendlyFire = m.friendlyFire != 0;
    c.botKnivesOnly = m.botKnives != 0;
    c.clamp();
    return c;
}

bool Engine::switchMap(const std::string& name) {
    if (name.empty() || name == curMap_ ||
        std::find(maps_.begin(), maps_.end(), name) == maps_.end()) {
        return false;
    }
    const std::string old = curMap_;
    if (game_.changeMap(assets_, name)) {
        curMap_ = name;
    } else {
        game_.changeMap(assets_, old);
    }
    gpu_.markMapDirty();
    buildStandIns();
    botAnim_.clear();
    mainMenu_.setMaps(maps_, curMap_);
    return curMap_ == name;
}

void Engine::applyNetCfg(const Net::CfgMsg& m) {
    netCfg_ = m;
    hasNetCfg_ = true;
    if (!inGame_) {
        return;
    }
    switchMap(m.map);
    botAnim_.clear();
    game_.setNoBots(true);
    game_.setNetRole(2);
    game_.startMatch(netCfgToConfig(m), settings_.ct, settings_.botSkill);
    {
        float y;
        if (game_.takeSpawnYaw(y)) {
            input_.setAngles(y, 0);
        }
    }
    buyMenu_.close();
}

void Engine::joinServer(const std::string& ip, int port) {
    net_.setLocal(settings_.ct, (settings_.ct ? 4 : 0) + settings_.model);
    std::string err;
    hasNetCfg_ = false;
    if (net_.connect(ip, port, settings_.name, err)) {
        joinPending_ = true;
    } else {
        mainMenu_.setStatus("Could not connect: " + err);
    }
}

void Engine::joinUpdate() {
    if (findJoin_) {
        if (!net_.found().empty()) {
            findJoin_ = false;
            const Net::Server s = net_.found()[0];
            joinServer(s.ip, s.port);
        } else if (!net_.scanning()) {
            findJoin_ = false;
            if (!mainMenu_.lanRouter()) {
                joinServer("192.168.43.1", Net::kGamePort);
            }
        }
    }
    if (!joinPending_) {
        return;
    }
    if (net_.mode() != Net::Mode::Client) {
        joinPending_ = false;
        return;
    }
    if (!net_.connected()) {
        return;
    }
    {
        Net::CfgMsg m;
        while (net_.popCfg(m)) {
            netCfg_ = m;
            hasNetCfg_ = true;
        }
    }
    if (!hasNetCfg_) {
        return;
    }
    joinPending_ = false;
    int ct = 0, t = 0;
    for (const Net::Player& q : net_.players()) {
        if (q.id != net_.selfId()) {
            ++(q.ct ? ct : t);
        }
    }
    if (ct != t) {
        settings_.ct = ct < t;
    }
    mainMenu_.show(settings_.ct, settings_.model);
    forceRestart_ = true;
    runMenu(MainMenu::Action::NewGame);
}

void Engine::leaveSession() {
    joinPending_ = false;
    joinHidden_ = false;
    game_.spectateFor(0.f);
    netActor_.clear();
    hasNetCfg_ = false;
    sentMatch_ = 0;
    game_.removeAllRemotes();
    game_.setNetOut(false);
    game_.setNetRole(0);
    game_.setNoBots(false);
}

void Engine::netSync(float dt) {
    const bool conn = net_.connected();
    if (wasNet_ && !conn) {
        leaveSession();
        if (inGame_) {
            inGame_ = false;
            botAnim_.clear();
            selfWasDead_ = false;
            setStandIns(true);
            chat_.closeBox();
            loadMenuTheme(assets_);
            mainMenu_.setInGame(false);
            mainMenu_.show(settings_.ct, settings_.model);
            showMenu_ = true;
        }
        const std::string st = net_.status();
        mainMenu_.setStatus(st.empty() ? std::string("Connection lost") : st);
    }
    wasNet_ = conn;
    game_.setNetRole(!net_.connected() ? 0 : net_.mode() == Net::Mode::Host ? 1 : 2);
    game_.setNetId(net_.selfId());
    if (net_.connected() && net_.mode() == Net::Mode::Client) {
        Net::CfgMsg m;
        while (net_.popCfg(m)) {
            applyNetCfg(m);
        }
    }
    if (!net_.connected() || !inGame_) {
        game_.setNetOut(false);
        if (!net_.connected()) {
            netActor_.clear();
        }
        return;
    }
    const PlayerState& p = game_.player();
    Net::State s;
    for (int i = 0; i < 3; ++i) {
        s.o[i] = p.origin[i];
        s.v[i] = p.velocity[i];
    }
    s.yaw = p.yaw;
    s.pitch = p.pitch;
    s.flags = (unsigned char)((p.ducking ? Net::State::kDuck : 0) |
                              (p.onGround ? Net::State::kGround : 0) |
                              (game_.dead() ? 0 : Net::State::kAlive));
    std::snprintf(s.weapon, sizeof s.weapon, "%s", cs::name(game_.arsenal().current()));
    {
        const cs::Arsenal& ar = game_.arsenal();
        const cs::Id cur = ar.current();
        const bool melee = cur == cs::Id::Knife || cur == cs::Id::HEGrenade ||
                           cur == cs::Id::Flashbang || cur == cs::Id::Smoke;
        s.health = (unsigned char)std::clamp(game_.health(), 0, 255);
        s.armor = (unsigned char)std::clamp(game_.economy().armor(), 0, 255);
        s.clip = (unsigned char)std::clamp(ar.clip(), 0, 255);
        s.reserve = (unsigned char)std::clamp(ar.reserve(), 0, 255);
        s.fov = (unsigned char)std::clamp(ar.fov(), 1, 255);
        s.flags |=
            (unsigned char)((ar.reloading() ? Net::State::kReloading : 0) |
                            ((melee || (ar.clip() <= 0 && ar.reserve() <= 0)) ? Net::State::kNoAmmo
                                                                              : 0) |
                            (game_.economy().helmet() ? Net::State::kHelmet : 0));
    }
    net_.setLocalState(s);
    if (joinHidden_ && game_.joinWait() <= 0.f && (joinReadyT_ += dt) > 0.5f) {
        joinHidden_ = false;
        net_.setReady(true);
    }

    std::map<int, bool> present;
    for (const Net::Player& q : net_.players()) {
        if (q.id == net_.selfId()) {
            continue;
        }
        if (!q.ready) {
            continue;
        }
        present[q.id] = true;
        auto it = netActor_.find(q.id);
        if (it != netActor_.end() && (!game_.botManager().byId(it->second.actor) ||
                                      it->second.ct != q.ct || it->second.model != q.model)) {
            game_.removeRemote(it->second.actor);
            netActor_.erase(it);
            it = netActor_.end();
        }
        if (!q.hasState) {
            continue;
        }
        if (it == netActor_.end()) {
            bot::Bot* b = game_.addRemote(q.ct, q.name, q.model);
            if (!b) {
                continue;
            }
            NetActor na;
            na.actor = b->id;
            na.ct = q.ct;
            na.model = q.model;
            it = netActor_.emplace(q.id, na).first;
        }
        NetActor& na = it->second;
        const bot::Bot* b = game_.botManager().byId(na.actor);
        if (!b) {
            continue;
        }

        if (q.stSeq != na.lastSeq) {
            na.lastSeq = q.stSeq;
            netinterp::Sample sm;
            sm.t = q.stMs / 1000.0;
            for (int i = 0; i < 3; ++i) {
                sm.o[i] = q.st.o[i];
                sm.v[i] = q.st.v[i];
            }
            sm.yaw = q.st.yaw;
            sm.pitch = q.st.pitch;
            sm.flags = q.st.flags;
            std::memcpy(sm.weapon, q.st.weapon, sizeof sm.weapon);
            sm.weapon[sizeof sm.weapon - 1] = 0;
            sm.health = q.st.health;
            sm.armor = q.st.armor;
            sm.clip = q.st.clip;
            sm.reserve = q.st.reserve;
            sm.fov = q.st.fov;
            if (q.st.sendMs) {
                na.buf.pushStamped(q.st.sendMs / 1000.0, q.stMs / 1000.0, sm);
            } else {
                na.buf.push(sm);
            }
        }
        netinterp::Sample cur;
        if (!na.buf.sample(double(SDL_GetTicks()) / 1000.0 - na.buf.delay(), cur)) {
            continue;
        }
        game_.setRemoteState(na.actor, cur.o, cur.v, cur.yaw, cur.pitch,
                             (cur.flags & Net::State::kDuck) != 0,
                             (cur.flags & Net::State::kGround) != 0, cur.weapon,
                             (cur.flags & Net::State::kAlive) != 0);
        game_.setRemoteVitals(na.actor, cur.health, cur.armor,
                              (cur.flags & Net::State::kHelmet) != 0, cur.clip, cur.reserve,
                              (cur.flags & Net::State::kNoAmmo) != 0, cur.fov,
                              (cur.flags & Net::State::kReloading) != 0);
    }
    for (auto it = netActor_.begin(); it != netActor_.end();) {
        if (!present.count(it->first)) {
            game_.removeRemote(it->second.actor);
            it = netActor_.erase(it);
        } else {
            ++it;
        }
    }

    game_.setNetOut(true);
    auto actorOf = [&](int netId) {
        if (netId == net_.selfId()) {
            return kActorPlayer;
        }
        auto f = netActor_.find(netId);
        return f == netActor_.end() ? -1 : f->second.actor;
    };
    auto netIdOf = [&](int actor) {
        if (actor == kActorPlayer) {
            return net_.selfId();
        }
        for (const auto& kv : netActor_) {
            if (kv.second.actor == actor) {
                return kv.first;
            }
        }
        return -1;
    };
    for (const Game::NetShot& s : game_.takeNetShots()) {
        Net::Shot m;
        m.weapon = (unsigned char)s.weapon;
        for (int i = 0; i < 3; ++i) {
            m.o[i] = s.o[i];
            m.f[i] = s.f[i];
        }
        net_.sendShot(m);
    }
    for (const Game::NetHit& h : game_.takeNetHits()) {
        const int v = netIdOf(h.victim);
        if (v < 0) {
            continue;
        }
        Net::Hit m;
        m.other = v;
        m.dmg = h.dmg;
        m.hitgroup = (unsigned char)std::clamp(h.hitgroup, 0, 255);
        m.weapon = (unsigned char)h.weapon;
        net_.sendHit(m);
    }
    {
        int from;
        Net::Shot s;
        while (net_.popShot(from, s)) {
            const int a = actorOf(from);
            if (a > 0) {
                game_.remoteShot(a, cs::Id(s.weapon), s.o, s.f);
            }
        }
    }
    {
        Net::Hit h;
        while (net_.popHit(h)) {
            const int a = actorOf(h.other);
            if (a > 0) {
                game_.netHitMe(a, h.dmg, h.hitgroup, cs::Id(h.weapon));
            }
        }
    }
    for (const Game::NetNade& n : game_.takeNetNades()) {
        Net::NadeMsg m;
        m.kind = n.boom ? 1 : 0;
        m.weapon = (unsigned char)n.id;
        m.drop = n.drop ? 1 : 0;
        m.uid = n.uid;
        m.age = n.age;
        for (int i = 0; i < 3; ++i) {
            m.pos[i] = n.pos[i];
            m.fwd[i] = n.fwd[i];
        }
        net_.sendNade(m);
    }
    {
        int from;
        Net::NadeMsg m;
        float delay;
        while (net_.popNade(from, m, delay)) {
            const int a = actorOf(from);
            if (a <= 0) {
                continue;
            }
            if (m.weapon == 0 || m.weapon >= unsigned(cs::Id::Count)) {
                continue;
            }
            Game::NetNade n{};
            n.boom = m.kind == 1;
            n.id = cs::Id(m.weapon);
            n.uid = m.uid;
            n.age = m.age;
            n.drop = m.drop != 0;
            for (int i = 0; i < 3; ++i) {
                n.pos[i] = m.pos[i];
                n.fwd[i] = m.fwd[i];
            }
            game_.netNadeIn(a, n, delay);
        }
    }
    {
        Net::Kill k;
        while (net_.popKill(k)) {
            const int v = actorOf(k.victim);
            if (v > 0) {
                game_.netKill(k.killer < 0 ? -1 : actorOf(k.killer), v, cs::Id(k.weapon),
                              k.headshot);
            }
        }
    }

    if (net_.mode() == Net::Mode::Host) {
        if (game_.matchSerial() != sentMatch_) {
            sentMatch_ = game_.matchSerial();
            const gm::Config& c = game_.modeConfig();
            Net::CfgMsg m;
            m.mode = (unsigned char)int(c.mode);
            m.perTeam = (unsigned char)c.perTeam;
            m.dmPlayers = (unsigned char)c.dmPlayers;
            m.friendlyFire = c.friendlyFire;
            m.botKnives = c.botKnivesOnly;
            m.winRounds = c.winRounds;
            m.fragLimit = c.fragLimit;
            m.startMoney = c.startMoney;
            m.timeLimit = c.timeLimit;
            m.freezeTime = c.freezeTime;
            m.roundTime = c.roundTime;
            m.endDelay = c.endDelay;
            m.matchEndDelay = c.matchEndDelay;
            std::snprintf(m.map, sizeof m.map, "%s", curMap_.c_str());
            net_.sendCfg(m);
        }
        for (const Game::NetRound& r : game_.takeNetRound()) {
            Net::RoundMsg m;
            m.phase = (unsigned char)r.phase;
            m.clock = r.clock;
            m.winner = (signed char)r.winner;
            m.round = r.round;
            m.wins[0] = r.wins[0];
            m.wins[1] = r.wins[1];
            m.phaseT = r.phaseT;
            std::snprintf(m.banner, sizeof m.banner, "%s", r.banner.c_str());
            net_.sendRound(m, !r.clock);
        }
    } else {
        Net::RoundMsg m;
        while (net_.popRound(m)) {
            Game::NetRound r;
            r.phase = m.phase;
            r.winner = m.winner;
            r.clock = m.clock != 0;
            r.round = m.round;
            r.wins[0] = m.wins[0];
            r.wins[1] = m.wins[1];
            r.phaseT = m.phaseT;
            r.banner = m.banner;
            game_.netRoundIn(r);
        }
    }
    for (const Game::NetDrop& d : game_.takeNetDrops()) {
        Net::DropMsg m;
        m.kind = d.taken ? 1 : 0;
        m.uid = d.uid;
        m.weapon = (unsigned char)d.id;
        m.clip = (short)d.clip;
        m.reserve = (short)d.reserve;
        m.yaw = d.yaw;
        for (int i = 0; i < 3; ++i) {
            m.pos[i] = d.pos[i];
            m.vel[i] = d.vel[i];
        }
        net_.sendDrop(m);
    }
    {
        Net::DropMsg m;
        while (net_.popDrop(m)) {
            if (m.kind == 1) {
                game_.netDropTaken(m.uid);
            } else if (m.weapon > 0 && m.weapon < unsigned(cs::Id::Count)) {
                game_.netDropCreate(m.uid, cs::Id(m.weapon), m.clip, m.reserve, m.pos, m.vel,
                                    m.yaw);
            }
        }
    }
}

void Engine::shutdown() {
    net_.stop();
    audio_.shutdown();
    if (worldTex_) {
        SDL_DestroyTexture(worldTex_);
    }
    gpu_.shutdown();
    buyMenu_.shutdown();
    killFeed_.shutdown();
    vgui::shutdown();
    pain_.shutdown();
    red_.shutdown();
    if (previewTex_) {
        SDL_DestroyTexture(previewTex_);
    }
    hud_.shutdown();
    for (auto* t : scope_) {
        if (t) {
            SDL_DestroyTexture(t);
        }
    }
    viewModel_.unload();
    brassView_.unload();
    dropView_.unload();
    if (renderer_) {
        SDL_DestroyRenderer(renderer_);
    }
    if (window_) {
        SDL_DestroyWindow(window_);
    }
    SDL_Quit();
}
