#pragma once
// Game map built from a .glb: triangles in GoldSrc units (z up, 1 unit = 1 inch), decoded textures, spawns.
// Files (all through the FileReader, so APK assets work):
//   maps/<name>.glb        geometry; materials name their textures
//   maps/<name>/<material>.png   texture per material (used when the .glb has no embedded image for it)
//   maps/<name>.cfg        optional settings, one per line:
//       scale <f>                     glTF metres -> game units (default 36)
//       spawn_t  <x> <y> <z> <yaw>    spawns in game units (z = feet); several lines allowed
//       spawn_ct <x> <y> <z> <yaw>
//       sky <r> <g> <b>               clear colour behind the map
//       sun <dx> <dy> <dz>            direction TOWARDS the sun (z up); turns on the real-time sun + shadow map (maps without a baked .lm)
//       sun_angles <pitch> <yaw>      same, GoldSrc light_environment style (pitch -60 = sun 60 degrees up; the light travels along the angles)
//       sun_color <r> <g> <b>         0-255, light added where the sun hits head-on (default 170 165 140)
//       ambient <r> <g> <b>           0-255, light everywhere, also inside shadow (default 100 105 120)
//       nav <scale> <dx> <dy> <dz>    use maps/<name>.nav (CS 1.6 mesh) for bot routes and hiding spots
//       water  <x0> <y0> <z0> <x1> <y1> <z1>   swimmable water volume (game units, any two opposite corners; several lines allowed)
//       ladder <x0> <y0> <z0> <x1> <y1> <z1>   climbable ladder volume (put it in front of the ladder, about 8-16 units thick, as tall as the ladder)
//       nocollide <material>          material drawn but not solid (e.g. skybox shell)
//       hide <material>               material neither drawn nor solid
//       surface <material> <type>     what it sounds like underfoot / on impact: concrete (default) metal dirt vent grate tile slosh snow (or the letter C M D V G T S N)
// glTF is y-up; it is rotated to z-up as (x, y, z) -> (x, -z, y) * scale, which keeps handedness.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace map {

using FileReader = std::function<bool(const std::string& path, std::vector<uint8_t>& out)>;

struct Texture { std::string name; char surf = 'C'; int w = 1, h = 1; std::vector<uint8_t> rgba{255, 0, 255, 255}; bool masked = false; };
struct Tri { float p[3][3]; float uv[3][2]; float n[3]; int tex = 0; bool solid = true; };
// Per-triangle lightmap frame. Luxel (i,j) sits at o + s*(smin + i*lux) + t*(tmin + j*lux); lightmap bytes are RGB at
// lmData()[(off + j*w + i)*3] for the side the normal faces; the back side follows at off + w*h. byte = 255 * linear light^(1/2.2), 255 = full texture brightness (GoldSrc lightmap bytes, decoded by wr::goldsrcLight).
// The frame is derived from the triangle alone (buildLightFrames), the baked values live in <map>.lm.
struct TriLM { float o[3], s[3], t[3]; float smin, tmin, lux; int w, h; uint32_t off; };
struct Spawn { float origin[3]; float yaw; bool ct; };

uint32_t buildLightFrames(const std::vector<Tri>& tris, std::vector<TriLM>& out);   // returns total luxel count

// Real-time directional light (see GpuWorld: shadow map). Used on maps that have no baked lightmap, or with CS16_SUN=1.
struct Sun { bool declared = false; float dir[3] = {0.407f, 0.291f, 0.866f}; float color[3] = {170.f / 255.f, 165.f / 255.f, 140.f / 255.f}; float ambient[3] = {100.f / 255.f, 105.f / 255.f, 120.f / 255.f}; };

class Map {
public:
    // name: e.g. "de_dust2"; dir: folder holding <name>.glb (e.g. assets + "maps/")
    bool load(const std::string& dir, const std::string& name, std::string* err = nullptr, const FileReader& rd = FileReader());
    const std::string& name() const { return name_; }
    const std::vector<Tri>& tris() const { return tris_; }
    const std::vector<Texture>& textures() const { return textures_; }
    char surfaceOf(int tex) const { return tex >= 0 && tex < int(textures_.size()) ? textures_[size_t(tex)].surf : 'C'; }
    const std::vector<Spawn>& spawns() const { return spawns_; }
    struct Volume { float mn[3], mx[3]; };
    const std::vector<Volume>& waterVolumes() const { return water_; }
    const std::vector<Volume>& ladderVolumes() const { return ladders_; }
    const float* mins() const { return mins_; }
    const float* maxs() const { return maxs_; }
    const uint8_t* sky() const { return sky_; }
    float scale() const { return scale_; }
    const Sun& sun() const { return sun_; }
    // .nav mesh named in the cfg: its raw bytes (empty = none) and how to fit it onto this map (p * scale + offset).
    const std::vector<uint8_t>& navData() const { return navData_; }
    float navScale() const { return navScale_; }
    const float* navOffset() const { return navOff_; }
    const std::vector<TriLM>& lmFrames() const { return lm_; }
    const uint8_t* lmData() const { return lmRgb_.empty() ? nullptr : lmRgb_.data(); }
    bool hasLightmaps() const { return !lmRgb_.empty(); }
    bool lightmapStale() const { return lmStale_; }          // <map>.lm exists but does not match the geometry
    int missingTextures() const { return missing_; }
private:
    std::string name_;
    std::vector<uint8_t> navData_; float navScale_ = 1.f, navOff_[3] = {};
    std::vector<Tri> tris_;
    std::vector<Texture> textures_;
    std::vector<Spawn> spawns_;
    std::vector<Volume> water_, ladders_;
    float mins_[3] = {}, maxs_[3] = {}, scale_ = 36.f;
    uint8_t sky_[3] = {150, 170, 196};
    int missing_ = 0;
    Sun sun_;
    std::vector<TriLM> lm_; std::vector<uint8_t> lmRgb_; bool lmStale_ = false;
};

} // namespace map
