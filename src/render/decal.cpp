#include "render/decal.h"
#include "render/wad.h"

namespace decal {

bool Textures::loadWad(std::vector<uint8_t> bytes, std::string* err) {
    n_ = 0;
    nb_ = 0;
    for (Texture& t : shot_) {
        t = Texture();
    }
    for (Texture& t : blood_) {
        t = Texture();
    }
    wad::Archive a;
    if (!a.load(std::move(bytes), err)) {
        return false;
    }
    for (int i = 0; i < kGunshotVariants; ++i) {
        wad::Image im;
        if (!a.texture("{shot" + std::to_string(i + 1), im)) {
            continue;
        }
        Texture& t = shot_[n_++];
        t.w = im.w;
        t.h = im.h;
        t.rgba = std::move(im.rgba);
    }
    for (int i = 0; i < kBloodVariants; ++i) {
        wad::Image im;
        if (!a.texture("{blood" + std::to_string(i + 1), im)) {
            continue;
        }
        Texture& t = blood_[nb_++];
        t.w = im.w;
        t.h = im.h;
        t.rgba = std::move(im.rgba);
    }
    if (n_ == 0) {
        if (err) {
            *err = "decals.wad has no {shot1..5 textures";
        }
        return false;
    }
    return true;
}

const Texture* Textures::gunshot(int variant) const {
    if (n_ == 0) {
        return nullptr;
    }
    return &shot_[(variant % n_ + n_) % n_];
}

const Texture* Textures::blood(int variant) const {
    if (nb_ == 0) {
        return nullptr;
    }
    return &blood_[(variant % nb_ + nb_) % nb_];
}

const Texture* Textures::slot(int s) const {
    s = (s % kSlots + kSlots) % kSlots;
    return s < kGunshotVariants ? gunshot(s) : blood(s - kGunshotVariants);
}

} // namespace decal
