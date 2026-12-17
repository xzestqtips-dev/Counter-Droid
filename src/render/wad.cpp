#include "render/wad.h"
#include <cstring>

namespace wad {
namespace {
uint32_t rd32(const uint8_t *p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

std::string lower(std::string s) {
    for (char &c : s) {
        if (c >= 'A' && c <= 'Z') {
            c = char(c - 'A' + 'a');
        }
    }
    return s;
}

constexpr uint8_t kTypeMipTex = 0x43;
constexpr size_t kDirEntry = 32, kMaxLumps = 65536;
constexpr uint32_t kMaxDim = 4096;
} // namespace

bool Archive::load(std::vector<uint8_t> bytes, std::string *err) {
    auto fail = [&](const char *m) {
        if (err) {
            *err = m;
        }
        lumps_.clear();
        data_.clear();
        return false;
    };
    data_ = std::move(bytes);
    lumps_.clear();
    const size_t n = data_.size();
    if (n < 12 || std::memcmp(data_.data(), "WAD3", 4) != 0) {
        return fail("not a WAD3 file");
    }
    const uint32_t num = rd32(&data_[4]), dir = rd32(&data_[8]);
    if (num > kMaxLumps || dir > n || size_t(num) * kDirEntry > n - dir) {
        return fail("bad directory");
    }
    lumps_.reserve(num);
    for (uint32_t i = 0; i < num; ++i) {
        const uint8_t *e = &data_[size_t(dir) + i * kDirEntry];
        Lump l;
        l.off = rd32(e);
        l.size = rd32(e + 8);
        l.type = e[12];
        const uint8_t compression = e[13];
        char nm[17];
        std::memcpy(nm, e + 16, 16);
        nm[16] = 0;
        l.name = nm;
        if (compression != 0 || l.off > n || l.size > n - l.off) {
            l.type = 0;
        }
        lumps_.push_back(std::move(l));
    }
    return true;
}

int Archive::find(const std::string &name) const {
    const std::string k = lower(name);
    for (size_t i = 0; i < lumps_.size(); ++i) {
        if (lower(lumps_[i].name) == k) {
            return int(i);
        }
    }
    return -1;
}

bool Archive::texture(const std::string &name, Image &out, std::string *err) const {
    auto fail = [&](const char *m) {
        if (err) {
            *err = std::string(m) + ": " + name;
        }
        out = Image();
        return false;
    };
    const int idx = find(name);
    if (idx < 0) {
        return fail("no such texture");
    }
    const Lump &l = lumps_[size_t(idx)];
    if (l.type != kTypeMipTex) {
        return fail("not a miptex lump");
    }
    if (l.size < 40) {
        return fail("truncated miptex");
    }
    const uint8_t *b = &data_[l.off];
    const uint32_t w = rd32(b + 16), h = rd32(b + 20), off0 = rd32(b + 24), off3 = rd32(b + 36);
    if (w == 0 || h == 0 || w > kMaxDim || h > kMaxDim || (w % 8) || (h % 8)) {
        return fail("bad texture size");
    }
    const size_t px = size_t(w) * h;
    if (off0 > l.size || px > l.size - off0) {
        return fail("truncated pixels");
    }
    const size_t mip3 = size_t(w / 8) * (h / 8);
    if (off3 > l.size || mip3 > l.size - off3 || l.size - off3 - mip3 < 2 + 768) {
        return fail("truncated palette");
    }
    const uint8_t *pal = b + off3 + mip3 + 2;
    const uint8_t *src = b + off0;
    const bool brace = !name.empty() && name[0] == '{';
    const bool blue = pal[765] == 0 && pal[766] == 0 && pal[767] == 255;
    out.w = int(w);
    out.h = int(h);
    out.masked = brace && blue;
    out.gradient = brace && !blue;
    out.rgba.resize(px * 4);
    for (size_t i = 0; i < px; ++i) {
        const uint8_t v = src[i];
        uint8_t *o = &out.rgba[i * 4];
        if (out.gradient) {
            o[0] = pal[765];
            o[1] = pal[766];
            o[2] = pal[767];
            o[3] = v;
        } else {
            o[0] = pal[v * 3];
            o[1] = pal[v * 3 + 1];
            o[2] = pal[v * 3 + 2];
            o[3] = (out.masked && v == 255) ? 0 : 255;
        }
    }
    return true;
}

} // namespace wad
