#pragma once

#include <SDL3/SDL.h>
#include <string>
#include <vector>
#include "game/brass.h"
#include "render/mdl.h"
#include "render/world_raster.h"
#include "render/gpu_world.h"

class BrassView {
public:
    ~BrassView() {
        unload();
    }

    void init(SDL_Renderer *r, const std::string &modelDir);
    void unload();

    void draw(SDL_Renderer *r,
              int w,
              int h,
              const wr::Camera &cam,
              const std::vector<brass::Casing> &casings,
              const float *light = nullptr,
              const wr::Framebuffer *depth = nullptr);

    void collect(const wr::Camera &cam,
                 const std::vector<brass::Casing> &casings,
                 const float *light,
                 std::vector<gw::MeshItem> &out) const;

private:
    struct Kind {
        mdl::MeshBuffer mesh;
        std::vector<SDL_Texture *> tex;
        std::vector<mdl::Texture> src;
        bool ok = false;
        float tint[3] = {1, 1, 1};
    };

    bool loadKind(Kind &k, const std::string &file, float scale);
    SDL_Renderer *r_ = nullptr;
    Kind kinds_[4];
};
