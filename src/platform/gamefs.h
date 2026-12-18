#pragma once

#include <SDL3/SDL.h>
#include <string>
#include <vector>
#include "platform/pak.h"

namespace gfs {
inline std::string& root() {
    static std::string r;
    return r;
}

inline std::string& dir() {
    static std::string d;
    return d;
}

// maps.pak (next to the other game files): the shipped builds carry the maps in this one compressed file instead of loose files.
inline pak::Pak& pakfile() {
    static pak::Pak p;
    return p;
}

// path -> the part after the game root ("assets/cstrike/maps/x.bsp" -> "maps/x.bsp"), false when it is not inside the root.
inline bool relToRoot(const std::string& p, std::string& rel) {
    const std::string& r = root();
    if (p.compare(0, r.size(), r) == 0 && (!r.empty() || (!p.empty() && p[0] != '/'))) {
        rel = p.substr(r.size());
        return true;
    }
    return false;
}

// File names directly inside a game folder that exist only in the pak ("<root>maps/" -> de_dust.bsp, ...).
inline std::vector<std::string> pakNames(const std::string& dir) {
    std::string rel;
    return relToRoot(dir, rel) ? pakfile().listDir(rel) : std::vector<std::string>();
}

inline void* load(const char* path, size_t* n) {
    const std::string& d = dir();
    if (!d.empty() && path && *path) {
        const std::string p = path, &r = root();
        if (p.compare(0, r.size(), r) == 0 && (!r.empty() || p[0] != '/')) {
            void* o = SDL_LoadFile((d + p.substr(r.size())).c_str(), n);
            if (o) {
                return o;
            }
        }
    }
    if (void* o = SDL_LoadFile(path, n)) { // a loose file wins over the pak, so edited files are used while developing
        return o;
    }
    std::string rel;
    return path && relToRoot(path, rel) ? pakfile().read(rel, n) : nullptr;
}

inline void init(const std::string& assetsRoot) {
    root() = assetsRoot;
    if (pakfile().open(assetsRoot + "maps.pak")) {
        SDL_Log("gamefs: maps.pak mounted");
    }
    std::string d;
#ifdef __ANDROID__

    const char* ext = SDL_GetAndroidExternalStoragePath();
    if (ext && *ext) {
        d = std::string(ext) + "/";
        std::string media = ext;
        const size_t k = media.find("/Android/data/");
        if (k != std::string::npos) {
            media.replace(k, 14, "/Android/media/");
            const size_t e = media.rfind("/files");
            if (e != std::string::npos && e + 6 == media.size()) {
                media.erase(e);
            }
            SDL_PathInfo mi;
            if (SDL_CreateDirectory(media.c_str()) && SDL_GetPathInfo(media.c_str(), &mi) &&
                mi.type == SDL_PATHTYPE_DIRECTORY) {
                d = media + "/";
            }
        }
    }
#else
    char* pref = SDL_GetPrefPath("cs16", "cs16_sdl3");
    if (pref) {
        d = std::string(pref) + "game/";
        SDL_free(pref);
    }
#endif
    if (d.empty()) {
        SDL_Log("game folder: unavailable, using packed assets only");
        return;
    }
    for (const char* sub :
         {"models", "models/player", "sound", "sprites", "touch", "resource", "gfx/env"}) {
        SDL_CreateDirectory((d + sub).c_str());
    }
    SDL_PathInfo pi;
    if (!SDL_GetPathInfo((d + "README.txt").c_str(), &pi)) {
        static const char kReadme[] =
            "CS16 game folder\n"
            "================\n"
            "Put files here to replace the ones inside the app. Use the SAME path and name as in "
            "the app's assets folder.\n"
            "Anything that is not here is loaded from the app as usual. Restart the game after "
            "changing files.\n\n"
            "Examples:\n"
            "  models/v_ak47.mdl                 first-person weapon skin (v_<weapon>.mdl)\n"
            "  models/w_ak47.mdl                 weapon lying on the ground\n"
            "  models/player/leet/leet.mdl       player model (+ leetT.mdl textures, leet01.mdl "
            "animations)\n"
            "  sprites/muzzleflash1.spr          muzzle flash\n"
            "  sound/weapons/ak47-1.wav          weapon sound\n"
            "  touch/weapon_icons/ak47.png       buy menu / touch icon\n"
            "  touch/touch_presets/my_touch.cfg  touch layout\n"
            "  resource/background/bg_new-0.tga  menu background\n"
            "  decals.wad                        bullet decals\n"
            "  gfx/env/desft.png (+bk lf rt up dn) skybox faces: <name><ft|bk|lf|rt|up|dn>.png\n"
            "  maps/de_dust2.glb (.cfg .lm)      map files\n";
        SDL_SaveFile((d + "README.txt").c_str(), kReadme, sizeof(kReadme) - 1);
    }
    dir() = d;
    SDL_Log("game folder: %s", d.c_str());
}
} // namespace gfs
