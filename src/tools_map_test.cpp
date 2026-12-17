#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "map/map.h"
#include "game/pm_world.h"
#include "render/world_raster.h"
#include "render/skybox.h"

static bool readFile(const std::string &p, std::vector<uint8_t> &out) {
    FILE *f = std::fopen(p.c_str(), "rb");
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

int main(int argc, char **argv) {
    if (argc < 3) {
        std::printf("usage: map_test <maps dir/> <name> [out.ppm x y z pitch yaw [w h]]\n");
        return 2;
    }
    map::Map m;
    std::string err;
    if (!m.load(argv[1], argv[2], &err, readFile)) {
        std::printf("FAIL load: %s\n", err.c_str());
        return 1;
    }
    std::printf("map '%s': %zu tris, %zu textures (%d missing), scale %.1f\n",
                m.name().c_str(),
                m.tris().size(),
                m.textures().size() - 1,
                m.missingTextures(),
                m.scale());
    std::printf("bounds %.0f %.0f %.0f .. %.0f %.0f %.0f, %zu spawns\n",
                m.mins()[0],
                m.mins()[1],
                m.mins()[2],
                m.maxs()[0],
                m.maxs()[1],
                m.maxs()[2],
                m.spawns().size());
    PmWorld w;
    for (const map::Tri &t : m.tris()) {
        if (t.solid) {
            w.mesh.add(t.p[0], t.p[1], t.p[2]);
        }
    }
    w.mesh.build();
    const float hmin[3] = {-16, -16, -36}, hmax[3] = {16, 16, 36};
    int fails = 0;
    for (const map::Spawn &s : m.spawns()) {
        float a[3] = {s.origin[0], s.origin[1], s.origin[2] + 36 + 8},
              b[3] = {a[0], a[1], a[2] - 1200};
        SweepResult r = sweepWorld(w, a, b, hmin, hmax);
        bool ok = r.hit && !r.startsolid && r.normal[2] > 0.7f;
        std::printf("%s %s spawn %.0f %.0f %.0f: floor at feet z %.1f (normal z %.2f)\n",
                    ok ? "PASS" : "FAIL",
                    s.ct ? "CT" : "T ",
                    s.origin[0],
                    s.origin[1],
                    s.origin[2],
                    r.endpos[2] - 36,
                    r.normal[2]);
        if (!ok) {
            ++fails;
        }
    }
    if (argc >= 9) {
        wr::Framebuffer fb;
        fb.resize(argc >= 11 ? std::atoi(argv[9]) : 1280, argc >= 11 ? std::atoi(argv[10]) : 720);
        wr::Camera cam{
            {float(std::atof(argv[4])), float(std::atof(argv[5])), float(std::atof(argv[6]))},
            float(std::atof(argv[7])),
            float(std::atof(argv[8]))};
        wr::Skybox sky;
        {
            const char *sn = std::getenv("CS16_SKY");
            std::string sd = std::string(argv[1]) + "../sky/" + (sn ? sn : "des") + "/";
            static const char *fn[6] = {"ft", "bk", "lf", "rt", "up", "dn"};
            for (int i = 0; i < 6; ++i) {
                std::vector<uint8_t> b;
                if (!readFile(sd + fn[i] + ".png", b) ||
                    !sky.setFace(wr::Skybox::Face(i), b.data(), int(b.size()))) {
                    break;
                }
            }
            sky.finish();
            std::printf("skybox %s\n", sky.ready ? "loaded" : "not loaded");
        }
        {
            float c[3];
            bool ok = wr::lightAtPoint(m, cam.eye, c);
            std::printf("light under camera: %s %.2f %.2f %.2f\n",
                        ok ? "ok" : "none",
                        ok ? c[0] : 0.f,
                        ok ? c[1] : 0.f,
                        ok ? c[2] : 0.f);
        }
        wr::Stats st = wr::render(m, cam, fb, &sky);
        std::printf("rendered %d/%d tris -> %s\n", st.trisDrawn, st.trisIn, argv[3]);
        if (FILE *o = std::fopen(argv[3], "wb")) {
            std::fprintf(o, "P6 %d %d 255\n", fb.w, fb.h);
            for (uint32_t c : fb.px) {
                unsigned char rgb[3] = {uint8_t(c), uint8_t(c >> 8), uint8_t(c >> 16)};
                std::fwrite(rgb, 1, 3, o);
            }
            std::fclose(o);
        }
    }
    std::printf(fails ? "%d FAILED\n" : "all map checks passed\n", fails);
    return fails ? 1 : 0;
}
