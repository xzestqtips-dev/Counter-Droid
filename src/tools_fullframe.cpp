#include <SDL3/SDL.h>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include "game/game.h"
#include "render/world_raster.h"
#include "render/player_view.h"
#include "render/viewmodel.h"
#include "render/brass_view.h"
#include "render/drop_view.h"
#include "render/game_hud.h"
#include "render/crosshair.h"
#include "render/skybox.h"
#include "render/puff.h"

static const int W = 1280, H = 720, IW = 960, IH = 540;

struct BotAnim {
    pv::Actor a;
    int hp = 100, shots = 0;
    float flinch = 0, shoot = 0;
    bool alive = true;
};

struct Rig {
    std::string assets, out;
    SDL_Surface *surf = nullptr;
    SDL_Renderer *r = nullptr;
    SDL_Texture *wtex = nullptr;
    Game g;
    wr::Skybox sky;
    decal::Textures dt;
    puff::Sprites ps;
    pv::PlayerView pvw;
    ViewModel vm;
    BrassView brass;
    DropView drop;
    GameHud hud;
    wr::Framebuffer fb;
    std::map<int, BotAnim> anim;
    float light[3] = {1, 1, 1};
    int dlSeed = 0;

    bool init() {
        surf = SDL_CreateSurface(W, H, SDL_PIXELFORMAT_RGBA32);
        r = SDL_CreateSoftwareRenderer(surf);
        if (!r) {
            return false;
        }
        g.init(assets, "de_dust2", true);
        static const char *fn[6] = {"ft", "bk", "lf", "rt", "up", "dn"};
        for (int i = 0; i < 6; ++i) {
            size_t n = 0;
            void *d = SDL_LoadFile((assets + "sky/des/" + fn[i] + ".png").c_str(), &n);
            if (d) {
                sky.setFace(wr::Skybox::Face(i), (const uint8_t *)d, int(n));
                SDL_free(d);
            }
        }
        sky.finish();
        {
            size_t n = 0;
            void *d = SDL_LoadFile((assets + "decals.wad").c_str(), &n);
            if (d) {
                std::vector<uint8_t> b((uint8_t *)d, (uint8_t *)d + n);
                SDL_free(d);
                dt.loadWad(std::move(b));
            }
        }
        for (int i = 0; i < puff::kVariants; ++i) {
            ps.s[i].load(assets + "sprites/wall_puff" + std::to_string(i + 1) + ".spr");
        }
        pvw.load(assets + "models/player/", mdl::defaultFileReader());
        vm.init(r, assets + "models/");
        brass.init(r, assets + "models/");
        drop.init(r, assets + "models/");
        hud.init(r, assets);
        return true;
    }

    void animate(float dt) {
        std::map<int, BotAnim> keep;
        for (const auto &bp : g.bots()) {
            const bot::Bot &b = *bp;
            auto it = anim.find(b.id);
            BotAnim ba = it != anim.end() ? it->second : BotAnim{};
            if (it == anim.end()) {
                ba.hp = b.health;
                ba.shots = b.shotsFired;
                ba.alive = b.alive;
            }
            pv::Actor &a = ba.a;
            for (int i = 0; i < 3; ++i) {
                a.pos[i] = b.origin[i];
            }
            a.yaw = b.yaw;
            a.model = b.model;
            a.weapon = b.weapon;
            if (!b.alive) {
                if (ba.alive) {
                    ba.alive = false;
                    a.variant = (a.variant + 1) % 3;
                    pvw.play(a, b.ducking ? pv::Action::CrouchDeath : pv::Action::Death);
                } else {
                    a.time += dt;
                }
            } else {
                if (!ba.alive) {
                    ba.alive = true;
                    ba.hp = b.health;
                    pvw.play(a, pv::Action::Idle);
                }
                const float spd = b.speed2D();
                if (b.health < ba.hp) {
                    ba.flinch = 0.35f;
                    a.variant ^= 1;
                    pvw.play(a, pv::Action::Flinch);
                }
                ba.hp = b.health;
                if (b.shotsFired != ba.shots) {
                    ba.shots = b.shotsFired;
                    ba.shoot = 0.25f;
                }
                pv::Action want = pv::Action::Idle;
                if (ba.flinch > 0) {
                    want = pv::Action::Flinch;
                } else if (b.ducking) {
                    want = spd > 20 ? pv::Action::CrouchRun : pv::Action::Crouch;
                } else if (spd > 150) {
                    want = pv::Action::Run;
                } else if (spd > 20) {
                    want = pv::Action::Walk;
                } else if (b.reloadingNow()) {
                    want = pv::Action::Reload;
                } else if (ba.shoot > 0) {
                    want = pv::Action::Shoot;
                }
                ba.flinch = std::max(0.f, ba.flinch - dt);
                ba.shoot = std::max(0.f, ba.shoot - dt);
                if (want != a.action) {
                    pvw.play(a, want);
                } else {
                    a.time += dt;
                }
            }
            keep[b.id] = ba;
        }
        anim.swap(keep);
        g.clearActorPoses();
        if (const mdl::Model *hm = g.hitModel()) {
            std::vector<mdl::Mat34> bones;
            for (auto &kv : anim) {
                if (kv.second.alive && pvw.poseReference(*hm, kv.second.a, bones)) {
                    g.setActorPose(kv.first, bones, kv.second.a.pos, kv.second.a.yaw);
                }
            }
        }
    }

    void step(UserCmd c, float dt = 0.01f) {
        g.tick(c, dt);
        const PlayerState &ps_ = g.player();
        const cs::Events ev = g.takeEvents();
        const cs::Arsenal &ar = g.arsenal();
        if (ar.current() != vm.weapon()) {
            vm.setWeapon(ar.current());
        }
        vm.feed(ev, ar);
        vm.update(dt);
        const float eye[3] = {ps_.origin[0], ps_.origin[1], ps_.origin[2] + g.viewHeight()};
        float port[3], fw[3], rt[3], up[3];
        while (vm.takeEject(eye, ps_.pitch, ps_.yaw, g.viewPunch(), port)) {
            vm::angleVectors(ps_.pitch, ps_.yaw, 0.f, fw, rt, up);
            g.ejectBrass(brass::shellFor(vm.weapon()), port, fw, rt, up);
        }
        g.updateEffects(dt);
        animate(dt);
        g.takeWorldSounds();
        g.takeShotSounds();
    }

    void shot(const char *name) {
        const PlayerState &p = g.player();
        const cs::Vec3 pu = g.viewPunch();
        wr::Camera cam{{p.origin[0], p.origin[1], p.origin[2] + g.viewHeight()},
                       p.pitch + pu.x,
                       p.yaw + pu.y,
                       pu.z,
                       float(g.arsenal().fov())};
        const float k = 0.01745329252f;
        cam.fov =
            2.f * std::atan(std::tan(cam.fov * 0.5f * k) * (float(IW) / IH) / (4.f / 3.f)) / k;
        pvw.setWeapon(cs::name(g.arsenal().current()));
        std::vector<pv::Actor> actors;
        for (auto &kv : anim) {
            actors.push_back(kv.second.a);
        }
        fb.resize(IW, IH);
        wr::render(*g.map(), cam, fb, &sky, &g.decals(), &dt, &g.puffs(), &ps);
        pvw.render(g.map(), actors, cam, fb);
        const float lvl = vm.flashLevel();
        if (lvl > 0.f) {
            float f[3], rr[3], u[3];
            vm::angleVectors(cam.pitch, cam.yaw, cam.roll, f, rr, u);
            const float pos[3] = {cam.eye[0] + f[0] * 28 + u[0] * -4,
                                  cam.eye[1] + f[1] * 28 + u[1] * -4,
                                  cam.eye[2] + f[2] * 28 + u[2] * -4};
            const float col[3] = {lvl, .82f * lvl, .55f * lvl};
            wr::addDlight(fb, cam, pos, 100.f + float(dlSeed++ & 31), col);
        }
        if (!wtex) {
            wtex =
                SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, IW, IH);
            SDL_SetTextureScaleMode(wtex, SDL_SCALEMODE_LINEAR);
        }
        SDL_UpdateTexture(wtex, nullptr, fb.px.data(), IW * 4);
        SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
        SDL_RenderClear(r);
        SDL_RenderTexture(r, wtex, nullptr, nullptr);
        float tgt[3] = {1, 1, 1};
        if (wr::lightAtPoint(*g.map(), cam.eye, tgt)) {
            for (float &c : tgt) {
                c = c < .15f ? .15f : (c > 1 ? 1 : c);
            }
        } else {
            for (float &c : tgt) {
                c = 1;
            }
        }
        for (int i = 0; i < 3; ++i) {
            light[i] = tgt[i];
        }
        drop.draw(r, W, H, g.map(), cam, g.drops(), &fb);
        drop.draw(r, W, H, g.map(), cam, g.nadeBodies(), &fb);
        brass.draw(r, W, H, cam, g.casings(), light, &fb);
        vm.draw(r, W, H, p.pitch, p.yaw, pu, g.arsenal().fov(), light);
        ui::drawCrosshair(r, W * .5f, H * .5f, 1.f, 0, 1);
        const float fl = g.flashAmount(), sm = g.smokeAmount();
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        const SDL_FRect full{0, 0, float(W), float(H)};
        if (sm > .01f) {
            SDL_SetRenderDrawColor(r, 40, 41, 46, Uint8(sm * 245.f));
            SDL_RenderFillRect(r, &full);
        }
        if (fl > .01f) {
            SDL_SetRenderDrawColor(r, 255, 255, 255, Uint8(fl * 255.f));
            SDL_RenderFillRect(r, &full);
        }
        const auto &a = g.arsenal();
        const bool gun = a.clip() > 0 || a.reserve() > 0;
        const bool melee = a.current() == cs::Id::Knife || a.current() == cs::Id::HEGrenade ||
                           a.current() == cs::Id::Flashbang || a.current() == cs::Id::Smoke;
        hud.draw(r,
                 W,
                 H,
                 0.5f,
                 g.health(),
                 g.economy().armor(),
                 g.economy().helmet(),
                 g.money(),
                 gun && !melee ? a.clip() : -1,
                 a.reserve());
        SDL_RenderPresent(r);
        SDL_SaveBMP(surf, (out + name + ".bmp").c_str());
        std::printf("saved %s (health %d, decals %zu, puffs %zu, nades %zu)\n",
                    name,
                    g.health(),
                    g.decals().size(),
                    g.puffs().size(),
                    g.nadeBodies().size());
    }
};

int main(int argc, char **argv) {
    Rig R;
    R.assets = argc > 1 ? argv[1] : "assets/cstrike/";
    R.out = argc > 2 ? argv[2] : "./";
    SDL_Init(0);
    if (!R.init()) {
        std::printf("init failed\n");
        return 1;
    }
    Game &g = R.g;
    g.newGame(true, 8, 5);
    g.onCommand("give ak47");
    g.onCommand("slot1");
    for (int i = 0; i < 400; ++i) {
        R.step(UserCmd{});
    }

    const float mn[3] = {-16, -16, -36}, mx[3] = {16, 16, 36}, z3[3] = {0, 0, 0};
    auto floorAt = [&](float x, float y, float z, float out[3]) {
        const float a[3] = {x, y, z + 36}, b[3] = {x, y, z - 4096};
        SweepResult r = sweepWorld(g.world(), a, b, mn, mx);
        out[0] = r.endpos[0];
        out[1] = r.endpos[1];
        out[2] = r.endpos[2];
    };
    float S[3] = {}, yawTo = 0, dClear = 0, bestScore = -1;
    for (const map::Spawn &sp : g.map()->spawns()) {
        float f[3];
        floorAt(sp.origin[0], sp.origin[1], sp.origin[2], f);
        for (int ang = 0; ang < 360; ang += 10) {
            const float c = std::cos(ang * .0174533f), s2 = std::sin(ang * .0174533f);
            float m = 1e9f, side = 1e9f;
            for (float off : {-25.f, 0.f, 25.f}) {
                const float cc = std::cos((ang + off) * .0174533f),
                            ss = std::sin((ang + off) * .0174533f),
                            e[3] = {f[0] + cc * 1500, f[1] + ss * 1500, f[2] + 17},
                            o[3] = {f[0], f[1], f[2] + 17};
                SweepResult r = sweepWorld(g.world(), o, e, z3, z3);
                const float d = r.fraction * 1500;
                if (off == 0.f) {
                    m = d;
                } else {
                    side = std::min(side, d);
                }
            }
            (void)c;
            (void)s2;
            if (m < 520 || m > 800 || side < 380) {
                continue;
            }
            const float score = side + (800 - m) * .3f;
            if (score > bestScore) {
                bestScore = score;
                S[0] = f[0];
                S[1] = f[1];
                S[2] = f[2];
                yawTo = float(ang);
                dClear = m;
            }
        }
    }
    std::printf("spot (%.0f %.0f %.0f) yaw %.0f clear %.0f\n", S[0], S[1], S[2], yawTo, dClear);
    if (bestScore < 0) {
        return 2;
    }
    const float fc = std::cos(yawTo * .0174533f), fs = std::sin(yawTo * .0174533f);
    std::vector<int> enemies;
    for (const auto &bp : g.bots()) {
        if (!bp->ct) {
            enemies.push_back(bp->id);
        }
    }
    if (enemies.size() < 3) {
        std::printf("not enough enemies\n");
        return 3;
    }
    auto placeBots = [&]() {
        const float dA = dClear - 110.f;
        const float dist[3] = {dA, dA * .55f, dA * .78f}, lat[3] = {0, 95, -120};
        for (int i = 0; i < 3; ++i) {
            float p[3];
            floorAt(S[0] + fc * dist[i] - fs * lat[i], S[1] + fs * dist[i] + fc * lat[i], S[2], p);
            if (bot::Bot *b = g.botManager().byId(enemies[i])) {
                b->health = 100;
                b->spawn(p, yawTo + 180.f);
            }
        }
    };
    g.teleportPlayer(S[0], S[1], S[2], yawTo, 0);
    placeBots();
    const int pick = enemies[0];
    auto aim = [&](UserCmd &c, const bot::Bot &b, float dz) {
        const PlayerState &p = g.player();
        const float ex = p.origin[0], ey = p.origin[1], ez = p.origin[2] + g.viewHeight();
        const float dx = b.origin[0] - ex, dy = b.origin[1] - ey, dzz = b.origin[2] + dz - ez;
        c.yaw = std::atan2(dy, dx) / .0174533f;
        c.pitch = -std::atan2(dzz, std::sqrt(dx * dx + dy * dy)) / .0174533f;
    };
    for (int i = 0; i < 3; ++i) {
        UserCmd c;
        const bot::Bot *b = g.botManager().byId(pick);
        if (b) {
            aim(c, *b, 12);
        }
        R.step(c);
    }
    bool saved = false;
    for (int i = 0; i < 500 && !saved; ++i) {
        UserCmd c;
        const bot::Bot *b = g.botManager().byId(pick);
        if (!b) {
            break;
        }
        aim(c, *b, 12);
        c.fire = true;
        R.step(c);
        if (g.shotLog().size() >= 12 && R.vm.flashActive() && !g.dead()) {
            R.shot("1_combat");
            saved = true;
        }
    }
    if (!saved) {
        R.shot("1_combat_fallback");
    }
    {
        float q[3];
        floorAt(S[0] + fc * (dClear - 260.f), S[1] + fs * (dClear - 260.f), S[2], q);
        g.teleportPlayer(q[0], q[1], q[2], yawTo, 0);
        for (int i = 0; i < 20; ++i) {
            UserCmd c;
            c.yaw = yawTo;
            c.pitch = 4;
            R.step(c);
        }
        R.shot("1b_blood_and_holes");
        g.respawn(true);
        g.onCommand("give ak47");
        g.onCommand("slot1");
        g.teleportPlayer(S[0], S[1], S[2], yawTo, 0);
        std::printf("health after respawn %d\n", g.health());
    }

    auto settle = [&](int n) {
        for (int i = 0; i < n; ++i) {
            UserCmd c;
            c.yaw = g.player().yaw;
            c.pitch = -6;
            R.step(c);
        }
    };
    placeBots();
    g.teleportPlayer(S[0], S[1], S[2], yawTo, 0);
    settle(20);
    auto throwNade = [&](const char *give, const char *sel) {
        g.onCommand(give);
        g.onCommand(sel);
        settle(80);
        for (int i = 0; i < 25; ++i) {
            UserCmd c;
            c.yaw = g.player().yaw;
            c.pitch = -8;
            c.fire = true;
            R.step(c);
        }
        for (int i = 0; i < 5; ++i) {
            UserCmd c;
            c.yaw = g.player().yaw;
            c.pitch = -8;
            c.fire = false;
            R.step(c);
        }
    };
    throwNade("give hegrenade", "nade_he");
    bool sFlight = false, sBlast = false;
    size_t prevPuffs = g.puffs().size();
    for (int i = 0; i < 400 && !sBlast; ++i) {
        UserCmd c;
        c.yaw = g.player().yaw;
        c.pitch = -8;
        R.step(c);
        if (!sFlight && g.nadeBodies().size() && i > 25) {
            R.shot("2_he_flight");
            sFlight = true;
        }
        if (sFlight && g.nadeBodies().empty()) {
            for (int k = 0; k < 14; ++k) {
                R.step(c);
            }
            R.shot("3_he_blast");
            sBlast = true;
        }
    }
    settle(100);
    throwNade("give smokegrenade", "nade_smoke");
    for (int i = 0; i < 700; ++i) {
        UserCmd c;
        c.yaw = g.player().yaw;
        c.pitch = -8;
        R.step(c);
        if (i == 450) {
            R.shot("4_smoke");
            break;
        }
    }
    return 0;
}
