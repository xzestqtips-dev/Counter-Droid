#pragma once
// WAD3 texture archive (Half-Life / CS .wad) reader. Pure data, no SDL: hand it the file bytes.
// Only miptex lumps (type 0x43) are decoded; every offset is bounds-checked, so a corrupt file fails with an error string.
//
// Transparency follows the engine's rules for textures whose name starts with '{':
//   - last palette entry is pure blue (0,0,255): alpha test, index 255 is transparent (map textures, fences, grates)
//   - any other last palette entry: "alpha gradient" decal. RGB = that last palette entry, alpha = the pixel's palette index
//     (this is what decals.wad uses for {shot1..5, {blood*, {smscorch*, ...)
// Other names decode as opaque.
#include <cstdint>
#include <string>
#include <vector>

namespace wad {

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;     // w*h*4, mip level 0
    bool masked = false;           // alpha-tested ('{' + blue last palette entry)
    bool gradient = false;         // alpha gradient decal ('{' + other last palette entry)
};

class Archive {
public:
    bool load(std::vector<uint8_t> bytes, std::string* err = nullptr);   // takes ownership of the file contents
    size_t count() const { return lumps_.size(); }
    const std::string& name(size_t i) const { return lumps_[i].name; }
    bool has(const std::string& name) const { return find(name) >= 0; }
    // Decode a texture by name (case-insensitive). False + err if missing / not a miptex / truncated.
    bool texture(const std::string& name, Image& out, std::string* err = nullptr) const;
private:
    struct Lump { std::string name; uint8_t type = 0; uint32_t off = 0, size = 0; };
    int find(const std::string& name) const;
    std::vector<uint8_t> data_;
    std::vector<Lump> lumps_;
};

} // namespace wad
