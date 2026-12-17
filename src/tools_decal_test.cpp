#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "map/map.h"
#include "game/game.h"
#include "game/pm_world.h"
#include "render/decal.h"
#include "render/wad.h"
#include "render/world_raster.h"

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

static int g_fail = 0;

static void check(bool ok, const char *what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) {
        ++g_fail;
    }
}

static int diffCount(const wr::Framebuffer &a,
                     const wr::Framebuffer &b,
                     int *bx0 = nullptr,
                     int *by0 = nullptr,
                     int *bx1 = nullptr,
                     int *by1 = nullptr) {
    int n = 0, x0 = a.w, y0 = a.h, x1 = -1, y1 = -1;
    for (int y = 0; y < a.h; ++y) {
        for (int x = 0; x < a.w; ++x) {
            if (a.px[size_t(y) * a.w + x] != b.px[size_t(y) * a.w + x]) {
                ++n;
                x0 = std::min(x0, x);
                x1 = std::max(x1, x);
                y0 = std::min(y0, y);
                y1 = std::max(y1, y);
            }
        }
    }
    if (bx0) {
        *bx0 = x0;
        *by0 = y0;
        *bx1 = x1;
        *by1 = y1;
    }
    return n;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        std::printf("usage: decal_test <assets dir/> [out.ppm]\n");
        return 2;
    }
    const std::string root = argv[1];

    std::vector<uint8_t> bytes;
    if (!readFile(root + "decals.wad", bytes)) {
        std::printf("FAIL cannot read %sdecals.wad\n", root.c_str());
        return 1;
    }
    {
        wad::Archive a;
        std::string err;
        check(a.load(bytes, &err) && a.count() > 100, "decals.wad parses, has lumps");
        for (int i = 1; i <= 5; ++i) {
            wad::Image im;
            const std::string n = "{shot" + std::to_string(i);
            bool ok =
                a.texture(n, im, &err) && im.w == 16 && im.h == 16 && im.gradient && !im.masked;
            int amax = 0;
            for (size_t k = 3; k < im.rgba.size(); k += 4) {
                amax = std::max<int>(amax, im.rgba[k]);
            }
            ok = ok && amax > 100 && im.rgba[0] < 32;
            check(ok, (n + " is a 16x16 alpha-gradient decal").c_str());
        }
        wad::Image im;
        check(!a.texture("{nope", im, &err), "missing texture reports an error");
        check(a.texture("{SHOT1", im, &err), "lookup is case-insensitive");
    }
    {
        int ok = 0, total = 0;
        uint32_t rng = 1;
        for (size_t cut : {size_t(0),
                           size_t(3),
                           size_t(11),
                           size_t(12),
                           bytes.size() / 2,
                           bytes.size() - 1,
                           bytes.size() - 33}) {
            std::vector<uint8_t> b(bytes.begin(), bytes.begin() + long(cut));
            wad::Archive a;
            ++total;
            if (a.load(b)) {
                for (size_t i = 0; i < a.count(); ++i) {
                    wad::Image im;
                    a.texture(a.name(i), im);
                }
            }
            ++ok;
        }
        for (int t = 0; t < 200; ++t) {
            std::vector<uint8_t> b = bytes;
            ++total;
            for (int k = 0; k < 40; ++k) {
                rng = rng * 1664525u + 1013904223u;
                b[(rng >> 8) % std::min<size_t>(b.size(), 4096 + (rng & 1) * b.size())] ^=
                    uint8_t(rng >> 24);
            }
            wad::Archive a;
            if (a.load(b)) {
                for (size_t i = 0; i < a.count(); ++i) {
                    wad::Image im;
                    a.texture(a.name(i), im);
                }
            }
            ++ok;
        }
        check(ok == total, "corrupt / truncated WADs are handled without crashing");
        decal::Textures bad;
        check(!bad.loadWad(std::vector<uint8_t>{1, 2, 3}) && !bad.ready() &&
                  bad.gunshot(0) == nullptr,
              "garbage WAD -> no textures, no crash");
    }
    decal::Textures dt;
    std::string err;
    check(dt.loadWad(bytes, &err) && dt.ready() && dt.gunshot(0) && dt.gunshot(7) && dt.gunshot(-1),
          "decal::Textures loads {shot1..5");

    map::Map m;
    if (!m.load(root + "maps/", "de_dust2", &err, readFile)) {
        std::printf("FAIL load de_dust2: %s\n", err.c_str());
        return 1;
    }
    PmWorld w;
    for (const map::Tri &t : m.tris()) {
        if (t.solid) {
            w.mesh.add(t.p[0], t.p[1], t.p[2]);
        }
    }
    w.mesh.build();

    float hitPos[3] = {}, hitN[3] = {};
    bool found = false;
    for (const map::Spawn &sp : m.spawns()) {
        float fl0[3] = {sp.origin[0], sp.origin[1], sp.origin[2]},
              fl1[3] = {fl0[0], fl0[1], fl0[2] - 4096}, zero[3] = {0, 0, 0};
        const SweepResult fr = sweepWorld(w, fl0, fl1, zero, zero);
        if (!fr.hit) {
            continue;
        }
        for (int yawDeg = 0; yawDeg < 360 && !found; yawDeg += 10) {
            const float yr = yawDeg * 0.0174533f, z0 = fr.endpos[2] + 64;
            const float a[3] = {fr.endpos[0], fr.endpos[1], z0},
                        b[3] = {a[0] + std::cos(yr) * 300, a[1] + std::sin(yr) * 300, z0},
                        zz[3] = {0, 0, 0};
            SweepResult r = sweepWorld(w, a, b, zz, zz);
            if (r.hit && !r.startsolid && std::fabs(r.normal[2]) < 0.05f && r.fraction * 300 > 80 &&
                r.fraction * 300 < 250) {
                for (int i = 0; i < 3; ++i) {
                    hitPos[i] = r.endpos[i];
                    hitN[i] = r.normal[i];
                }
                found = true;
            }
        }
        if (found) {
            break;
        }
    }
    check(found, "found a wall to shoot at");
    if (!found) {
        return 1;
    }
    std::printf("wall hit at %.1f %.1f %.1f normal %.2f %.2f %.2f\n",
                hitPos[0],
                hitPos[1],
                hitPos[2],
                hitN[0],
                hitN[1],
                hitN[2]);

    wr::Framebuffer base, with, behind0, behind1;
    const int W = 640, H = 360;
    base.resize(W, H);
    with.resize(W, H);
    behind0.resize(W, H);
    behind1.resize(W, H);
    auto camAt = [&](float dist) {
        wr::Camera c;
        for (int i = 0; i < 3; ++i) {
            c.eye[i] = hitPos[i] + hitN[i] * dist;
        }
        c.pitch = 0;
        c.yaw = std::atan2(-hitN[1], -hitN[0]) * 57.29578f;
        if (dist < 0) {
            c.yaw += 180.f;
        }
        c.fov = 90;
        return c;
    };
    std::vector<decal::Instance> one(1);
    for (int i = 0; i < 3; ++i) {
        one[0].pos[i] = hitPos[i];
        one[0].n[i] = hitN[i];
    }
    one[0].roll = 0.7f;
    one[0].variant = 0;
    const wr::Camera cam = camAt(40.f);
    wr::render(m, cam, base, nullptr);
    wr::render(m, cam, with, nullptr, &one, &dt);
    int x0, y0, x1, y1;
    const int nd = diffCount(base, with, &x0, &y0, &x1, &y1);
    std::printf("decal changed %d px, bbox %d,%d..%d,%d\n", nd, x0, y0, x1, y1);
    check(nd > 10, "decal is visible in front of the wall");
    check(nd > 0 && x0 > W / 2 - 60 && x1 < W / 2 + 60 && y0 > H / 2 - 60 && y1 < H / 2 + 60,
          "changes are confined around the aim point");

    {
        long dsum = 0;
        for (size_t i = 0; i < base.px.size(); ++i) {
            int a = int(base.px[i] & 255) + int((base.px[i] >> 8) & 255) +
                    int((base.px[i] >> 16) & 255);
            int b = int(with.px[i] & 255) + int((with.px[i] >> 8) & 255) +
                    int((with.px[i] >> 16) & 255);
            dsum += b - a;
        }
        check(dsum < 0, "bullet hole darkens the wall");
    }

    {
        const wr::Camera cb = camAt(-40.f);
        wr::render(m, cb, behind0, nullptr);
        wr::render(m, cb, behind1, nullptr, &one, &dt);
        check(diffCount(behind0, behind1) == 0, "no decal when viewed from behind the surface");
    }

    {
        std::vector<decal::Instance> fl = one;
        for (int i = 0; i < 3; ++i) {
            fl[0].pos[i] += hitN[i] * 6.f;
        }
        wr::Framebuffer f2;
        f2.resize(W, H);
        wr::render(m, cam, f2, nullptr, &fl, &dt);
        check(diffCount(base, f2) == 0, "decal off the surface plane (floating) is not drawn");
    }

    {
        std::vector<decal::Instance> many;
        uint32_t rng = 7;
        for (int i = 0; i < decal::kMaxInstances; ++i) {
            decal::Instance d = one[0];
            rng = rng * 1664525u + 1013904223u;
            const float a = (int((rng >> 8) % 61) - 30) * 1.f,
                        b = (int((rng >> 16) % 41) - 20) * 1.f;
            const float t[3] = {-hitN[1], hitN[0], 0};
            d.pos[0] += t[0] * a;
            d.pos[1] += t[1] * a;
            d.pos[2] += b;
            d.variant = i % 5;
            d.roll = float(i);
            many.push_back(d);
        }
        wr::Framebuffer f3;
        f3.resize(W, H);
        auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < 20; ++k) {
            wr::render(m, cam, f3, nullptr, &many, &dt);
        }
        auto t1 = std::chrono::steady_clock::now();
        for (int k = 0; k < 20; ++k) {
            wr::render(m, cam, f3, nullptr, nullptr, nullptr);
        }
        auto t2 = std::chrono::steady_clock::now();
        const double withMs = std::chrono::duration<double, std::milli>(t1 - t0).count() / 20,
                     baseMs = std::chrono::duration<double, std::milli>(t2 - t1).count() / 20;
        std::printf("worst case, 300 decals stacked point-blank: %.2f ms/frame vs %.2f ms without "
                    "(desktop, 640x360)\n",
                    withMs,
                    baseMs);

        std::vector<decal::Instance> far = many;
        for (decal::Instance &d : far) {
            for (int i = 0; i < 3; ++i) {
                d.pos[i] += (d.pos[i] - hitPos[i]) * 3.f;
            }
        }
        const wr::Camera farCam = camAt(150.f);
        wr::Framebuffer f4;
        f4.resize(W, H);
        auto t3 = std::chrono::steady_clock::now();
        for (int k = 0; k < 20; ++k) {
            wr::render(m, farCam, f4, nullptr, &far, &dt);
        }
        auto t4 = std::chrono::steady_clock::now();
        for (int k = 0; k < 20; ++k) {
            wr::render(m, farCam, f4, nullptr, nullptr, nullptr);
        }
        auto t5 = std::chrono::steady_clock::now();
        const double farWith = std::chrono::duration<double, std::milli>(t4 - t3).count() / 20,
                     farBase = std::chrono::duration<double, std::milli>(t5 - t4).count() / 20;
        std::printf("typical, 300 decals from 150 units: +%.2f ms/frame (%.2f vs %.2f)\n",
                    farWith - farBase,
                    farWith,
                    farBase);
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
        (void)farWith;
        (void)farBase;
#else
        check(farWith - farBase < 3.0, "300 spread-out decals add < 3 ms per frame on desktop");
#endif
        if (argc >= 3) {
            std::vector<decal::Instance> burst;
            uint32_t r2 = 99;
            for (int i = 0; i < 10; ++i) {
                decal::Instance d = one[0];
                r2 = r2 * 1664525u + 1013904223u;
                const float a2 = (int((r2 >> 8) % 41) - 20) * 1.f,
                            b2 = (int((r2 >> 16) % 31) - 15) * 1.f;
                const float t[3] = {-hitN[1], hitN[0], 0};
                d.pos[0] += t[0] * a2;
                d.pos[1] += t[1] * a2;
                d.pos[2] += b2;
                d.variant = i % 5;
                d.roll = float(i) * 1.3f;
                burst.push_back(d);
            }
            wr::Framebuffer f5;
            f5.resize(W, H);
            wr::render(m, camAt(70.f), f5, nullptr, &burst, &dt);
            if (FILE *o = std::fopen(argv[2], "wb")) {
                std::fprintf(o, "P6 %d %d 255\n", f5.w, f5.h);
                for (uint32_t c : f5.px) {
                    unsigned char rgb[3] = {uint8_t(c), uint8_t(c >> 8), uint8_t(c >> 16)};
                    std::fwrite(rgb, 1, 3, o);
                }
                std::fclose(o);
            }
        }
    }

    {
        Game g;
        g.init(root, "de_dust2");
        float yaw = 0;
        g.takeSpawnYaw(yaw);
        UserCmd idle;
        idle.yaw = yaw;
        for (int i = 0; i < 150; ++i) {
            g.tick(idle, 0.01f);
        }
        check(g.decals().empty(), "no decals before the first shot");
        UserCmd fire = idle;
        fire.fire = true;
        for (int i = 0; i < 60; ++i) {
            g.tick(fire, 0.01f);
        }
        const size_t n6 = g.decals().size(), rounds = g.shotLog().size();
        std::printf("%zu rounds -> %zu decals\n", rounds, n6);

        check(rounds >= 4 && n6 >= rounds && n6 <= 2 * rounds,
              "a burst at a wall leaves one decal per surface hit (1-2 per round)");
        bool onSurface = true, unit = true;
        for (const decal::Instance &d : g.decals()) {
            const float nl = std::sqrt(d.n[0] * d.n[0] + d.n[1] * d.n[1] + d.n[2] * d.n[2]);
            if (std::fabs(nl - 1.f) > 1e-3f) {
                unit = false;
            }
            const float a[3] = {d.pos[0] + d.n[0] * 2.f,
                                d.pos[1] + d.n[1] * 2.f,
                                d.pos[2] + d.n[2] * 2.f},
                        b[3] = {d.pos[0] - d.n[0] * 2.f,
                                d.pos[1] - d.n[1] * 2.f,
                                d.pos[2] - d.n[2] * 2.f},
                        zz[3] = {0, 0, 0};
            const SweepResult r = sweepWorld(g.world(), a, b, zz, zz);
            if (!r.hit || std::fabs(r.fraction - 0.5f) > 0.1f) {
                onSurface = false;
            }
        }
        check(unit, "decal normals are unit length");
        check(onSurface, "every decal sits on a map surface");
        static const char *kGuns[] = {"m249", "m4a1", "ak47", "galil", "famas", "mp5"};
        int gi = 0;
        g.onCommand(std::string("give ") + kGuns[gi]);
        g.arsenal().select(cs::idFromName(kGuns[gi]));
        for (int i = 0; i < 12000; ++i) {
            UserCmd c = fire;
            if (g.arsenal().clip() == 0) {
                c.fire = false;
                c.reload = true;
            }
            if (g.arsenal().clip() == 0 && g.arsenal().reserve() == 0 && !g.arsenal().reloading()) {
                gi = (gi + 1) % 6;
                g.onCommand(std::string("give ") + kGuns[gi]);
                g.arsenal().select(cs::idFromName(kGuns[gi]));
            }
            g.tick(c, 0.01f);
        }
        std::printf(
            "after sustained fire: %zu decals (cap %d)\n", g.decals().size(), decal::kMaxInstances);
        check(g.decals().size() == size_t(decal::kMaxInstances),
              "decal count is capped at kMaxInstances");
        g.clearDecals();
        check(g.decals().empty(), "clearDecals empties the list");
        check(!g.puffs().empty() && g.puffs().size() <= size_t(puff::kMaxInstances),
              "impacts spawn capped smoke puffs");
        for (int i = 0; i < 120; ++i) {
            g.updateEffects(0.01f);
        }
        check(g.puffs().empty(), "puffs expire after their animation");
        puff::Sprites ps;
        bool loaded = true;
        for (int i = 0; i < puff::kVariants; ++i) {
            std::vector<uint8_t> b;
            loaded = readFile(root + "sprites/wall_puff" + std::to_string(i + 1) + ".spr", b) &&
                     ps.s[i].parse(b.data(), b.size()) && ps.s[i].frames.size() == 30 && loaded;
        }
        check(loaded, "wall_puff1..4 load with 30 frames");
        for (int i = 0; i < 40 && g.puffs().empty(); ++i) {
            g.tick(idle, 0.05f);
        }
        g.onCommand("give m4a1");
        g.onCommand("respawn");
        for (int i = 0; i < 150; ++i) {
            g.tick(idle, 0.01f);
        }
        for (int i = 0; i < 200 && g.puffs().empty(); ++i) {
            g.tick(fire, 0.01f);
        }
        g.updateEffects(0.15f);
        const auto &pl = g.player();
        wr::Camera pc{{pl.origin[0], pl.origin[1], pl.origin[2] + g.viewHeight()}, 0, yaw, 0, 90};
        wr::Framebuffer a0, a1;
        a0.resize(640, 360);
        a1.resize(640, 360);
        wr::render(*g.map(), pc, a0);
        wr::render(*g.map(), pc, a1, nullptr, nullptr, nullptr, &g.puffs(), &ps);
        check(a0.px != a1.px, "a puff is visible after a shot");
        if (argc > 2) {
            FILE *o = std::fopen("puff.ppm", "wb");
            std::fprintf(o, "P6 640 360 255\n");
            for (uint32_t c : a1.px) {
                std::fwrite(&c, 1, 3, o);
            }
            std::fclose(o);
        }
    }

    {
        decal::Textures bt;
        std::string berr;
        check(bt.loadWad(bytes, &berr) && bt.blood(0) && bt.blood(5) &&
                  bt.slot(decal::kGunshotVariants) && bt.slot(0),
              "decals.wad also yields {blood1..6");
        Game g;
        g.init(root, "de_dust2");
        float yaw = 0;
        g.takeSpawnYaw(yaw);
        UserCmd idle;
        idle.yaw = yaw;
        for (int i = 0; i < 150; ++i) {
            g.tick(idle, 0.01f);
        }
        const auto &pl = g.player();
        const float k = 0.0174532925f, fx = std::cos(yaw * k), fy = std::sin(yaw * k);
        const float eye[3] = {pl.origin[0], pl.origin[1], pl.origin[2] + g.viewHeight()};
        const float far3[3] = {eye[0] + fx * 600.f, eye[1] + fy * 600.f, eye[2]}, zz[3] = {0, 0, 0};
        const SweepResult wall = sweepWorld(g.world(), eye, far3, zz, zz);
        const float wallDist = wall.hit ? wall.fraction * 600.f : 600.f,
                    td = wallDist > 160.f ? wallDist - 100.f : wallDist * 0.4f;
        std::printf("wall %.0f units ahead, target at %.0f\n", wallDist, td);
        Target t{};
        t.pos[0] = eye[0] + fx * td;
        t.pos[1] = eye[1] + fy * td;
        t.pos[2] = eye[2];
        t.yaw = yaw + 180.f;
        t.ct = false;
        t.health = 100000;
        g.setTargets({t});
        check(g.decals().empty(), "no decals before shooting the target");
        UserCmd fire = idle;
        fire.fire = true;
        for (int i = 0; i < 40; ++i) {
            g.tick(fire, 0.01f);
        }
        int blood = 0, holes = 0;
        bool onSurface = true, behind = true;
        for (const decal::Instance &d : g.decals()) {
            if (d.variant < decal::kGunshotVariants) {
                ++holes;
                continue;
            }
            ++blood;
            const float a[3] = {d.pos[0] + d.n[0] * 2.f,
                                d.pos[1] + d.n[1] * 2.f,
                                d.pos[2] + d.n[2] * 2.f},
                        b[3] = {d.pos[0] - d.n[0] * 2.f,
                                d.pos[1] - d.n[1] * 2.f,
                                d.pos[2] - d.n[2] * 2.f};
            const SweepResult r = sweepWorld(g.world(), a, b, zz, zz);
            if (!r.hit || std::fabs(r.fraction - 0.5f) > 0.1f) {
                onSurface = false;
            }
            const float dx = d.pos[0] - eye[0], dy = d.pos[1] - eye[1];
            if (dx * fx + dy * fy < td) {
                behind = false;
            }
        }
        std::printf("%zu shots at the target -> %d blood decals, %d bullet holes\n",
                    g.shotLog().size(),
                    blood,
                    holes);
        check(blood > 0, "hitting a body leaves blood decals on the world behind it");
        check(onSurface, "every blood decal sits on a map surface");
        check(behind, "blood is stamped behind the victim, along the bullet's direction");
        check(blood <= int(g.shotLog().size()) * 4, "at most 4 splats per hit");
        if (blood > 0) {
            wr::Camera bc{{eye[0], eye[1], eye[2]}, 0, yaw, 0, 90};
            wr::Framebuffer b0, b1;
            b0.resize(640, 360);
            b1.resize(640, 360);
            wr::render(*g.map(), bc, b0);
            wr::render(*g.map(), bc, b1, nullptr, &g.decals(), &bt);
            check(b0.px != b1.px, "blood decals are visible on the wall");
            if (argc > 2) {
                FILE *o = std::fopen("blood.ppm", "wb");
                std::fprintf(o, "P6 640 360 255\n");
                for (uint32_t c : b1.px) {
                    unsigned char rgb[3] = {uint8_t(c), uint8_t(c >> 8), uint8_t(c >> 16)};
                    std::fwrite(rgb, 1, 3, o);
                }
                std::fclose(o);
            }
        }

        Game g2;
        g2.init(root, "de_dust2");
        float y2 = 0;
        g2.takeSpawnYaw(y2);
        UserCmd i2;
        i2.yaw = y2;
        for (int i = 0; i < 150; ++i) {
            g2.tick(i2, 0.01f);
        }
        UserCmd f2 = i2;
        f2.fire = true;
        for (int i = 0; i < 40; ++i) {
            g2.tick(f2, 0.01f);
        }
        int b2 = 0;
        for (const decal::Instance &d : g2.decals()) {
            if (d.variant >= decal::kGunshotVariants) {
                ++b2;
            }
        }
        check(b2 == 0, "shooting only a wall makes no blood");
    }
    std::printf(g_fail ? "%d FAILED\n" : "all decal checks passed\n", g_fail);
    return g_fail ? 1 : 0;
}
