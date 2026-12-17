// Headless test for the in-game ESC menu (MainMenu with inGame = true) and the Options >
// Multiplayer tab. Uses a synthetic GameMenu.res. Usage: test_esc <gameRoot>
#include "cs_ui.hpp"
#include <cstdio>
using namespace csui;
static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                            \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

struct Rec : Renderer {
    int fills = 0, images = 0, texts = 0;
    Rect firstFill{};
    bool gotFirst = false;
    Color firstColor{};

    void FillRect(const Rect &r, Color c) override {
        if (!gotFirst) {
            firstFill = r;
            firstColor = c;
            gotFirst = true;
        }
        fills++;
    }

    void StrokeRect(const Rect &, Color) override {
    }

    void DrawText(const std::string &, const Rect &, Align, Color, int) override {
        texts++;
    }

    void DrawImage(const std::string &p, const Rect &) override {
        if (p.find("bg_new") != std::string::npos) {
            images += 1000;
        } else {
            images++;
        }
    }
};

static const Widget *byCmd(const Widget &w, const std::string &c) {
    for (auto &k : w.kids) {
        if (k.command == c) {
            return &k;
        }
        if (auto *f = byCmd(k, c)) {
            return f;
        }
    }
    return nullptr;
}

static const Widget *byCvar(const Widget &w, const std::string &c) {
    for (auto &k : w.kids) {
        if (k.cvar == c) {
            return &k;
        }
        if (auto *f = byCvar(k, c)) {
            return f;
        }
    }
    return nullptr;
}

static void tapAt(MainMenu &m, const Widget *w, const std::function<void(const Action &)> &f) {
    float x = w->screen.x + 5, y = w->screen.y + w->screen.h * 0.5f;
    m.Pointer(x, y, true, nullptr);
    m.Pointer(x, y, false, f);
}

int main(int, char **argv) {
    Context ctx;
    if (!ctx.Init(argv[1])) {
        return 1;
    }
    std::vector<Action> got;
    auto f = [&](const Action &a) { got.push_back(a); };

    // ---- ESC menu ----
    MainMenu esc;
    CHECK(esc.Init(ctx, true));
    esc.SetMaps({"de_dust2"});
    esc.Layout(1920, 1080);
    CHECK(esc.InGame());
    const Widget *res = byCmd(esc.Main().Root(), "ResumeGame");
    const Widget *dis = byCmd(esc.Main().Root(), "Disconnect");
    CHECK(res && dis && byCmd(esc.Main().Root(), "OpenPlayerListDialog"));
    Rec r;
    esc.Draw(r);
    CHECK(r.gotFirst && r.firstColor.a > 0 && r.firstColor.a < 255 &&
          r.firstFill.w == 1920); // translucent dim over the game
    CHECK(r.images < 1000);       // no main-menu background tiles
    CHECK(r.texts >= 6);

    tapAt(esc, res, f); // RESUME GAME -> host gets Close and hides the menu
    CHECK(got.size() == 1 && got[0].kind == Action::Close && got[0].cmd == "ResumeGame");
    got.clear();
    tapAt(esc, dis, f); // DISCONNECT -> plain engine command
    CHECK(got.size() == 1 && got[0].kind == Action::Engine && got[0].cmd == "Disconnect");
    got.clear();
    tapAt(esc, byCmd(esc.Main().Root(), "Quit"), f);
    CHECK(got.size() == 1 && got[0].cmd == "Quit");

    // OPTIONS opens the dialog from the ESC menu; ESC closes the dialog first, then reports
    // "nothing to close"
    got.clear();
    tapAt(esc, byCmd(esc.Main().Root(), "OpenOptionsDialog"), f);
    CHECK(esc.DialogOpen() && got.empty());
    CHECK(esc.Back() && !esc.DialogOpen());
    CHECK(!esc.Back()); // host should now resume (hide the menu)

    // ---- main menu is unchanged: no in-game items, Back() does nothing ----
    MainMenu mm;
    CHECK(mm.Init(ctx, false));
    mm.Layout(1920, 1080);
    CHECK(!mm.InGame() && !byCmd(mm.Main().Root(), "ResumeGame") &&
          !byCmd(mm.Main().Root(), "Disconnect"));
    CHECK(!mm.Back());

    // ---- Options > Multiplayer tab ----
    std::string nm = "Sniper";
    ctx.cvarGet = [&](const std::string &n) { return n == "name" ? nm : std::string(); };
    Page o;
    CHECK(o.LoadOptions(ctx));
    o.Layout(1920, 1080);
    int mpTab = -1, tabs = 0;
    for (auto &k : o.Root().kids) {
        if (k.type == "TabButton") {
            tabs++;
            if (k.text == "Multiplayer") {
                mpTab = k.sel;
            }
        }
    }
    CHECK(tabs == 5 && mpTab == 4);
    const Widget *name = byCvar(o.Root(), "name");
    const Widget *pw = byCvar(o.Root(), "_pw");
    CHECK(name && name->entry == "Sniper" && name->maxLen == 31 &&
          !name->visible); // hidden until its tab is active
    CHECK(pw && pw->mask);
    for (const char *cv : {"cl_crosshair_color",
                           "cl_crosshair_size",
                           "cl_crosshair_translucent",
                           "cl_dynamiccrosshair"}) {
        CHECK(byCvar(o.Root(), cv));
    }
    o.SetTab(4);
    CHECK(name->visible && pw->visible && byCvar(o.Root(), "cl_dynamiccrosshair")->visible &&
          !byCvar(o.Root(), "sensitivity")->visible);
    // every control on the tab fits inside the content box
    const Widget *box = nullptr;
    for (auto &k : o.Root().kids) {
        if (k.name == "Content") {
            box = &k;
        }
    }
    for (const char *cv : {"name",
                           "cl_crosshair_color",
                           "cl_crosshair_size",
                           "cl_crosshair_translucent",
                           "cl_dynamiccrosshair",
                           "_pw"}) {
        const Widget *w = byCvar(o.Root(), cv);
        CHECK(w->screen.y + w->screen.h <= box->screen.y + box->screen.h);
    }
    // rename: tap, clear, type -> only "name" is reported as changed
    float x = name->screen.x + name->screen.w * 0.5f, y = name->screen.y + name->screen.h * 0.5f;
    o.Pointer(x, y, true, nullptr);
    o.Pointer(x, y, false, nullptr);
    CHECK(o.WantsText());
    for (int i = 0; i < 40; i++) {
        o.Backspace();
    }
    o.Text("Camper");
    o.Enter();
    auto ch = o.Values(true);
    CHECK(ch.size() == 1 && ch[0].first == "name" && ch[0].second == "Camper");
    // the name limit holds
    o.Pointer(x, y, true, nullptr);
    o.Pointer(x, y, false, nullptr);
    o.Text(std::string(80, 'x'));
    CHECK((int)byCvar(o.Root(), "name")->entry.size() <= 31);

    printf(fails ? "%d FAILED\n" : "esc menu + multiplayer tab tests passed\n", fails);
    return fails != 0;
}
