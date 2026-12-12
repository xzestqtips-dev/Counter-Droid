#pragma once
// A z-buffered software layer composited over the SDL renderer: rasterize into target() with zr::Target, then present().
#include <SDL3/SDL.h>
#include "render/zraster.h"

namespace zr {

class Layer {
public:
    ~Layer() { release(); }
    Target& target() { return tgt_; }
    void release();
    // Uploads the rasterized region and draws it over the view (premultiplied alpha; linear filter when rendered below full resolution).
    void present(SDL_Renderer* r);
private:
    Target tgt_;
    SDL_Texture* tex_ = nullptr;
    int texW_ = 0, texH_ = 0;
};

} // namespace zr
