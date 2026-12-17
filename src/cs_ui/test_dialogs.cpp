// Headless test for the Options / Create Game dialogs. Needs only resource/ClientScheme.res +
// cstrike_english.txt
// (+ optional gameui_english.txt). Usage: test_dialogs <gameRoot>
#include "cs_ui.hpp"
#include <cstdio>
#include <map>
#include <cmath>
using namespace csui;
static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                            \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

struct Null : Renderer {
    int texts = 0;

    void FillRect(const Rect &, Color) override {
    }

    void StrokeRect(const Rect &, Color) override {
    }

    void DrawText(const std::string &, const Rect &, Align, Color, int) override {
        texts++;
    }

    void DrawImage(const std::string &, const Rect &) override {
    }
};

static const Widget *find(const Widget &w, const std::string &cvar) {
    for (auto &k : w.kids) {
        if (k.cvar == cvar) {
            return &k;
        }
        if (auto *f = find(k, cvar)) {
            return f;
        }
    }
    return nullptr;
}

static std::string val(const Page &p, const std::string &cv) {
    for (auto &v : p.Values()) {
        if (v.first == cv) {
            return v.second;
        }
    }
    return "<none>";
}

static void tap(Page &p, const Widget *w, const std::function<void(const Action &)> &f = nullptr) {
    float x = w->screen.x + w->screen.w * 0.5f, y = w->screen.y + w->screen.h * 0.5f;
    p.Pointer(x, y, true, nullptr);
    p.Pointer(x, y, false, f);
}

int main(int argc, char **argv) {
    Context ctx;
    if (!ctx.Init(argc > 1 ? argv[1] : ".")) {
        puts("FAIL: scheme/strings");
        return 1;
    }
    std::map<std::string, std::string> cv{{"sensitivity", "7.25"},
                                          {"m_pitch", "-0.022"},
                                          {"volume", "0.35"},
                                          {"gl_vsync", "0"},
                                          {"cl_crosshair_color", "250 50 50"},
                                          {"hisound", "0"}};
    ctx.cvarGet = [&](const std::string &n) {
        auto it = cv.find(n);
        return it == cv.end() ? std::string() : it->second;
    };

    // ---------- Options ----------
    Page o;
    CHECK(o.LoadOptions(ctx));
    o.Layout(2400, 1080);
    CHECK(val(o, "sensitivity") == "7.5"); // 7.25 snaps to the 0.5 step
    CHECK(val(o, "m_pitch") == "-0.022");  // reverse mouse is checked
    CHECK(val(o, "volume") == "0.35");
    CHECK(val(o, "gl_vsync") == "0");
    CHECK(val(o, "cl_crosshair_color") == "250 50 50");
    CHECK(val(o, "hisound") == "0");
    CHECK(o.Values(true).empty()); // nothing changed yet
    Null nr;
    o.Draw(nr);
    CHECK(nr.texts > 10);

    // tabs: only the active tab's controls are visible / clickable
    const Widget *sens = find(o.Root(), "sensitivity");
    const Widget *vol = find(o.Root(), "volume");
    CHECK(sens->visible && !vol->visible);
    // tap on the Video tab (3rd) -> gl_vsync becomes visible
    const Widget *tab2 = nullptr;
    for (auto &k : o.Root().kids) {
        if (k.type == "TabButton" && k.sel == 2) {
            tab2 = &k;
        }
    }
    tap(o, tab2);
    CHECK(o.ActiveTab() == 2);
    const Widget *vs = find(o.Root(), "gl_vsync");
    CHECK(vs->visible && !find(o.Root(), "sensitivity")->visible);
    tap(o, vs);
    CHECK(val(o, "gl_vsync") == "1"); // checkbox toggled

    // slider: drag from 0% to 100% of the track, then to the middle
    o.SetTab(0);
    sens = find(o.Root(), "sensitivity");
    float y = sens->screen.y + sens->screen.h / 2, sc = sens->screen.w / sens->abs.w,
          tw = sens->screen.w - 38 * sc;
    o.Pointer(sens->screen.x + 1, y, true, nullptr);
    CHECK(val(o, "sensitivity") == "1");
    o.Pointer(sens->screen.x + tw * 0.5f, y, true, nullptr); // finger moves while down
    CHECK(val(o, "sensitivity") == "10.5");
    o.Pointer(sens->screen.x + tw + 200, y, true, nullptr); // past the end clamps
    CHECK(val(o, "sensitivity") == "20");
    o.Pointer(sens->screen.x + tw * 0.5f, y, false, nullptr);

    // combo: open, pick the 3rd entry
    o.SetTab(4);
    const Widget *col = find(o.Root(), "cl_crosshair_color");
    tap(o, col);
    CHECK(col->open);
    nr.texts = 0;
    o.Draw(nr);
    CHECK(nr.texts > 5);
    float rowH = col->screen.h;
    float lx = col->screen.x + 10, ly = col->screen.y + rowH * 3.5f; // row index 2 ("Blue")
    o.Pointer(lx, ly, true, nullptr);
    o.Pointer(lx, ly, false, nullptr);
    CHECK(!col->open);
    CHECK(val(o, "cl_crosshair_color") == "50 50 250");

    // OK sends only the changed cvars, then Close
    std::vector<Action> got;
    const Widget *okb = nullptr;
    for (auto &k : o.Root().kids) {
        if (k.command == "dlg_ok") {
            okb = &k;
        }
    }
    tap(o, okb, [&](const Action &a) { got.push_back(a); });
    CHECK(got.size() == 2 && got[0].kind == Action::Submit && got[0].cmd == "ok" &&
          got[1].kind == Action::Close);
    bool sawSens = false, sawColor = false, sawOther = false;
    for (auto &v : got[0].values) {
        if (v.first == "sensitivity") {
            sawSens = v.second == "10.5";
        } else if (v.first == "cl_crosshair_color") {
            sawColor = v.second == "50 50 250";
        } else {
            sawOther = true;
        }
    }
    printf("OK values:");
    for (auto &v : got[0].values) {
        printf(" %s=%s", v.first.c_str(), v.second.c_str());
    }
    puts("");
    CHECK(sawSens && sawColor && sawOther); // gl_vsync changed too (counted as "other")
    CHECK(o.Values(true).empty());          // cleaned after submit

    // drag the window by its title bar
    {
        float s = 1080 / 480.f;
        float x0 = o.Root().screen.x, y0 = o.Root().screen.y;
        float gx = o.Root().screen.x + 100 * s, gy = o.Root().screen.y + 12 * s;
        o.Pointer(gx, gy, true, nullptr);
        o.Pointer(gx + 50, gy + 30, true, nullptr);
        o.Pointer(gx + 50, gy + 30, false, nullptr);
        CHECK(std::fabs(o.Root().screen.x - (x0 + 50)) < 1 &&
              std::fabs(o.Root().screen.y - (y0 + 30)) < 1);
    }
    // ---------- Create Game ----------
    Page g;
    CHECK(g.LoadCreateGame(ctx,
                           {"de_dust2", "de_inferno", "cs_office"},
                           {{"Classic", "classic"}, {"Deathmatch", "dm"}}));
    g.Layout(2400, 1080);
    CHECK(val(g, "map") == "de_dust2");
    CHECK(val(g, "gamemode") == "classic");
    CHECK(val(g, "bot_difficulty") == "1");
    CHECK(val(g, "bot_quota") == "10");
    CHECK(val(g, "maxplayers") == "16");
    // text entry: focus, type, backspace, numeric filter
    const Widget *host = find(g.Root(), "hostname");
    tap(g, host);
    CHECK(g.WantsText());
    for (int i = 0; i < 30; i++) {
        g.Backspace();
    }
    g.Text("My Server");
    g.Backspace();
    g.Text("r");
    CHECK(val(g, "hostname") == "My Server");
    const Widget *pw = find(g.Root(), "sv_password");
    tap(g, pw);
    g.Text("abc");
    CHECK(val(g, "sv_password") == "abc");
    g.Enter();
    CHECK(!g.WantsText());
    // map combo: 4 items (random + 3) -> pick de_inferno
    const Widget *mp = find(g.Root(), "map");
    tap(g, mp);
    float mx = mp->screen.x + 10,
          my = mp->screen.y +
               mp->screen.h * 3.5f; // list starts one row below the box; row 2 = de_inferno
    g.Pointer(mx, my, true, nullptr);
    g.Pointer(mx, my, false, nullptr);
    CHECK(val(g, "map") == "de_inferno");
    // bots tab
    g.SetTab(1);
    tap(g, find(g.Root(), "bot_quota_mode"));
    tap(g, find(g.Root(), "bot_knives_only"));
    CHECK(val(g, "bot_quota_mode") == "fill");
    CHECK(val(g, "bot_knives_only") == "1");
    got.clear();
    const Widget *st = nullptr;
    for (auto &k : g.Root().kids) {
        if (k.command == "dlg_start") {
            st = &k;
        }
    }
    tap(g, st, [&](const Action &a) { got.push_back(a); });
    CHECK(got.size() == 1 && got[0].cmd == "start" && got[0].values.size() >= 9);
    printf("START values:");
    for (auto &v : got[0].values) {
        printf(" %s=%s", v.first.c_str(), v.second.c_str());
    }
    puts("");

    // long map list scrolls
    std::vector<std::string> many;
    for (int i = 0; i < 20; i++) {
        many.push_back("map" + std::to_string(i));
    }
    Page g2;
    g2.LoadCreateGame(ctx, many);
    g2.Layout(1280, 720);
    const Widget *m2 = find(g2.Root(), "map");
    tap(g2, m2);
    float x2 = m2->screen.x + 10, y2 = m2->screen.y + m2->screen.h * 3.5f;
    g2.Pointer(x2, y2, true, nullptr);
    for (int i = 1; i <= 6; i++) {
        g2.Pointer(x2, y2 - i * m2->screen.h * 0.5f, true, nullptr); // drag up 3 rows
    }
    g2.Pointer(x2, y2 - 3 * m2->screen.h, false, nullptr);
    CHECK(m2->open); // a drag must not select / close
    g2.Wheel(-2);
    g2.Pointer(x2, y2, true, nullptr);
    g2.Pointer(x2, y2, false, nullptr);
    printf("scrolled pick: %s\n", val(g2, "map").c_str());
    CHECK(!m2->open && val(g2, "map") != "map0");
    printf(fails ? "%d FAILED\n" : "all dialog tests passed\n", fails);
    return fails != 0;
}
