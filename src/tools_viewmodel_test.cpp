// Based on code from ReGameDLL_CS / cs16-client (Valve, GPL licensed).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "render/viewmodel_math.h"

static int fails = 0;
#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            ++fails;                                                                               \
            std::printf("FAIL: ");                                                                 \
            std::printf(__VA_ARGS__);                                                              \
            std::printf("\n");                                                                     \
        }                                                                                          \
    } while (0)

static void
writePpm(const char *path, const mdl::Model &m, const std::vector<vm::STri> &tris, int W, int H) {
    std::vector<unsigned char> img(W * H * 3);
    std::vector<float> zb(W * H, 1e9f);
    for (int i = 0; i < W * H; ++i) {
        img[i * 3] = 40;
        img[i * 3 + 1] = 44;
        img[i * 3 + 2] = 52;
    }
    for (const vm::STri &t : tris) {
        const mdl::Texture *tx =
            (t.tex >= 0 && t.tex < (int)m.textures().size()) ? &m.textures()[t.tex] : nullptr;
        float minx = std::min({t.v[0].x, t.v[1].x, t.v[2].x}),
              maxx = std::max({t.v[0].x, t.v[1].x, t.v[2].x});
        float miny = std::min({t.v[0].y, t.v[1].y, t.v[2].y}),
              maxy = std::max({t.v[0].y, t.v[1].y, t.v[2].y});
        float area = (t.v[1].x - t.v[0].x) * (t.v[2].y - t.v[0].y) -
                     (t.v[1].y - t.v[0].y) * (t.v[2].x - t.v[0].x);
        if (std::fabs(area) < 1e-6f) {
            continue;
        }
        for (int y = std::max(0, (int)miny); y <= std::min(H - 1, (int)maxy); ++y) {
            for (int x = std::max(0, (int)minx); x <= std::min(W - 1, (int)maxx); ++x) {
                float px = x + .5f, py = y + .5f;
                float w0 =
                    ((t.v[1].x - px) * (t.v[2].y - py) - (t.v[1].y - py) * (t.v[2].x - px)) / area;
                float w1 =
                    ((t.v[2].x - px) * (t.v[0].y - py) - (t.v[2].y - py) * (t.v[0].x - px)) / area;
                float w2 = 1 - w0 - w1;
                if (w0 < 0 || w1 < 0 || w2 < 0) {
                    continue;
                }
                float d = w0 * t.v[0].depth + w1 * t.v[1].depth + w2 * t.v[2].depth;
                if (d >= zb[y * W + x]) {
                    continue;
                }
                float sh = w0 * t.v[0].shade + w1 * t.v[1].shade + w2 * t.v[2].shade, r = sh,
                      g = sh, b = sh;
                if (tx && tx->width > 0) {
                    float u = w0 * t.v[0].u + w1 * t.v[1].u + w2 * t.v[2].u,
                          v = w0 * t.v[0].v + w1 * t.v[1].v + w2 * t.v[2].v;
                    int tu = ((int)std::floor(u * tx->width) % tx->width + tx->width) % tx->width;
                    int tv =
                        ((int)std::floor(v * tx->height) % tx->height + tx->height) % tx->height;
                    const uint8_t *p = &tx->rgba[(tv * tx->width + tu) * 4];
                    if (p[3] < 128) {
                        continue;
                    }
                    r = sh * p[0] / 255.f;
                    g = sh * p[1] / 255.f;
                    b = sh * p[2] / 255.f;
                }
                zb[y * W + x] = d;
                img[(y * W + x) * 3] = (unsigned char)(r * 255);
                img[(y * W + x) * 3 + 1] = (unsigned char)(g * 255);
                img[(y * W + x) * 3 + 2] = (unsigned char)(b * 255);
            }
        }
    }
    FILE *f = std::fopen(path, "wb");
    std::fprintf(f, "P6\n%d %d\n255\n", W, H);
    std::fwrite(img.data(), 1, img.size(), f);
    std::fclose(f);
}

int main(int argc, char **argv) {
    using I = cs::Id;

    struct {
        I id;
        float v;
    } tbl[] = {{I::Glock18, -4.55f},   {I::USP, -4.64f},   {I::P228, -4.65f},   {I::Deagle, -4.71f},
               {I::FiveSeven, -4.84f}, {I::M3, -5.03f},    {I::XM1014, -5.82f}, {I::MAC10, -5.05f},
               {I::TMP, -6.47f},       {I::MP5N, -5.53f},  {I::UMP45, -5.53f},  {I::P90, -4.32f},
               {I::Scout, -5.14f},     {I::AWP, -6.02f},   {I::Famas, -4.84f},  {I::AUG, -6.02f},
               {I::M4A1, -7.0f},       {I::SG550, -7.11f}, {I::AK47, -6.79f},   {I::G3SG1, -6.19f},
               {I::SG552, -5.27f},     {I::Galil, -4.78f}, {I::M249, -5.13f}};

    for (auto &e : tbl) {
        CHECK(vm::gunOffsetRight(e.id) == e.v, "offset %s", cs::name(e.id));
    }
    for (I id : {I::Knife, I::Elite, I::HEGrenade, I::Flashbang, I::Smoke}) {
        CHECK(vm::gunOffsetRight(id) == 0.f, "no offset %s", cs::name(id));
    }

    vm::Placement p = vm::placement(I::AK47, 0, 0, {});
    CHECK(std::fabs(p.t[0]) < 1e-4 && std::fabs(p.t[1]) < 1e-4 && std::fabs(p.t[2] + 1) < 1e-4,
          "AK origin %.3f %.3f %.3f",
          p.t[0],
          p.t[1],
          p.t[2]);
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            CHECK(std::fabs(p.R[i][j] - (i == j ? (j == 1 ? -1.f : 1.f) : 0.f)) < 1e-4,
                  "mirrored-Y rotation");
        }
    }
    vm::Placement k = vm::placement(I::Knife, 0, 0, {});
    CHECK(std::fabs(k.t[0]) < 1e-4 && std::fabs(k.t[1]) < 1e-4 &&
              std::fabs(k.t[2] + 1 - vm::gunOffsetUp(I::Knife)) < 1e-4,
          "knife origin %.3f %.3f %.3f",
          k.t[0],
          k.t[1],
          k.t[2]);

    vm::Placement a = vm::placement(I::M4A1, 35, 120, {}), b0 = vm::placement(I::M4A1, 0, 0, {});
    CHECK(std::fabs(a.t[1] - b0.t[1]) < 1e-4, "yaw/pitch keeps the sideways offset");
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            CHECK(std::fabs(a.R[i][j] - (i == j ? (j == 1 ? -1.f : 1.f) : 0.f)) < 1e-4,
                  "gun follows view angles");
        }
    }
    CHECK(std::fabs(k.R[1][1] - 1.f) < 1e-4, "knife is not mirrored (g_bHoldingKnife)");

    vm::Placement pu = vm::placement(I::AK47, 0, 0, {-4, 0, 0});
    CHECK(pu.R[2][0] < 0 || pu.t[2] < p.t[2] - 1e-3, "punch moves gun down (R20 %.3f)", pu.R[2][0]);

    if (argc > 1) {
        const std::string dir = argv[1];
        const char *files[] = {"p228",  "glock18",   "scout",     "xm1014",      "mac10", "aug",
                               "elite", "fiveseven", "ump45",     "sg550",       "galil", "famas",
                               "usp",   "awp",       "mp5",       "m249",        "m3",    "m4a1",
                               "tmp",   "g3sg1",     "deagle",    "sg552",       "ak47",  "p90",
                               "knife", "hegrenade", "flashbang", "smokegrenade"};
        I ids[] = {I::P228,  I::Glock18,   I::Scout,     I::XM1014, I::MAC10, I::AUG,
                   I::Elite, I::FiveSeven, I::UMP45,     I::SG550,  I::Galil, I::Famas,
                   I::USP,   I::AWP,       I::MP5N,      I::M249,   I::M3,    I::M4A1,
                   I::TMP,   I::G3SG1,     I::Deagle,    I::SG552,  I::AK47,  I::P90,
                   I::Knife, I::HEGrenade, I::Flashbang, I::Smoke};
        for (int i = 0; i < 28; ++i) {
            mdl::Model m;
            std::string err;
            if (!m.load(dir + "v_" + files[i] + ".mdl", &err)) {
                CHECK(false, "load v_%s: %s", files[i], err.c_str());
                continue;
            }
            int idle = m.findSequence("idle1");
            if (idle < 0) {
                idle = m.findSequence("idle");
            }
            int draw = m.findSequence("draw");
            if (draw < 0) {
                draw = m.findSequence("deploy");
            }
            CHECK(idle >= 0 && draw >= 0, "v_%s idle=%d draw=%d", files[i], idle, draw);
            std::vector<mdl::Mat34> bones;
            mdl::MeshBuffer mesh;
            std::vector<vm::STri> tris;
            m.pose(idle, 0, bones);
            m.buildMesh(0, 0, bones, mesh);
            vm::View v;
            vm::project(mesh, vm::placement(ids[i], 0, 0, {}), v, 0, tris);
            bool finite = true;
            float minx = 1e9, maxx = -1e9, miny = 1e9, maxy = -1e9;
            for (auto &t : tris) {
                for (auto &q : t.v) {
                    if (!std::isfinite(q.x) || !std::isfinite(q.y)) {
                        finite = false;
                    }
                    minx = std::min(minx, q.x);
                    maxx = std::max(maxx, q.x);
                    miny = std::min(miny, q.y);
                    maxy = std::max(maxy, q.y);
                }
            }
            CHECK(!tris.empty() && finite, "v_%s projects (%zu tris)", files[i], tris.size());
            std::printf("v_%-12s tris=%-5zu textures=%zu screen x %.0f..%.0f y %.0f..%.0f\n",
                        files[i],
                        tris.size(),
                        m.textures().size(),
                        minx,
                        maxx,
                        miny,
                        maxy);
            if (argc > 3 && !std::strcmp(argv[3], files[i])) {
                writePpm(argv[2], m, tris, v.w, v.h);
            }
        }
    }
    std::printf(fails ? "%d FAILED\n" : "all viewmodel checks passed\n", fails);
    return fails ? 1 : 0;
}
