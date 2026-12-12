#pragma once
// Six-face skybox (GoldSrc naming: ft bk lf rt up dn). No SDL dependency: the engine reads the PNG bytes and hands them over.
// World axes are GoldSrc's: +X forward at yaw 0, +Y left, +Z up.
#include <cstdint>
#include <vector>

namespace wr {

struct Skybox {
    enum Face { FT, BK, LF, RT, UP, DN };
    struct Img { int w = 0, h = 0; std::vector<uint8_t> rgba; };
    Img face[6];
    bool ready = false;

    // Decode one face from PNG/TGA/BMP bytes. Returns false on decode failure.
    bool setFace(Face f, const uint8_t* bytes, int size);
    void finish();                              // call after all six faces are set
    uint32_t sample(float dx, float dy, float dz) const;   // packed 0xAABBGGRR, direction need not be normalised
};

} // namespace wr
