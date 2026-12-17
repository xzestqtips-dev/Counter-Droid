#include "render/mdl.h"
#include <cmath>
#include <cstdio>
static int fails = 0;
#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        bool ok_ = (cond);                                                                         \
        printf("%s ", ok_ ? "PASS" : "FAIL");                                                      \
        printf(__VA_ARGS__);                                                                       \
        printf("\n");                                                                              \
        if (!ok_)                                                                                  \
            ++fails;                                                                               \
    } while (0)

static bool near(float a, float b, float e = 0.05f) {
    return std::fabs(a - b) < e;
}

int main(int argc, char **argv) {
    const char *path = argc > 1 ? argv[1] : "test.mdl";
    mdl::Model m;
    std::string err;
    if (!m.load(path, &err)) {
        printf("FAIL load %s: %s\n", path, err.c_str());
        return 1;
    }
    printf("model '%s': %zu bones, %zu seqs, %zu textures, %zu bodyparts, %zu attachments\n",
           m.name().c_str(),
           m.bones().size(),
           m.sequences().size(),
           m.textures().size(),
           m.bodyParts().size(),
           m.attachments().size());
    for (const auto &s : m.sequences()) {
        printf("  seq '%s' %d frames @ %.1f fps blends=%d %s\n",
               s.name.c_str(),
               s.numFrames,
               s.fps,
               s.numBlends,
               s.looping() ? "loop" : "");
    }
    std::vector<mdl::Mat34> bones;
    mdl::MeshBuffer mb;
    m.pose(m.sequences().empty() ? -1 : 0, 0.f, bones);
    m.buildMesh(0, 0, bones, mb);
    bool finite = true;
    for (const auto &v : mb.verts) {
        finite = finite && std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    }
    CHECK(!mb.verts.empty() && finite,
          "mesh built: %zu verts in %zu batches, all finite",
          mb.verts.size(),
          mb.batches.size());
    printf("controllers=%zu hitboxes=%zu sounds=%zu\n",
           m.controllers().size(),
           m.hitboxes().size(),
           m.soundTable().size());
    for (const std::string &w : m.soundTable()) {
        printf("  sound %s\n", w.c_str());
    }
    if (!m.hitboxes().empty()) {
        int missed = 0;
        for (const mdl::HitBox &hb : m.hitboxes()) {
            if (hb.group == 8) {
                continue;
            }
            const mdl::Mat34 &M = bones[hb.bone];
            const float c[3] = {(hb.mins[0] + hb.maxs[0]) * .5f,
                                (hb.mins[1] + hb.maxs[1]) * .5f,
                                (hb.mins[2] + hb.maxs[2]) * .5f};
            float w[3];
            for (int r = 0; r < 3; ++r) {
                w[r] = M.m[r][0] * c[0] + M.m[r][1] * c[1] + M.m[r][2] * c[2] + M.m[r][3];
            }
            const float s0[3] = {w[0] - 100.f, w[1], w[2]};
            float t = 0;
            int g = -1;
            if (!m.traceHitboxes(bones, s0, w, t, &g) || t < 0.f || t > 1.f || g < 0) {
                ++missed;
            }
        }
        CHECK(missed == 0,
              "every hitbox centre is hit by a ray aimed at it (%zu boxes, %d missed)",
              m.hitboxes().size(),
              missed);
        const float far0[3] = {1e5f, 1e5f, 1e5f}, far1[3] = {1e5f, 1e5f, 2e5f};
        float t = 0;
        CHECK(!m.traceHitboxes(bones, far0, far1, t), "a ray far from the model hits nothing");
    }
    if (!m.controllers().empty()) {
        const mdl::BoneController *bc = nullptr;
        for (const mdl::BoneController &c : m.controllers()) {
            if (c.start != c.end && c.index <= 3) {
                bc = &c;
                break;
            }
        }
        if (bc) {
            uint8_t lo[mdl::kNumControllers], hi[mdl::kNumControllers];
            m.controllerRest(lo);
            m.controllerRest(hi);
            lo[bc->index] = 0;
            hi[bc->index] = 255;
            std::vector<mdl::Mat34> a, b;
            const int sq = m.sequences().empty() ? -1 : 0;
            m.pose(sq, 0.f, a, 0.f, lo);
            m.pose(sq, 0.f, b, 0.f, hi);
            float diff = 0;
            for (int r = 0; r < 3; ++r) {
                for (int k = 0; k < 4; ++k) {
                    diff += std::fabs(a[bc->bone].m[r][k] - b[bc->bone].m[r][k]);
                }
            }
            CHECK(diff > 1e-3f,
                  "controller %d moves bone %d between 0 and 255 (diff %.3f)",
                  bc->index,
                  bc->bone,
                  diff);
        }
    }
    if (m.name() != "testcube") {
        return fails ? 1 : 0;
    }

    CHECK(m.bones().size() == 2 && m.sequences().size() == 2 && m.textures().size() == 1, "counts");
    if (fails) {
        return 1;
    }
    CHECK(m.textures()[0].width == 16 && m.textures()[0].rgba.size() == 16 * 16 * 4,
          "texture decoded 16x16 RGBA");
    CHECK(mb.verts.size() == 36, "cube = 12 triangles (36 verts), got %zu", mb.verts.size());
    CHECK(near(bones[1].m[2][3], 10.f) && near(bones[1].m[0][3], 0.f), "bone1 rest pos (0,0,10)");
    m.pose(0, 9.f, bones);
    CHECK(near(bones[1].m[0][3], 18.f), "frame 9: root x=18 -> bone1 x=%.2f", bones[1].m[0][3]);
    m.pose(0, 4.5f, bones);
    CHECK(near(bones[1].m[0][3], 9.f), "frame 4.5 interpolates: x=%.2f", bones[1].m[0][3]);
    float yaw = std::atan2(bones[1].m[1][0], bones[1].m[0][0]);
    CHECK(near(yaw, 2.25f, 0.1f), "frame 4.5 yaw %.2f rad (expect 2.25)", yaw);
    float frame = 0;
    bool wrapped = false;
    for (int i = 0; i < 20; ++i) {
        wrapped |= m.advance(0, frame, 0.1f);
    }
    CHECK(wrapped && frame >= 0 && frame <= 9.f, "looping advance wraps (frame=%.2f)", frame);
    m.pose(0, 0.f, bones);
    float a[3];
    m.attachmentPos(m.findAttachment("muzzle"), bones, a);
    CHECK(near(a[0], 1.f) && near(a[1], 2.f) && near(a[2], 13.f),
          "attachment 'muzzle' at (%.1f,%.1f,%.1f), expect (1,2,13)",
          a[0],
          a[1],
          a[2]);
    m.pose(0, 0.f, bones);
    m.buildMesh(0, 0, bones, mb);
    float zmax = -1e9f, zmin = 1e9f;
    for (auto &v : mb.verts) {
        zmax = std::fmax(zmax, v.z);
        zmin = std::fmin(zmin, v.z);
    }
    CHECK(near(zmin, 0.f) && near(zmax, 10.f), "mesh z range [%.1f, %.1f] = [0, 10]", zmin, zmax);
    printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
