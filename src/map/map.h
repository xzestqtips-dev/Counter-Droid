#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "map/clip_hull.h"

namespace map {

using FileReader = std::function<bool(const std::string& path, std::vector<uint8_t>& out)>;

struct Texture {
    std::string name;
    char surf = 'C';
    int w = 1, h = 1;
    std::vector<uint8_t> rgba{255, 0, 255, 255};
    bool masked = false;
};

struct Tri {
    float p[3][3];
    float uv[3][2];
    float n[3];
    int tex = 0;
    bool solid = true;
};

struct TriLM {
    float o[3], s[3], t[3];
    float smin, tmin, lux;
    int w, h;
    uint32_t off;
};

struct Spawn {
    float origin[3];
    float yaw;
    bool ct;
};

uint32_t buildLightFrames(const std::vector<Tri>& tris, std::vector<TriLM>& out);

struct Sun {
    bool declared = false;
    float dir[3] = {0.407f, 0.291f, 0.866f};
    float color[3] = {170.f / 255.f, 165.f / 255.f, 140.f / 255.f};
    float ambient[3] = {100.f / 255.f, 105.f / 255.f, 120.f / 255.f};
};

class Map {
public:
    bool load(const std::string& dir, const std::string& name, std::string* err = nullptr,
              const FileReader& rd = FileReader());

    const std::string& name() const { return name_; }

    const std::vector<Tri>& tris() const { return tris_; }

    const ClipHulls& clipHulls() const { return clip_; }

    const std::vector<Texture>& textures() const { return textures_; }

    char surfaceOf(int tex) const {
        return tex >= 0 && tex < int(textures_.size()) ? textures_[size_t(tex)].surf : 'C';
    }

    const std::vector<Spawn>& spawns() const { return spawns_; }

    struct Volume {
        float mn[3], mx[3];
    };

    // Brush entities that change at runtime. Breakables and buttons are drawn, solid brushes whose
    // triangles are tris()[triFirst, triFirst + triCount); zones are invisible volumes.
    struct BrushEnt {
        enum Kind { Breakable, Button, BuyZone, Trigger } kind = Breakable;
        std::string name, target;
        int health = 1, flags = 0, team = 0;
        Volume box{};
        int triFirst = 0, triCount = 0;
    };
    const std::vector<BrushEnt>& brushEnts() const { return brush_; }
    // Which breakable/button owns triangle `tri`, or -1.
    int brushOfTri(int tri) const;
    // Make a breakable vanish (no drawing, no collision) or bring it back.
    void hideBrush(int i);
    void restoreBrush(int i);

    const std::vector<Volume>& bombSites() const { return bombSites_; }

    const std::vector<Volume>& waterVolumes() const { return water_; }

    const std::vector<Volume>& ladderVolumes() const { return ladders_; }

    const float* mins() const { return mins_; }

    const float* maxs() const { return maxs_; }

    const uint8_t* sky() const { return sky_; }

    float scale() const { return scale_; }

    const Sun& sun() const { return sun_; }

    const std::vector<uint8_t>& navData() const { return navData_; }

    float navScale() const { return navScale_; }

    const float* navOffset() const { return navOff_; }

    const std::vector<TriLM>& lmFrames() const { return lm_; }

    const uint8_t* lmData() const { return lmRgb_.empty() ? nullptr : lmRgb_.data(); }

    bool hasLightmaps() const { return !lmRgb_.empty(); }

    bool lightmapStale() const { return lmStale_; }

    int missingTextures() const { return missing_; }

private:
    std::string name_;
    std::vector<uint8_t> navData_;
    float navScale_ = 1.f, navOff_[3] = {};
    std::vector<Tri> tris_;
    ClipHulls clip_;
    std::vector<BrushEnt> brush_;
    std::vector<std::vector<Tri>> brushSaved_; // original triangles of hidden brushes
    std::vector<Texture> textures_;
    std::vector<Spawn> spawns_;
    std::vector<Volume> bombSites_;
    std::vector<Volume> water_, ladders_;
    float mins_[3] = {}, maxs_[3] = {}, scale_ = 36.f;
    uint8_t sky_[3] = {150, 170, 196};
    int missing_ = 0;
    Sun sun_;
    std::vector<TriLM> lm_;
    std::vector<uint8_t> lmRgb_;
    bool lmStale_ = false;
};

} // namespace map
