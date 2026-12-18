// Bakes the bot nav graph of a map into <maps dir>/<name>.ngr so the game does not have to build
// it on the first load: ./build/navbake assets/cstrike/maps/ de_inferno [more maps...]
#include <array>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>
#include "game/nav.h"
#include "game/navsig.h"
#include "map/map.h"

static bool readFile(const std::string& p, std::vector<uint8_t>& out) {
    FILE* f = std::fopen(p.c_str(), "rb");
    if (!f) {
        return false;
    }
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    out.resize(size_t(n));
    bool ok = std::fread(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    return ok;
}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::printf("usage: navbake <maps dir/> <name> [name...]\n");
        return 2;
    }
    int bad = 0;
    for (int a = 2; a < argc; ++a) {
        map::Map m;
        std::string err;
        if (!m.load(argv[1], argv[a], &err, readFile)) {
            std::printf("%s: FAIL load: %s\n", argv[a], err.c_str());
            ++bad;
            continue;
        }
        PmWorld w;
        for (const map::Tri& t : m.tris()) {
            if (t.solid) {
                w.mesh.add(t.p[0], t.p[1], t.p[2], m.surfaceOf(t.tex));
            }
        }
        w.mesh.build();
        std::vector<std::array<float, 3>> seeds;
        for (const map::Spawn& sp : m.spawns()) {
            seeds.push_back({sp.origin[0], sp.origin[1], sp.origin[2]});
        }
        const auto t0 = std::chrono::steady_clock::now();
        nav::Graph g;
        g.build(w, m.mins(), m.maxs(), seeds);
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (!g.ready()) {
            std::printf("%s: FAIL empty graph\n", argv[a]);
            ++bad;
            continue;
        }
        const std::vector<int32_t> sig = nav::mapSignature(m);
        const std::vector<uint8_t> body = g.serialize();
        const std::string path = std::string(argv[1]) + argv[a] + ".ngr";
        FILE* f = std::fopen(path.c_str(), "wb");
        if (!f) {
            std::printf("%s: FAIL cannot write %s\n", argv[a], path.c_str());
            ++bad;
            continue;
        }
        std::fwrite(sig.data(), sizeof(int32_t), sig.size(), f);
        std::fwrite(body.data(), 1, body.size(), f);
        std::fclose(f);
        std::printf("%s: %d nodes, built in %.1fs -> %s (%zu bytes)\n", argv[a], g.count(), s,
                    path.c_str(), sig.size() * 4 + body.size());
    }
    return bad ? 1 : 0;
}
