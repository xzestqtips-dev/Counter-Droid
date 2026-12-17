#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace decal {

constexpr int kGunshotVariants = 5;
constexpr int kBloodVariants = 6;
constexpr int kSlots = kGunshotVariants + kBloodVariants;
constexpr int kMaxInstances = 300;
constexpr float kUnitsPerTexel = 1.f;

struct Instance {
    float pos[3];
    float n[3];
    float roll;
    int variant;
};

struct Texture {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
};

class Textures {
public:
    bool loadWad(std::vector<uint8_t> wadBytes, std::string *err = nullptr);

    bool ready() const {
        return n_ > 0 || nb_ > 0;
    }

    const Texture *gunshot(int variant) const;
    const Texture *blood(int variant) const;
    const Texture *slot(int s) const;

private:
    Texture shot_[kGunshotVariants];
    Texture blood_[kBloodVariants];
    int n_ = 0, nb_ = 0;
};

} // namespace decal
