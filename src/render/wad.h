#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace wad {

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    bool masked = false;
    bool gradient = false;
};

class Archive {
public:
    bool load(std::vector<uint8_t> bytes, std::string *err = nullptr);

    size_t count() const {
        return lumps_.size();
    }

    const std::string &name(size_t i) const {
        return lumps_[i].name;
    }

    bool has(const std::string &name) const {
        return find(name) >= 0;
    }

    bool texture(const std::string &name, Image &out, std::string *err = nullptr) const;

private:
    struct Lump {
        std::string name;
        uint8_t type = 0;
        uint32_t off = 0, size = 0;
    };

    int find(const std::string &name) const;
    std::vector<uint8_t> data_;
    std::vector<Lump> lumps_;
};

} // namespace wad
