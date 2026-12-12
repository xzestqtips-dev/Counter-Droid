#pragma once
// Bullet-hole and blood decals. Data only: placement (Instance, owned by the game) and the textures (Textures, owned by the engine).
// Textures come from decals.wad ({shot1..{shot5, 16x16 alpha-gradient). Drawing happens inside wr::render (world_raster.cpp):
// each decal is a flat quad on the surface plane, blended over the world pixels that lie on that plane.
#include <cstdint>
#include <string>
#include <vector>

namespace decal {

constexpr int kGunshotVariants = 5;     // {shot1 .. {shot5
constexpr int kBloodVariants = 6;       // {blood1 .. {blood6 (DECAL_BLOOD1 + RANDOM_LONG(0, 5))
constexpr int kSlots = kGunshotVariants + kBloodVariants;   // Instance::variant: 0..4 bullet holes, 5..10 blood splats
constexpr int kMaxInstances = 300;      // oldest decal is dropped first (CS 1.6's mp_decals default, from memory)
constexpr float kUnitsPerTexel = 1.f;   // a 16x16 texture covers 16x16 world units

struct Instance { float pos[3]; float n[3]; float roll; int variant; };   // n = surface normal (towards the shooter), roll in radians; variant = texture slot (see kSlots)

struct Texture { int w = 0, h = 0; std::vector<uint8_t> rgba; };          // rgb = tint, a = coverage

class Textures {
public:
    // wadBytes: the contents of decals.wad. Missing individual textures are skipped (ready() stays true if at least one loaded).
    bool loadWad(std::vector<uint8_t> wadBytes, std::string* err = nullptr);
    bool ready() const { return n_ > 0 || nb_ > 0; }
    const Texture* gunshot(int variant) const;   // nullptr when not loaded; variant is wrapped onto what exists
    const Texture* blood(int variant) const;     // {blood1..6; nullptr when the WAD has none
    const Texture* slot(int s) const;            // Instance::variant -> texture (0..kGunshotVariants-1 bullet hole, then blood); wraps modulo kSlots
private:
    Texture shot_[kGunshotVariants];
    Texture blood_[kBloodVariants];
    int n_ = 0, nb_ = 0;
};

} // namespace decal
