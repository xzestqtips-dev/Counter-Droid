#include "render/zlayer.h"
#include <algorithm>

namespace zr {

void Layer::release() {
    if (tex_) {
        SDL_DestroyTexture(tex_);
    }
    tex_ = nullptr;
    texW_ = texH_ = 0;
}

void Layer::present(SDL_Renderer *r) {
    const int bw = tgt_.bufW(), bh = tgt_.bufH();
    if (bw <= 0 || bh <= 0) {
        return;
    }
    if (!tex_ || bw > texW_ || bh > texH_) {

        int ow = 0, oh = 0;
        SDL_GetCurrentRenderOutputSize(r, &ow, &oh);
        const int nw = std::max({bw, texW_, ow + 2}), nh = std::max({bh, texH_, oh + 2});
        release();
        tex_ = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, nw, nh);
        if (!tex_) {
            SDL_Log("zlayer: %s", SDL_GetError());
            return;
        }
        texW_ = nw;
        texH_ = nh;
        SDL_SetTextureBlendMode(tex_,
                                SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE,
                                                           SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
                                                           SDL_BLENDOPERATION_ADD,
                                                           SDL_BLENDFACTOR_ONE,
                                                           SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
                                                           SDL_BLENDOPERATION_ADD));
    }
    const SDL_Rect up{0, 0, bw, bh};
    SDL_UpdateTexture(tex_, &up, tgt_.pixels(), bw * 4);
    const bool full = tgt_.contentW() == tgt_.regionW() && tgt_.contentH() == tgt_.regionH();
    SDL_SetTextureScaleMode(tex_, full ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
    const SDL_FRect src{0.f, 0.f, float(tgt_.contentW()), float(tgt_.contentH())};
    const SDL_FRect dst{
        float(tgt_.regionX()), float(tgt_.regionY()), float(tgt_.regionW()), float(tgt_.regionH())};
    SDL_RenderTexture(r, tex_, &src, &dst);
}

} // namespace zr
