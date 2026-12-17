#include "game/game.h"
#include <cstdio>
#include <cmath>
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
static const float DT = 0.01f;

struct Sim {
    Game g;

    explicit Sim(float x, float y, float z, float yaw = 0) {
        g.init();
        teleport(x, y, z);
        cmd.yaw = yaw;
    }

    UserCmd cmd;

    void teleport(float x, float y, float z) {
        g.debugSetOrigin(x, y, z);
    }

    float maxz = -1e9f;

    void run(float secs) {
        for (int i = 0; i < int(secs / DT + 0.5f); ++i) {
            g.tick(cmd, DT);
            if (p().origin[2] > maxz) {
                maxz = p().origin[2];
            }
        }
    }

    const PlayerState &p() {
        return g.player();
    }
};

int main() {

    {
        Sim s(470, 0, 36.1f);
        s.cmd.forwardmove = 1;
        s.run(1.5f);
        CHECK(s.p().origin[2] > 120.f && !s.p().onGround,
              "ladder: walking into it climbs, z=%.1f onGround=%d (expect > 120, off the floor)",
              s.p().origin[2],
              s.p().onGround);
    }
    {
        Sim s(470, 0, 36.1f);
        s.cmd.forwardmove = 1;
        s.run(1.0f);
        s.cmd.forwardmove = 0;
        s.run(0.5f);
        float z = s.p().origin[2];
        s.run(0.5f);
        CHECK(std::fabs(s.p().origin[2] - z) < 1.f && !s.p().onGround,
              "ladder: no input = hold on, z %.1f -> %.1f",
              z,
              s.p().origin[2]);
    }
    {
        Sim s(470, 0, 36.1f);
        s.cmd.forwardmove = 1;
        s.run(1.0f);
        s.cmd.jump = true;
        s.g.tick(s.cmd, DT);
        s.cmd.jump = false;
        s.cmd.forwardmove = 0;
        s.run(0.2f);
        CHECK(s.p().velocity[0] < -100.f,
              "ladder: jump kicks you off the face (vx=%.0f, expect strongly negative)",
              s.p().velocity[0]);
    }
    {
        Sim s(800, 0, 40.f);
        s.run(0.3f);
        CHECK(s.g.waterLevel() == 3,
              "water: waterlevel=%d at z=40 inside a pool 80 deep (expect 3)",
              s.g.waterLevel());
        CHECK(std::fabs(s.p().velocity[2]) < 100.f,
              "water: sinks slowly, vz=%.1f (free fall would be ~-240)",
              s.p().velocity[2]);
    }
    {
        Sim s(800, 0, 40.f);
        s.cmd.jump = true;
        s.run(1.0f);
        CHECK(s.p().origin[2] > 60.f,
              "water: holding jump swims up, z=%.1f (expect > 60)",
              s.p().origin[2]);
    }
    {
        Sim s(0, 0, 36.1f);
        s.run(0.3f);
        CHECK(s.g.waterLevel() == 0, "dry land: waterlevel=%d (expect 0)", s.g.waterLevel());
    }
    {
        Sim s(0, 0, 60);
        s.run(1.5f);
        CHECK(s.p().onGround && std::fabs(s.p().origin[2] - 36.f) < 0.5f,
              "falls and lands on floor: z=%.2f onGround=%d (expect ~36)",
              s.p().origin[2],
              s.p().onGround);
    }
    {
        Sim s(0, 0, 36.1f);
        s.run(0.5f);
        float z0 = s.p().origin[2], maxz = z0;
        s.cmd.jump = true;
        for (int i = 0; i < 100; ++i) {
            s.g.tick(s.cmd, DT);
            s.cmd.jump = false;
            maxz = std::fmax(maxz, s.p().origin[2]);
        }
        CHECK(
            std::fabs((maxz - z0) - 45.f) < 3.f, "jump apex height %.1f units (CS ~45)", maxz - z0);
    }
    {
        Sim s(0, 0, 36.1f);
        s.cmd.forwardmove = 1;
        s.run(0.8f);
        s.g.tick(s.cmd, DT);
        float spd = std::hypot(s.p().velocity[0], s.p().velocity[1]);
        CHECK(std::fabs(spd - 221.f) < 3.f,
              "ground speed caps at the weapon maxspeed (AK-47): %.1f (expect 221)",
              spd);
    }
    {
        Sim s(0, 0, 36.1f);
        s.run(0.3f);
        s.cmd.duck = true;
        s.run(1.0f);
        CHECK(s.p().ducking && s.p().onGround && std::fabs(s.p().origin[2] - 18.f) < 1.f,
              "duck: ducking=%d z=%.2f (expect ~18)",
              s.p().ducking,
              s.p().origin[2]);
    }

    {
        Sim s(0, 0, 36.1f);
        s.run(0.3f);
        s.cmd.jump = true;
        s.g.tick(s.cmd, DT);
        CHECK(std::fabs(s.p().velocity[2] - 260.3f) < 1.f,
              "jump launch: vz=%.1f (sqrt(2*800*45)=268.3 minus the first tick of gravity)",
              s.p().velocity[2]);
    }
    {
        Sim s(0, 0, 36.1f);
        s.run(0.3f);
        s.cmd.jump = true;
        s.g.tick(s.cmd, DT);
        s.cmd.jump = false;
        int n = 1;
        while (!s.p().onGround && n < 300) {
            s.g.tick(s.cmd, DT);
            ++n;
        }
        CHECK(std::fabs(n * DT - 0.67f) < 0.03f,
              "standing jump air time %.2f s (expect ~0.67)",
              n * DT);
    }
    {
        Sim s(0, 0, 36.1f);
        s.run(0.3f);
        s.cmd.jump = true;
        int takeoffs = 0;
        bool prev = s.p().onGround;
        for (int i = 0; i < 300; ++i) {
            s.g.tick(s.cmd, DT);
            if (prev && !s.p().onGround) {
                ++takeoffs;
            }
            prev = s.p().onGround;
        }
        CHECK(takeoffs == 1, "holding jump = one hop, no autohop/pogo (takeoffs=%d)", takeoffs);
    }

    {
        auto hop = [](int late, float &takeoff, float &vz) {
            Sim s(0, 0, 36.1f, 270);
            s.cmd.forwardmove = 1;
            s.run(1.5f);
            s.cmd.jump = true;
            s.g.tick(s.cmd, DT);
            s.cmd.jump = false;
            while (!s.p().onGround) {
                s.g.tick(s.cmd, DT);
            }
            for (int i = 0; i < late; ++i) {
                s.g.tick(s.cmd, DT);
            }
            s.cmd.jump = true;
            s.g.tick(s.cmd, DT);
            takeoff = std::hypot(s.p().velocity[0], s.p().velocity[1]);
            vz = s.p().velocity[2];
        };
        float t0, z0, t1, z1, t5, z5, t100, z100;
        hop(0, t0, z0);
        hop(1, t1, z1);
        hop(5, t5, z5);
        hop(100, t100, z100);
        CHECK(std::fabs(t0 - 221.f) < 1.f,
              "perfect hop (jump on the first ground frame) keeps full speed: %.1f",
              t0);
        CHECK(t1 < 221.f * 0.95f && t1 > 221.f * 0.85f,
              "one frame late costs speed (friction + fuser2): %.1f (expect ~197)",
              t1);
        CHECK(t5 < 221.f * 0.70f, "five frames late: %.1f (expect ~137)", t5);
        CHECK(std::fabs(t100 - 221.f) < 2.f,
              "after >1.3 s on the ground the slowdown has expired: %.1f",
              t100);
        CHECK(z0 < 235.f && z100 > 255.f,
              "quick re-jump is weaker (fuser2 scales vz): %.1f vs %.1f after a long rest",
              z0,
              z100);
    }

    {
        Sim s(0, 0, 36.1f, 270);
        s.cmd.walk = true;
        s.cmd.forwardmove = 1;
        s.run(1.5f);
        float spd = std::hypot(s.p().velocity[0], s.p().velocity[1]);
        CHECK(std::fabs(spd - 0.52f * 221.f) < 1.5f,
              "walk speed %.1f (expect 0.52 x 221 = %.1f)",
              spd,
              0.52f * 221.f);
    }
    {
        Sim s(0, 0, 36.1f, 270);
        s.cmd.walk = true;
        s.cmd.forwardmove = 1;
        s.cmd.sidemove = 1;
        s.run(1.5f);
        float spd = std::hypot(s.p().velocity[0], s.p().velocity[1]);
        CHECK(std::fabs(spd - 0.52f * 221.f) < 1.5f,
              "diagonal walk is not faster than straight: %.1f",
              spd);
    }
    {
        Sim s(0, 0, 36.1f, 270);
        s.cmd.walk = true;
        s.cmd.forwardmove = 1;
        s.run(0.3f);
        s.cmd.duck = true;
        s.run(2.0f);
        float spd = std::hypot(s.p().velocity[0], s.p().velocity[1]);
        CHECK(s.p().ducking && std::fabs(spd - 0.333f * 221.f) < 1.5f,
              "walk + crouch moves at normal crouch speed: %.1f",
              spd);
    }

    {
        Sim s(0, 0, 36.1f);
        s.run(0.3f);
        s.cmd.duck = true;
        s.run(0.2f);
        CHECK(!s.p().ducking && s.g.viewHeight() < 17.f && s.g.viewHeight() > 0.f,
              "mid-duck (0.2 s): still standing hull, view sinking: view=%.2f",
              s.g.viewHeight());
        s.run(0.3f);
        CHECK(s.p().ducking && std::fabs(s.g.viewHeight() - 12.f) < 0.01f &&
                  std::fabs(s.p().origin[2] - 18.f) < 0.5f,
              "duck done (0.5 s): hull 36, view=%.2f (expect 12), origin z=%.2f (expect 18)",
              s.g.viewHeight(),
              s.p().origin[2]);
    }
    {
        Sim s(0, 0, 36.1f);
        s.run(0.3f);
        float eyeStand = s.p().origin[2] + s.g.viewHeight();
        s.cmd.duck = true;
        s.run(1.0f);
        float eyeDuck = s.p().origin[2] + s.g.viewHeight();
        CHECK(std::fabs(eyeStand - 53.f) < 0.5f && std::fabs(eyeDuck - 30.f) < 0.5f,
              "eye height above floor: standing %.1f (expect 53), ducked %.1f (expect 30)",
              eyeStand,
              eyeDuck);
    }
    {
        Sim s(0, 0, 36.1f);
        s.run(0.3f);
        s.cmd.duck = true;
        s.run(1.0f);
        s.cmd.forwardmove = 1;
        s.run(1.5f);
        float spd = std::hypot(s.p().velocity[0], s.p().velocity[1]);
        CHECK(std::fabs(spd - 221.f * 0.333f) < 2.f,
              "crouch-walk speed %.1f (expect maxspeed*0.333 = %.1f)",
              spd,
              221.f * 0.333f);
    }
    {
        Sim s(0, 0, 36.1f);
        s.run(0.3f);
        s.cmd.duck = true;
        s.run(1.0f);
        s.cmd.duck = false;
        s.run(0.1f);
        CHECK(!s.p().ducking && std::fabs(s.p().origin[2] - 36.f) < 0.5f,
              "release duck in the open: stands up at once, z=%.2f (expect 36)",
              s.p().origin[2]);
    }
    {
        Sim s(0, 0, 36.1f);
        s.run(0.3f);
        s.cmd.duck = true;
        s.run(1.0f);
        s.cmd.duck = false;
        float real = 53.f, cam[3];
        s.g.tick(s.cmd, DT);
        cam[0] = s.p().origin[2] + s.g.viewHeight();
        s.run(0.04f);
        cam[1] = s.p().origin[2] + s.g.viewHeight();
        s.run(0.07f);
        cam[2] = s.p().origin[2] + s.g.viewHeight();
        CHECK(cam[0] < 35.f && cam[1] > cam[0] && cam[1] < real - 1.f &&
                  std::fabs(cam[2] - real) < 0.1f && std::fabs(s.p().origin[2] - 36.f) < 0.5f,
              "stand-up camera eases over 0.1 s: eye %.1f -> %.1f -> %.1f (real 53), hull snaps "
              "immediately",
              cam[0],
              cam[1],
              cam[2]);
    }
    {
        Sim s(0, 0, 36.1f);
        s.run(0.3f);
        s.cmd.duck = true;
        s.run(1.0f);
        float z0 = s.p().origin[2], m = z0;
        s.cmd.jump = true;
        for (int i = 0; i < 100; ++i) {
            s.g.tick(s.cmd, DT);
            s.cmd.jump = false;
            m = std::fmax(m, s.p().origin[2]);
        }
        CHECK(std::fabs((m - z0) - 45.f) < 3.f,
              "jump while crouched: apex %.1f units (CS ~45)",
              m - z0);
    }
    {
        Sim s(0, 0, 36.1f);
        s.run(0.3f);
        s.cmd.jump = true;
        s.g.tick(s.cmd, DT);
        s.cmd.jump = false;
        s.run(0.2f);
        float zb = s.p().origin[2];
        s.cmd.duck = true;
        s.g.tick(s.cmd, DT);
        CHECK(s.p().ducking && !s.p().onGround && std::fabs(s.p().origin[2] - zb) < 3.f &&
                  std::fabs(s.g.viewHeight() - 12.f) < 0.01f,
              "duck in mid-air snaps to the duck hull (feet pull up 18), origin kept: dz=%.2f "
              "view=%.2f",
              s.p().origin[2] - zb,
              s.g.viewHeight());
    }
    {
        Sim s(0, 380, 36.1f, 90);
        s.cmd.forwardmove = 1;
        s.run(1.5f);
        CHECK(s.p().origin[1] < 385.f,
              "standing player can't enter the 50-unit crawl space: y=%.1f (stops at ~384)",
              s.p().origin[1]);
    }
    {
        Sim s(0, 380, 36.1f, 90);
        s.run(0.3f);
        s.cmd.duck = true;
        s.cmd.forwardmove = 1;
        s.run(4.0f);
        CHECK(s.p().ducking && s.p().origin[1] > 420.f,
              "crouched player crawls in: y=%.1f z=%.1f",
              s.p().origin[1],
              s.p().origin[2]);
    }
    {
        Sim s(0, 380, 36.1f, 90);
        s.run(0.3f);
        s.cmd.duck = true;
        s.cmd.forwardmove = 1;
        s.run(3.0f);
        float yIn = s.p().origin[1];
        s.cmd.duck = false;
        s.cmd.forwardmove = 0;
        s.run(0.6f);
        CHECK(yIn > 420.f && s.p().ducking && std::fabs(s.p().origin[2] - 18.f) < 0.5f,
              "release duck under the roof: stays crouched (no ceiling clip), y=%.1f z=%.2f",
              yIn,
              s.p().origin[2]);
        s.cmd.forwardmove = 1;
        s.run(6.0f);
        CHECK(!s.p().ducking && s.p().origin[1] > 620.f && std::fabs(s.p().origin[2] - 36.f) < 0.5f,
              "crawl out the far side: stands up once clear (y=%.1f ducking=%d z=%.2f)",
              s.p().origin[1],
              s.p().ducking,
              s.p().origin[2]);
    }
    {
        Sim s(-120, 0, 36.1f, 180);
        s.cmd.forwardmove = 1;
        s.run(1.2f);
        CHECK(std::fabs(s.maxz - 84.f) < 1.f,
              "walks up 8-unit stairs: peak z=%.1f (top step 48 -> z=84)",
              s.maxz);
    }
    {
        Sim s(200, 0, 36.1f, 0);
        s.cmd.forwardmove = 1;
        s.run(2.0f);
        CHECK(std::fabs(s.p().origin[0] - 284.f) < 1.f,
              "stopped by wall at x=%.2f (expect ~284)",
              s.p().origin[0]);
    }
    {
        Sim s(60, -270, 36.1f, 0);
        s.cmd.forwardmove = 1;
        s.run(1.0f);
        CHECK(std::fabs(s.maxz - 52.f) < 1.f,
              "steps onto 16-unit ledge: peak z=%.1f (expect 52)",
              s.maxz);
    }
    {
        Sim s(60, 270, 36.1f, 0);
        s.cmd.forwardmove = 1;
        s.run(1.0f);
        float x = s.p().origin[0];
        CHECK(x < 105.f && s.p().origin[2] < 40.f,
              "blocked by 24-unit ledge without jumping: x=%.1f z=%.1f",
              x,
              s.p().origin[2]);
    }
    printf(fails ? "\n%d check(s) FAILED\n" : "\nall checks passed\n", fails);
    return fails ? 1 : 0;
}
