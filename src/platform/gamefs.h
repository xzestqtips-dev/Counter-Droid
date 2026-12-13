#pragma once
// Game folder: files placed there replace the ones packed in the APK (skins: weapon / player models, sounds, sprites, HUD icons, ...).
// Android: Android/media/com.cs.droid/ (fallback Android/data/com.cs.droid/files/)        Desktop: <pref path>/game/
// A file is looked up with the same relative path it has in assets/ (e.g. models/v_ak47.mdl). Missing there -> the packed one is used.
// Header-only, so tools that do not call init() simply read the packed files.
#include <SDL3/SDL.h>
#include <string>

namespace gfs {
inline std::string& root() { static std::string r; return r; }   // prefix the engine puts in front of asset paths ("" on Android)
inline std::string& dir() { static std::string d; return d; }    // game folder with trailing '/', empty = off

inline void* load(const char* path, size_t* n) {
    const std::string& d = dir();
    if (!d.empty() && path && *path) {
        const std::string p = path, &r = root();
        if (p.compare(0, r.size(), r) == 0 && (!r.empty() || p[0] != '/')) {
            void* o = SDL_LoadFile((d + p.substr(r.size())).c_str(), n);
            if (o) return o;
        }
    }
    return SDL_LoadFile(path, n);
}

inline void init(const std::string& assetsRoot) {
    root() = assetsRoot;
    std::string d;
#ifdef __ANDROID__
    // Preferred: Android/media/<package>/ (any file manager and Termux can open it, no permission needed). Android/data/<package>/files/ is the
    // fallback; since Android 11 most file managers cannot open that one.
    const char* ext = SDL_GetAndroidExternalStoragePath();
    if (ext && *ext) {
        d = std::string(ext) + "/";
        std::string media = ext; const size_t k = media.find("/Android/data/");
        if (k != std::string::npos) {
            media.replace(k, 14, "/Android/media/");
            const size_t e = media.rfind("/files");
            if (e != std::string::npos && e + 6 == media.size()) media.erase(e);
            SDL_PathInfo mi;
            if (SDL_CreateDirectory(media.c_str()) && SDL_GetPathInfo(media.c_str(), &mi) && mi.type == SDL_PATHTYPE_DIRECTORY) d = media + "/";
        }
    }
#else
    char* pref = SDL_GetPrefPath("cs16", "cs16_sdl3");
    if (pref) { d = std::string(pref) + "game/"; SDL_free(pref); }
#endif
    if (d.empty()) { SDL_Log("game folder: unavailable, using packed assets only"); return; }
    for (const char* sub : {"models", "models/player", "sound", "sprites", "touch", "resource"}) SDL_CreateDirectory((d + sub).c_str());
    SDL_PathInfo pi;
    if (!SDL_GetPathInfo((d + "README.txt").c_str(), &pi)) {
        static const char kReadme[] =
            "CS16 game folder\n"
            "================\n"
            "Put files here to replace the ones inside the app. Use the SAME path and name as in the app's assets folder.\n"
            "Anything that is not here is loaded from the app as usual. Restart the game after changing files.\n\n"
            "Examples:\n"
            "  models/v_ak47.mdl                 first-person weapon skin (v_<weapon>.mdl)\n"
            "  models/w_ak47.mdl                 weapon lying on the ground\n"
            "  models/player/leet/leet.mdl       player model (+ leetT.mdl textures, leet01.mdl animations)\n"
            "  sprites/muzzleflash1.spr          muzzle flash\n"
            "  sound/weapons/ak47-1.wav          weapon sound\n"
            "  touch/weapon_icons/ak47.png       buy menu / touch icon\n"
            "  touch/touch_presets/my_touch.cfg  touch layout\n"
            "  resource/background/bg_new-0.tga  menu background\n"
            "  decals.wad                        bullet decals\n"
            "  maps/de_dust2.glb (.cfg .lm)      map files\n";
        SDL_SaveFile((d + "README.txt").c_str(), kReadme, sizeof(kReadme) - 1);
    }
    dir() = d;
    SDL_Log("game folder: %s", d.c_str());
}
}  // namespace gfs
