#include "platform/pak.h"
#include <SDL3/SDL.h>
#include <zstd.h>
#include <cstring>

namespace pak {

namespace {
constexpr char kMagic[8] = {'C', 'S', '1', '6', 'P', 'A', 'K', '1'};
constexpr uint32_t kMaxFile = 1u << 29; // 512 MB: anything bigger is a corrupt table
} // namespace

bool Pak::open(const std::string& path) {
    close();
    SDL_IOStream* io = SDL_IOFromFile(path.c_str(), "rb");
    if (!io) {
        return false;
    }
    auto fail = [&]() {
        SDL_CloseIO(io);
        files_.clear();
        return false;
    };
    uint8_t h[24];
    if (SDL_ReadIO(io, h, sizeof h) != sizeof h || std::memcmp(h, kMagic, 8) != 0) {
        return fail();
    }
    uint32_t count;
    uint64_t table;
    std::memcpy(&count, h + 8, 4);
    std::memcpy(&table, h + 16, 8);
    const Sint64 total = SDL_GetIOSize(io);
    if (total < 24 || table < 24 || table >= uint64_t(total) || count > 1000000u) {
        return fail();
    }
    std::vector<uint8_t> t(size_t(uint64_t(total) - table));
    if (SDL_SeekIO(io, Sint64(table), SDL_IO_SEEK_SET) < 0 || SDL_ReadIO(io, t.data(), t.size()) != t.size()) {
        return fail();
    }
    size_t p = 0;
    for (uint32_t i = 0; i < count; ++i) {
        if (p + 2 > t.size()) {
            return fail();
        }
        uint16_t nl;
        std::memcpy(&nl, &t[p], 2);
        p += 2;
        if (p + nl + 17 > t.size()) {
            return fail();
        }
        std::string name(reinterpret_cast<const char*>(&t[p]), nl);
        p += nl;
        Entry e;
        e.method = t[p++];
        std::memcpy(&e.off, &t[p], 8);
        std::memcpy(&e.packed, &t[p + 8], 4);
        std::memcpy(&e.size, &t[p + 12], 4);
        p += 16;
        if (e.method > 1 || e.size > kMaxFile || e.off < 24 || e.off + e.packed > table ||
            (e.method == 0 && e.packed != e.size)) {
            return fail();
        }
        files_[name] = e;
    }
    io_ = io;
    return true;
}

void Pak::close() {
    if (io_) {
        SDL_CloseIO(io_);
        io_ = nullptr;
    }
    files_.clear();
}

void* Pak::read(const std::string& name, size_t* size) {
    if (!io_) {
        return nullptr;
    }
    const auto it = files_.find(name);
    if (it == files_.end()) {
        return nullptr;
    }
    const Entry& e = it->second;
    std::vector<uint8_t> packed(e.packed);
    {
        std::lock_guard<std::mutex> g(mu_); // one stream, several loader threads
        if (SDL_SeekIO(io_, Sint64(e.off), SDL_IO_SEEK_SET) < 0 ||
            SDL_ReadIO(io_, packed.data(), packed.size()) != packed.size()) {
            return nullptr;
        }
    }
    uint8_t* out = static_cast<uint8_t*>(SDL_malloc(size_t(e.size) + 1));
    if (!out) {
        return nullptr;
    }
    if (e.method == 0) {
        if (e.size) {
            std::memcpy(out, packed.data(), e.size);
        }
    } else {
        const size_t r = ZSTD_decompress(out, e.size, packed.data(), packed.size());
        if (ZSTD_isError(r) || r != e.size) {
            SDL_free(out);
            return nullptr;
        }
    }
    out[e.size] = 0;
    if (size) {
        *size = e.size;
    }
    return out;
}

std::vector<std::string> Pak::listDir(const std::string& dir) const {
    std::vector<std::string> r;
    for (const auto& kv : files_) {
        const std::string& n = kv.first;
        if (n.size() > dir.size() && n.compare(0, dir.size(), dir) == 0 && n.find('/', dir.size()) == std::string::npos) {
            r.push_back(n.substr(dir.size()));
        }
    }
    return r;
}

} // namespace pak
