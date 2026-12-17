#include "platform/touch.h"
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

static SDL_Event
finger(Uint32 type, SDL_FingerID id, float x, float y, float dx = 0, float dy = 0) {
    SDL_Event e{};
    e.type = type;
    e.tfinger.fingerID = id;
    e.tfinger.x = x;
    e.tfinger.y = y;
    e.tfinger.dx = dx;
    e.tfinger.dy = dy;
    return e;
}

static const TouchControls::Button *find(const TouchControls &t, const char *name) {
    for (auto &b : t.buttons()) {
        if (b.name == name) {
            return &b;
        }
    }
    return nullptr;
}

int main(int argc, char **argv) {
    const char *path = argc > 1 ? argv[1] : "assets/cstrike/touch/touch_presets/my_touch.cfg";
    TouchControls t;
    t.enabled = true;
    CHECK(t.loadLayoutFile(path), "layout loads (%s)", path);
    CHECK(t.buttons().size() == 21, "parsed %zu buttons (expect 21)", t.buttons().size());

    t.setScreen(1920, 1080);
    auto *atk = find(t, "attack");
    CHECK(atk && std::fabs(atk->px.h / atk->px.w - 0.79663f) < 0.01f,
          "attack aspect at 16:9: %.4f (expect 0.7966)",
          atk ? atk->px.h / atk->px.w : 0.f);
    t.setScreen(2400, 1080);
    CHECK(atk && std::fabs(atk->px.h / atk->px.w - 0.79663f) < 0.01f,
          "attack aspect kept at 20:9: %.4f",
          atk ? atk->px.h / atk->px.w : 0.f);
    t.setScreen(1920, 1080);

    auto *joy = find(t, "joystick");
    float cx = (joy->px.x + joy->px.w * 0.5f) / 1920, cy = (joy->px.y + joy->px.h * 0.5f) / 1080;
    SDL_Event e = finger(SDL_EVENT_FINGER_DOWN, 1, cx, cy);
    t.event(e);
    e = finger(SDL_EVENT_FINGER_MOTION, 1, cx, cy - 0.15f, 0, -0.15f);
    t.event(e);
    UserCmd c;
    t.merge(c);
    CHECK(c.forwardmove > 0.9f && std::fabs(c.sidemove) < 0.05f,
          "joystick up -> forward=%.2f side=%.2f",
          c.forwardmove,
          c.sidemove);
    e = finger(SDL_EVENT_FINGER_MOTION, 1, cx + 0.1f, cy, 0.1f, 0);
    t.event(e);
    c = UserCmd{};
    t.merge(c);
    CHECK(c.sidemove > 0.5f, "joystick right -> side=%.2f", c.sidemove);
    e = finger(SDL_EVENT_FINGER_MOTION, 1, cx + 0.03f, cy - 0.03f * 1920 / 1080);
    t.event(e);
    c = UserCmd{};
    t.merge(c);
    CHECK(c.forwardmove == 1.f && c.sidemove == 1.f,
          "dpad diagonal -> forward=%.2f side=%.2f",
          c.forwardmove,
          c.sidemove);
    e = finger(SDL_EVENT_FINGER_UP, 1, cx, cy);
    t.event(e);
    c = UserCmd{};
    t.merge(c);
    CHECK(c.forwardmove == 0 && c.sidemove == 0, "release -> stick centred");

    e = finger(SDL_EVENT_FINGER_DOWN, 2, 0.30f, 0.55f);
    t.event(e);
    e = finger(SDL_EVENT_FINGER_MOTION, 2, 0.30f, 0.65f, 0, 0.1f);
    t.event(e);
    c = UserCmd{};
    t.merge(c);
    CHECK(c.forwardmove == 0 && c.sidemove == 0, "drag outside the d-pad does not move");
    e = finger(SDL_EVENT_FINGER_UP, 2, 0.30f, 0.65f);
    t.event(e);

    e = finger(SDL_EVENT_FINGER_DOWN, 3, 0.9f, 0.6f);
    t.event(e);
    e = finger(SDL_EVENT_FINGER_MOTION, 3, 0.95f, 0.65f, 0.05f, 0.05f);
    t.event(e);
    float dy, dp;
    t.takeLook(dy, dp);
    CHECK(dy < -5.f && dp > 2.f, "look drag: dyaw=%.1f dpitch=%.1f", dy, dp);
    e = finger(SDL_EVENT_FINGER_UP, 3, 0.95f, 0.65f);
    t.event(e);

    auto centre = [&](const char *n, float &x, float &y) {
        auto *b = find(t, n);
        x = (b->px.x + b->px.w * 0.5f) / 1920;
        y = (b->px.y + b->px.h * 0.5f) / 1080;
    };
    float x, y;
    centre("jump", x, y);
    e = finger(SDL_EVENT_FINGER_DOWN, 4, x, y);
    t.event(e);
    e = finger(SDL_EVENT_FINGER_DOWN, 5, cx, cy);
    t.event(e);
    e = finger(SDL_EVENT_FINGER_MOTION, 5, cx, cy - 0.15f, 0, -0.15f);
    t.event(e);
    c = UserCmd{};
    t.merge(c);
    CHECK(
        c.jump && c.forwardmove > 0.9f, "multitouch: jump=%d forward=%.2f", c.jump, c.forwardmove);
    e = finger(SDL_EVENT_FINGER_UP, 4, x, y);
    t.event(e);
    e = finger(SDL_EVENT_FINGER_UP, 5, cx, cy);
    t.event(e);
    c = UserCmd{};
    t.merge(c);
    CHECK(!c.jump, "jump released");

    centre("attack", x, y);
    e = finger(SDL_EVENT_FINGER_DOWN, 6, x, y);
    t.event(e);
    centre("duck", x, y);
    e = finger(SDL_EVENT_FINGER_DOWN, 7, x, y);
    t.event(e);
    centre("reload", x, y);
    e = finger(SDL_EVENT_FINGER_DOWN, 8, x, y);
    t.event(e);
    centre("scope", x, y);
    e = finger(SDL_EVENT_FINGER_DOWN, 9, x, y);
    t.event(e);
    c = UserCmd{};
    t.merge(c);
    CHECK(c.fire && c.duck && c.reload && c.attack2, "fire/duck/reload/attack2 held together");
    for (int id = 6; id <= 9; ++id) {
        e = finger(SDL_EVENT_FINGER_UP, id, 0, 0);
        t.event(e);
    }

    centre("slot_pistol", x, y);
    e = finger(SDL_EVENT_FINGER_DOWN, 10, x, y);
    t.event(e);
    e = finger(SDL_EVENT_FINGER_UP, 10, x, y);
    t.event(e);
    centre("nade_flash", x, y);
    e = finger(SDL_EVENT_FINGER_DOWN, 11, x, y);
    t.event(e);
    e = finger(SDL_EVENT_FINGER_UP, 11, x, y);
    t.event(e);
    auto cmds = t.takeCommands();
    CHECK(cmds.size() == 2 && cmds[0] == "slot2" && cmds[1] == "nade_flash",
          "commands queued: %zu (slot2, nade_flash)",
          cmds.size());

    {
        TouchControls tt;
        tt.enabled = true;
        tt.loadLayoutText(
            "touch_addbutton \"duck\" \"\" \"toggleduck\" 0.7 0.35 0.9 0.5 255 255 255 255 0\n");
        tt.setScreen(1920, 1080);
        auto *d = find(tt, "duck");
        float dx = (d->px.x + d->px.w * 0.5f) / 1920, dy = (d->px.y + d->px.h * 0.5f) / 1080;
        SDL_Event ev = finger(SDL_EVENT_FINGER_DOWN, 20, dx, dy);
        tt.event(ev);
        ev = finger(SDL_EVENT_FINGER_UP, 20, dx, dy);
        tt.event(ev);
        UserCmd cc;
        tt.merge(cc);
        CHECK(cc.duck, "toggleduck: first tap crouches and stays crouched after release");
        ev = finger(SDL_EVENT_FINGER_DOWN, 21, dx, dy);
        tt.event(ev);
        ev = finger(SDL_EVENT_FINGER_UP, 21, dx, dy);
        tt.event(ev);
        cc = UserCmd{};
        tt.merge(cc);
        CHECK(!cc.duck && tt.takeCommands().empty(),
              "toggleduck: second tap stands up, nothing forwarded as a command");
    }

    {
        TouchControls tw;
        tw.enabled = true;
        tw.loadLayoutText(
            "touch_addbutton \"walk\" \"\" \"+speed\" 0.7 0.35 0.9 0.5 255 255 255 255 0\n");
        tw.setScreen(1920, 1080);
        auto *w = find(tw, "walk");
        float wx = (w->px.x + w->px.w * 0.5f) / 1920, wy = (w->px.y + w->px.h * 0.5f) / 1080;
        SDL_Event ev = finger(SDL_EVENT_FINGER_DOWN, 30, wx, wy);
        tw.event(ev);
        UserCmd cc;
        tw.merge(cc);
        CHECK(cc.walk, "+speed button holds walk");
        ev = finger(SDL_EVENT_FINGER_UP, 30, wx, wy);
        tw.event(ev);
        cc = UserCmd{};
        tw.merge(cc);
        CHECK(!cc.walk, "+speed released");
    }

    printf(fails ? "\n%d check(s) FAILED\n" : "\nall checks passed\n", fails);
    return fails ? 1 : 0;
}
