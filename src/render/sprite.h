#pragma once
// GoldSrc sprite (.spr, IDSP v2) loader. Pure data: 8-bit palettized frames -> RGBA. No SDL dependency except SDL_LoadFile.
#include <cstdint>
#include <string>
#include <vector>

namespace spr {

enum Type { VP_PARALLEL_UPRIGHT = 0, FACING_UPRIGHT = 1, VP_PARALLEL = 2, ORIENTED = 3, VP_PARALLEL_ORIENTED = 4 };
enum TexFormat { NORMAL = 0, ADDITIVE = 1, INDEXALPHA = 2, ALPHATEST = 3 };

struct Frame {
    int ox = 0, oy = 0, w = 0, h = 0;           // quad = x in [ox, ox+w], y in [oy-h, oy] (GoldSrc origin offsets)
    std::vector<uint8_t> rgba;                   // w*h*4
};

struct Sprite {
    int type = VP_PARALLEL, texFormat = ADDITIVE, w = 0, h = 0;
    std::vector<Frame> frames;                   // groups are flattened
    bool load(const std::string& path, std::string* err = nullptr);   // via SDL_LoadFile (APK assets work)
    bool parse(const uint8_t* d, size_t n, std::string* err = nullptr);
};

} // namespace spr
