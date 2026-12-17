#pragma once

#include <cstdint>
#include <vector>

namespace wr {

struct Skybox {
    enum Face { FT, BK, LF, RT, UP, DN };

    struct Img {
        int w = 0, h = 0;
        std::vector<uint8_t> rgba;
    };

    Img face[6];
    bool ready = false;

    bool setFace(Face f, const uint8_t *bytes, int size);
    void finish();
    uint32_t sample(float dx, float dy, float dz) const;
};

} // namespace wr
