#include "render/anim_fsm.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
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

using namespace mdl;

static std::string parseErr(const Model &m, const char *text) {
    AnimGraph g;
    std::string e;
    return g.parse(text, m, &e) ? std::string("OK") : e;
}

static void run(AnimController &c, float secs, float dt = 0.01f) {
    for (float t = 0; t < secs - 1e-6f; t += dt) {
        c.update(dt);
    }
}

int main(int argc, char **argv) {
    if (argc < 3) {
        printf("usage: anim_test test.mdl graph.anim\n");
        return 2;
    }
    Model m;
    std::string err;
    if (!m.load(argv[1], &err)) {
        printf("FAIL load model: %s\n", err.c_str());
        return 1;
    }
    AnimGraph g;
    if (!g.load(argv[2], m, &err)) {
        printf("FAIL load graph: %s\n", err.c_str());
        return 1;
    }
    CHECK(g.states.size() == 3 && g.params.size() == 3 && g.transitions.size() == 5,
          "graph parsed: %zu states, %zu params, %zu transitions",
          g.states.size(),
          g.params.size(),
          g.transitions.size());

    AnimController c;
    c.init(&m, &g);
    std::vector<std::string> events;
    c.setEventCallback([&](const AnimEvent &e) {
        events.push_back(e.name == "mdl" ? "mdl:" + std::to_string(e.mdlEvent) + ":" + e.options
                                         : e.name);
    });
    CHECK(c.stateName() == "idle", "starts in default state '%s'", c.stateName().c_str());

    CHECK(c.setFloat("speed", 150.f) && !c.setFloat("nope", 1.f),
          "setFloat ok for known param, false for unknown");
    c.update(0.01f);
    CHECK(c.stateName() == "fast", "speed 150 -> fast (got %s)", c.stateName().c_str());
    CHECK(c.inTransition(), "crossfading while switching");
    run(c, 0.3f);
    CHECK(!c.inTransition(), "fade finished");
    c.setBool("busy", true);
    c.setFloat("speed", 0.f);
    c.update(0.01f);
    CHECK(c.stateName() == "idle", "speed 0 -> idle");
    c.setFloat("speed", 150.f);
    c.update(0.01f);
    CHECK(c.stateName() == "idle", "!busy condition blocks idle->fast while busy=true");
    c.setBool("busy", false);

    events.clear();
    c.trigger("fire");
    c.update(0.01f);
    CHECK(c.stateName() == "flash", "trigger fire -> flash");
    CHECK(c.get("fire") == 0.f, "trigger consumed after one update");
    CHECK(!events.empty() && events[0] == "flash_start",
          "on_enter event emitted first (got %s)",
          events.empty() ? "none" : events[0].c_str());
    run(c, 0.7f);
    int mdlEvents = 0;
    for (auto &e : events) {
        if (e == "mdl:5001:muzzle") {
            ++mdlEvents;
        }
    }
    CHECK(mdlEvents == 1, "MDL sequence event forwarded exactly once (%d)", mdlEvents);
    CHECK(c.stateName() == "flash", "still playing one-shot (norm=%.2f)", c.normalizedTime());
    run(c, 0.6f);
    CHECK(c.stateName() == "idle" || c.stateName() == "fast",
          "exit transition returned to idle/fast after finishing (got %s)",
          c.stateName().c_str());
    bool gotEnd = false;
    for (auto &e : events) {
        gotEnd |= (e == "flash_end");
    }
    CHECK(gotEnd, "on_exit event emitted");

    std::vector<Mat34> a, b, mid;
    m.pose(0, 9.f, a);
    m.pose(0, 0.f, b);
    m.poseMix(0, 9.f, 0, 0, 0.f, 0, 0.5f, mid);
    CHECK(near(mid[1].m[0][3], (a[1].m[0][3] + b[1].m[0][3]) * 0.5f),
          "poseMix t=0.5 is halfway (x=%.2f)",
          mid[1].m[0][3]);
    m.poseMix(0, 9.f, 0, 0, 0.f, 0, 0.f, mid);
    CHECK(near(mid[1].m[0][3], 18.f), "poseMix t=0 == A");
    m.poseMix(0, 9.f, 0, 0, 0.f, 0, 1.f, mid);
    CHECK(near(mid[1].m[0][3], 0.f), "poseMix t=1 == B");

    c.reset();
    CHECK(c.forceState("flash", 0.5f) && c.stateName() == "flash", "forceState");
    run(c, 0.1f);
    c.evaluate(mid);
    CHECK(mid.size() == 2 && std::isfinite(mid[1].m[0][3]), "evaluate while fading");
    CHECK(!c.forceState("missing"), "forceState unknown -> false");

    CHECK(parseErr(m, "state a seq=nope\n").find("line 1") == 0 &&
              parseErr(m, "state a seq=nope\n").find("no sequence") != std::string::npos,
          "unknown sequence reported with line number");
    CHECK(parseErr(m, "state a seq=spin\nstate b seq=once\ntransition a b\n").find("line 3") == 0,
          "transition without condition rejected: %s",
          parseErr(m, "state a seq=spin\nstate b seq=once\ntransition a b\n").c_str());
    CHECK(parseErr(m, "state a seq=spin\ntransition a a if zzz\n").find("unknown parameter") !=
              std::string::npos,
          "unknown parameter in condition");
    CHECK(parseErr(m, "state a seq=spin\ntransition a q exit\n").find("unknown state") !=
              std::string::npos,
          "unknown target state");
    CHECK(parseErr(m, "param p float\nparam p bool\n").find("duplicate") != std::string::npos,
          "duplicate param");
    CHECK(parseErr(m, "").find("no states") != std::string::npos, "empty graph rejected");
    CHECK(parseErr(m, "state a seq=spin\ndefault b\n").find("does not exist") != std::string::npos,
          "bad default state");
    CHECK(parseErr(m,
                   "param s float\nstate a seq=spin\nstate b seq=once\ntransition a b if s>=1.5 && "
                   "s != 3\n") == "OK",
          "compact operators parse (s>=1.5)");

    srand(3);
    int ok = 0;
    const char *frag[] = {"param", "state",    "transition", "default", "any",     "if",  "&&",
                          "!",     "seq=spin", "once",       "fade=",   "x",       "1.5", ">=",
                          "exit",  "\n",       "=",          "restart", "blend=s", "#c"};
    for (int i = 0; i < 3000; ++i) {
        std::string t;
        int n = rand() % 30;
        for (int k = 0; k < n; ++k) {
            t += frag[rand() % 20];
            t += (rand() % 4) ? " " : "";
        }
        AnimGraph gg;
        std::string e;
        if (gg.parse(t, m, &e)) {
            AnimController cc;
            cc.init(&m, &gg);
            for (int s = 0; s < 20; ++s) {
                cc.update(0.05f);
            }
            std::vector<Mat34> bb;
            cc.evaluate(bb);
            ++ok;
        }
    }
    {
        std::vector<uint8_t> raw;
        defaultFileReader()(argv[2], raw);
        std::string base(raw.begin(), raw.end());
        for (int i = 0; i < 3000; ++i) {
            std::string t = base;
            for (int k = 0, n = 1 + rand() % 4; k < n; ++k) {
                size_t at = rand() % t.size();
                switch (rand() % 3) {
                case 0:
                    t.erase(at, 1 + rand() % 6);
                    break;
                case 1:
                    t[at] = "xyz=>&!#\n 0.9"[rand() % 13];
                    break;
                default:
                    t.insert(at, frag[rand() % 20]);
                }
                if (t.empty()) {
                    t = "x";
                }
            }
            AnimGraph gg;
            std::string e;
            if (gg.parse(t, m, &e)) {
                AnimController cc;
                cc.init(&m, &gg);
                for (size_t p = 0; p < gg.params.size(); ++p) {
                    cc.set((int)p, (float)(rand() % 300));
                }
                for (int s = 0; s < 60; ++s) {
                    cc.update(0.03f);
                    if (s % 7 == 0) {
                        for (size_t p = 0; p < gg.params.size(); ++p) {
                            cc.set((int)p, (float)(rand() % 300));
                        }
                    }
                }
                std::vector<Mat34> bb;
                cc.evaluate(bb);
                ++ok;
            }
        }
    }
    printf("INFO fuzzed 6000 graphs (%d valid ones simulated), no crash\n", ok);
    printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
