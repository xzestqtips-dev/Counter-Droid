#include "render/skybox.h"
#include "stb_image.h"
#include <cmath>
#include <cstdlib>

namespace wr {

bool Skybox::setFace(Face f, const uint8_t* bytes, int size) {
    int w, h, ch;
    unsigned char* px = stbi_load_from_memory(bytes, size, &w, &h, &ch, 4);
    if (!px) {
        return false;
    }
    face[f].w = w;
    face[f].h = h;
    face[f].rgba.assign(px, px + size_t(w) * h * 4);
    stbi_image_free(px);
    return true;
}

void Skybox::finish() {
    ready = true;
    for (const Img& i : face) {
        if (i.w <= 0 || i.h <= 0) {
            ready = false;
        }
    }
}

uint32_t Skybox::sample(float dx, float dy, float dz) const {
    const float ax = std::fabs(dx), ay = std::fabs(dy), az = std::fabs(dz);
    Face f;
    float u, v, m;
    if (az >= ax && az >= ay) {
        m = az;
        if (dz > 0) {
            f = UP;
            u = dx / m;
            v = dy / m;
        } else {
            f = DN;
            u = dx / m;
            v = -dy / m;
        }
    } else if (ax >= ay) {
        m = ax;
        if (dx > 0) {
            f = FT;
            u = -dy / m;
            v = -dz / m;
        } else {
            f = BK;
            u = dy / m;
            v = -dz / m;
        }
    } else {
        m = ay;
        if (dy > 0) {
            f = RT;
            u = dx / m;
            v = -dz / m;
        } else {
            f = LF;
            u = -dx / m;
            v = -dz / m;
        }
    }
    const Img& im = face[f];
    int x = int((u * 0.5f + 0.5f) * im.w), y = int((v * 0.5f + 0.5f) * im.h);
    x = x < 0 ? 0 : (x >= im.w ? im.w - 1 : x);
    y = y < 0 ? 0 : (y >= im.h ? im.h - 1 : y);
    const uint8_t* p = &im.rgba[(size_t(y) * im.w + x) * 4];
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | 0xFF000000u;
}

} // namespace wr
