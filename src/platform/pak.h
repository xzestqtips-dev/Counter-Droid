#pragma once
// Read-only game pak: many files in one zstd-compressed archive (built by tools/pak/pakpack).
//   header : "CS16PAK1" | u32 count | u32 0 | u64 tableOffset        (little endian)
//   data   : each file as one zstd frame (or stored raw when it does not shrink)
//   table  : per file  u16 nameLen | name | u8 method (0 raw, 1 zstd) | u64 offset | u32 packedSize | u32 size
// Names are relative to the game root with '/' separators, e.g. "maps/de_dust.bsp".
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

struct SDL_IOStream;

namespace pak {

class Pak {
public:
    Pak() = default;
    Pak(const Pak&) = delete;
    Pak& operator=(const Pak&) = delete;
    ~Pak() { close(); }

    bool open(const std::string& path); // false: missing or not a pak (the game then uses loose files)
    void close();
    bool isOpen() const { return io_ != nullptr; }
    bool has(const std::string& name) const { return files_.count(name) != 0; }

    // Same contract as SDL_LoadFile: SDL_malloc'd, NUL terminated (not counted in *size), free with SDL_free. nullptr if absent/corrupt.
    void* read(const std::string& name, size_t* size);

    // File names (no directory part) directly inside `dir` ("maps/" -> "de_dust.bsp", ...).
    std::vector<std::string> listDir(const std::string& dir) const;

private:
    struct Entry {
        uint64_t off = 0;
        uint32_t packed = 0, size = 0;
        uint8_t method = 0;
    };
    SDL_IOStream* io_ = nullptr;
    std::unordered_map<std::string, Entry> files_;
    std::mutex mu_;
};

} // namespace pak
