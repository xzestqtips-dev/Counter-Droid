#pragma once

#include <cstdint>
#include <vector>

namespace zr {

struct Vert {
    float x, y, w, u, v, s;
};

struct Tex {
    const uint8_t *rgba = nullptr;
    int w = 0, h = 0;
    bool additive = false;
};

class Target {
public:
    void begin(int rx, int ry, int rw, int rh, float scale);

    void setTint(float r, float g, float b) {
        tint_[0] = r;
        tint_[1] = g;
        tint_[2] = b;
    }

    void tri(const Vert &a, const Vert &b, const Vert &c, const Tex &tex);

    const uint8_t *pixels() const {
        return color_.data();
    }

    int bufW() const {
        return bw_;
    }

    int bufH() const {
        return bh_;
    }

    int contentW() const {
        return cw_;
    }

    int contentH() const {
        return ch_;
    }

    int regionX() const {
        return rx_;
    }

    int regionY() const {
        return ry_;
    }

    int regionW() const {
        return rw_;
    }

    int regionH() const {
        return rh_;
    }

private:
    std::vector<uint8_t> color_;
    std::vector<float> depth_;
    int rx_ = 0, ry_ = 0, rw_ = 0, rh_ = 0, cw_ = 0, ch_ = 0, bw_ = 0, bh_ = 0;
    float scale_ = 1.f, tint_[3] = {1.f, 1.f, 1.f};
};

} // namespace zr
