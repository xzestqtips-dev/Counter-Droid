#pragma once
#include <set>
#include "map/map.h"

namespace map {

struct BspMap {
    std::vector<Tri> tris;
    std::vector<Texture> textures;
    std::vector<Spawn> spawns;
    ClipHulls clip;
    std::vector<Map::BrushEnt> brush;
    std::vector<Map::Volume> water, ladders, bombSites;
    std::vector<TriLM> frames;
    std::vector<uint8_t> light; // empty when the map was compiled without lighting
    int missing = 0;
};

bool loadBsp(const std::vector<uint8_t>& file, const std::string& dir, const FileReader& rd, BspMap& out,
             std::string* err);

} // namespace map
