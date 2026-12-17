#pragma once

#include <SDL3/SDL.h>
#include <map>
#include <string>
#include <vector>
#include "game/drops.h"
#include "map/map.h"
#include "render/mdl.h"
#include "render/world_raster.h"
#include "render/gpu_world.h"

class DropView {
public:
    ~DropView() {
        unload();
    }

    void init(SDL_Renderer *r, const std::string &modelDir);
    void unload();
    void collect(const map::Map *m,
                 const wr::Camera &cam,
                 const std::vector<WeaponDrop> &drops,
                 std::vector<gw::MeshItem> &out);
    void draw(SDL_Renderer *r,
              int w,
              int h,
              const map::Map *m,
              const wr::Camera &cam,
              const std::vector<WeaponDrop> &drops,
              const wr::Framebuffer *depth = nullptr);

private:
    struct Kind {
        mdl::MeshBuffer mesh;
        std::vector<mdl::Texture> src;
        std::vector<SDL_Texture *> tex;
        bool tried = false, ok = false, texDone = false;
        float halfH = 0;
    };

    Kind &kind(cs::Id id);
    void makeTextures(Kind &k);
    static void axes(const WeaponDrop &d, float ax[3][3]);
    void origin(const WeaponDrop &d, const float ax[3][3], float o[3]);
    SDL_Renderer *r_ = nullptr;
    std::string dir_;
    std::map<int, Kind> kinds_;
};
