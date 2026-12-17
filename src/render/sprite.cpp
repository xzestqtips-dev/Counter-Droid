#include "render/sprite.h"
#include "platform/gamefs.h"
#include <SDL3/SDL.h>
#include <cstring>

namespace spr {

namespace {
struct R {
    const uint8_t *d;
    size_t n, p = 0;
    bool bad = false;

    int32_t i32() {
        if (p + 4 > n) {
            bad = true;
            return 0;
        }
        int32_t v;
        std::memcpy(&v, d + p, 4);
        p += 4;
        return v;
    }

    float f32() {
        int32_t v = i32();
        float f;
        std::memcpy(&f, &v, 4);
        return f;
    }
};
} // namespace

bool Sprite::load(const std::string &path, std::string *err) {
    size_t n = 0;
    void *data = gfs::load(path.c_str(), &n);
    if (!data) {
        if (err) {
            *err = "cannot read " + path;
        }
        return false;
    }
    bool ok = parse((const uint8_t *)data, n, err);
    SDL_free(data);
    return ok;
}

bool Sprite::parse(const uint8_t *d, size_t n, std::string *err) {
    auto fail = [&](const char *m) {
        if (err) {
            *err = m;
        }
        frames.clear();
        return false;
    };
    R r{d, n};
    if (n < 40 || std::memcmp(d, "IDSP", 4) != 0) {
        return fail("not an IDSP sprite");
    }
    r.p = 4;
    if (r.i32() != 2) {
        return fail("only IDSP version 2 is supported");
    }
    type = r.i32();
    texFormat = r.i32();
    r.f32();
    w = r.i32();
    h = r.i32();
    const int nFrames = r.i32();
    r.f32();
    r.i32();
    if (r.bad || nFrames <= 0 || nFrames > 1024) {
        return fail("bad header");
    }
    if (r.p + 2 > n) {
        return fail("truncated palette");
    }
    int npal = d[r.p] | (d[r.p + 1] << 8);
    r.p += 2;
    if (npal < 1 || npal > 256 || r.p + size_t(npal) * 3 > n) {
        return fail("bad palette");
    }
    const uint8_t *pal = d + r.p;
    r.p += size_t(npal) * 3;
    auto readFrame = [&]() -> bool {
        Frame f;
        f.ox = r.i32();
        f.oy = r.i32();
        f.w = r.i32();
        f.h = r.i32();
        if (r.bad || f.w <= 0 || f.h <= 0 || f.w > 2048 || f.h > 2048 ||
            r.p + size_t(f.w) * f.h > n) {
            return false;
        }
        f.rgba.resize(size_t(f.w) * f.h * 4);
        for (size_t i = 0; i < size_t(f.w) * f.h; ++i) {
            const uint8_t idx = d[r.p + i];
            const uint8_t *c = pal + size_t(idx < npal ? idx : 0) * 3;
            uint8_t *o = &f.rgba[i * 4];
            o[0] = c[0];
            o[1] = c[1];
            o[2] = c[2];
            o[3] = 255;
            if (texFormat == ALPHATEST && idx == 255) {
                o[3] = 0;
            }
            if (texFormat == INDEXALPHA) {
                o[0] = c[0];
                o[1] = c[1];
                o[2] = c[2];
                o[3] = idx;
            }
        }
        r.p += size_t(f.w) * f.h;
        frames.push_back(std::move(f));
        return true;
    };
    for (int i = 0; i < nFrames; ++i) {
        const int group = r.i32();
        if (r.bad) {
            return fail("truncated");
        }
        if (group == 0) {
            if (!readFrame()) {
                return fail("bad frame");
            }
        } else {
            const int cnt = r.i32();
            if (r.bad || cnt <= 0 || cnt > 1024) {
                return fail("bad frame group");
            }
            for (int k = 0; k < cnt; ++k) {
                r.f32();
            }
            for (int k = 0; k < cnt; ++k) {
                if (!readFrame()) {
                    return fail("bad grouped frame");
                }
            }
        }
    }
    return !frames.empty();
}

} // namespace spr
