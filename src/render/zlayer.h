#pragma once

#include <SDL3/SDL.h>
#include "render/zraster.h"

namespace zr {

class Layer {
public:
    ~Layer() {
        release();
    }

    Target &target() {
        return tgt_;
    }

    void release();

    void present(SDL_Renderer *r);

private:
    Target tgt_;
    SDL_Texture *tex_ = nullptr;
    int texW_ = 0, texH_ = 0;
};

} // namespace zr
