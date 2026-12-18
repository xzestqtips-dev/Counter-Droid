// pakpack: build / inspect the game pak (format: src/platform/pak.h).
//   pakpack <out.pak> <baseDir> <subdir>...   pack every file under baseDir/subdir (names relative to baseDir)
//   pakpack --list <pak>                      list the files
//   pakpack --verify <pak> <baseDir>          check every file in the pak against the copy on disk
#include <zstd.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

static bool readAll(const fs::path& p, Bytes& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) {
        return false;
    }
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

struct Item {
    std::string name;
    uint8_t method;
    uint64_t off;
    uint32_t packed, size;
};

static bool readTable(const std::string& pakPath, Bytes& file, std::vector<Item>& items) {
    if (!readAll(pakPath, file) || file.size() < 24 || std::memcmp(file.data(), "CS16PAK1", 8) != 0) {
        return false;
    }
    uint32_t count;
    uint64_t table;
    std::memcpy(&count, &file[8], 4);
    std::memcpy(&table, &file[16], 8);
    size_t p = size_t(table);
    for (uint32_t i = 0; i < count; ++i) {
        if (p + 2 > file.size()) {
            return false;
        }
        uint16_t nl;
        std::memcpy(&nl, &file[p], 2);
        p += 2;
        if (p + nl + 17 > file.size()) {
            return false;
        }
        Item it;
        it.name.assign(reinterpret_cast<const char*>(&file[p]), nl);
        p += nl;
        it.method = file[p++];
        std::memcpy(&it.off, &file[p], 8);
        std::memcpy(&it.packed, &file[p + 8], 4);
        std::memcpy(&it.size, &file[p + 12], 4);
        p += 16;
        items.push_back(it);
    }
    return true;
}

static bool unpack(const Bytes& file, const Item& it, Bytes& out) {
    if (it.off + it.packed > file.size()) {
        return false;
    }
    out.resize(it.size);
    if (it.method == 0) {
        std::memcpy(out.data(), &file[it.off], it.size);
        return it.packed == it.size;
    }
    const size_t r = ZSTD_decompress(out.data(), it.size, &file[it.off], it.packed);
    return !ZSTD_isError(r) && r == it.size;
}

int main(int argc, char** argv) {
    if (argc >= 3 && !std::strcmp(argv[1], "--list")) {
        Bytes f;
        std::vector<Item> items;
        if (!readTable(argv[2], f, items)) {
            std::fprintf(stderr, "not a pak: %s\n", argv[2]);
            return 1;
        }
        for (const Item& it : items) {
            std::printf("%10u -> %10u  %s\n", it.size, it.packed, it.name.c_str());
        }
        return 0;
    }
    if (argc >= 4 && !std::strcmp(argv[1], "--verify")) {
        Bytes f;
        std::vector<Item> items;
        if (!readTable(argv[2], f, items)) {
            std::fprintf(stderr, "not a pak: %s\n", argv[2]);
            return 1;
        }
        int bad = 0;
        for (const Item& it : items) {
            Bytes a, b;
            if (!unpack(f, it, a) || !readAll(fs::path(argv[3]) / it.name, b) || a != b) {
                std::fprintf(stderr, "MISMATCH: %s\n", it.name.c_str());
                ++bad;
            }
        }
        std::printf("%zu files checked, %d bad\n", items.size(), bad);
        return bad ? 1 : 0;
    }
    if (argc < 4) {
        std::fprintf(stderr, "usage: pakpack <out.pak> <baseDir> <subdir>...\n       pakpack --list <pak>\n       pakpack --verify <pak> <baseDir>\n");
        return 2;
    }
    const fs::path base = argv[2];
    std::vector<std::string> names;
    for (int i = 3; i < argc; ++i) {
        const fs::path dir = base / argv[i];
        if (!fs::is_directory(dir)) {
            std::fprintf(stderr, "not a folder: %s\n", dir.string().c_str());
            return 1;
        }
        for (const auto& e : fs::recursive_directory_iterator(dir)) {
            if (e.is_regular_file()) {
                names.push_back(fs::relative(e.path(), base).generic_string());
            }
        }
    }
    std::sort(names.begin(), names.end()); // same input -> same bytes
    names.erase(std::unique(names.begin(), names.end()), names.end());

    Bytes out(24, 0);
    std::memcpy(out.data(), "CS16PAK1", 8);
    std::vector<Item> items;
    uint64_t rawTotal = 0;
    for (const std::string& n : names) {
        Bytes d;
        if (!readAll(base / n, d) || d.size() > (1u << 29) || n.size() > 65535) {
            std::fprintf(stderr, "cannot pack %s\n", n.c_str());
            return 1;
        }
        Item it{n, 1, out.size(), 0, uint32_t(d.size())};
        Bytes c(ZSTD_compressBound(d.size()));
        const size_t cs = d.empty() ? 0 : ZSTD_compress(c.data(), c.size(), d.data(), d.size(), 19);
        if (d.empty() || ZSTD_isError(cs) || cs >= d.size()) { // empty or incompressible (png, ...): store raw
            it.method = 0;
            it.packed = uint32_t(d.size());
            out.insert(out.end(), d.begin(), d.end());
        } else {
            it.packed = uint32_t(cs);
            out.insert(out.end(), c.begin(), c.begin() + cs);
        }
        rawTotal += d.size();
        items.push_back(it);
    }
    const uint64_t table = out.size();
    for (const Item& it : items) {
        const uint16_t nl = uint16_t(it.name.size());
        out.insert(out.end(), reinterpret_cast<const uint8_t*>(&nl), reinterpret_cast<const uint8_t*>(&nl) + 2);
        out.insert(out.end(), it.name.begin(), it.name.end());
        out.push_back(it.method);
        const uint8_t* o = reinterpret_cast<const uint8_t*>(&it.off);
        out.insert(out.end(), o, o + 8);
        o = reinterpret_cast<const uint8_t*>(&it.packed);
        out.insert(out.end(), o, o + 4);
        o = reinterpret_cast<const uint8_t*>(&it.size);
        out.insert(out.end(), o, o + 4);
    }
    const uint32_t count = uint32_t(items.size());
    std::memcpy(&out[8], &count, 4);
    std::memcpy(&out[16], &table, 8);
    std::ofstream f(argv[1], std::ios::binary);
    f.write(reinterpret_cast<const char*>(out.data()), std::streamsize(out.size()));
    if (!f) {
        std::fprintf(stderr, "cannot write %s\n", argv[1]);
        return 1;
    }
    std::printf("%s: %zu files, %.1f MB -> %.1f MB\n", argv[1], items.size(), double(rawTotal) / 1048576.0,
                double(out.size()) / 1048576.0);
    return 0;
}
