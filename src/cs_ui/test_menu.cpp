// Headless test: main menu buttons open the dialogs. Usage: test_menu <gameRoot>
#include "cs_ui.hpp"
#include <cstdio>
using namespace csui;

struct Null : Renderer {
    int t = 0;

    void FillRect(const Rect &, Color) override {
    }

    void StrokeRect(const Rect &, Color) override {
    }

    void DrawText(const std::string &s, const Rect &, Align, Color, int) override {
        t++;
        (void)s;
    }

    void DrawImage(const std::string &, const Rect &) override {
    }
};

static int fails = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                            \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

static void tapAt(MainMenu &m, float x, float y, const std::function<void(const Action &)> &f) {
    m.Pointer(x, y, true, nullptr);
    m.Pointer(x, y, false, f);
}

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

int main(int argc, char **argv) {
    Context ctx;
    if (!ctx.Init(argv[1])) {
        return 1;
    }
    MainMenu m;
    CHECK(m.Init(ctx));
    m.SetMaps({"de_dust2", "de_nuke"});
    m.Layout(1920, 1080);
    std::vector<Action> got;
    auto f = [&](const Action &a) { got.push_back(a); };
    const Widget *opt = byCmd(m.Main().Root(), "OpenOptionsDialog");
    CHECK(opt);
    tapAt(m, opt->screen.x + 5, opt->screen.y + 5, f);
    CHECK(m.DialogOpen() && got.empty());
    Null n;
    m.Draw(n);
    CHECK(n.t > 10);
    // modal: tapping where a menu button is (outside the dialog) does nothing
    const Widget *q = byCmd(m.Main().Root(), "Quit");
    if (q) {
        tapAt(m, q->screen.x + 5, q->screen.y + 5, f);
        CHECK(m.DialogOpen() && got.empty());
    }
    // Cancel closes the dialog without forwarding anything
    m.CloseDialog();
    const Widget *ng = byCmd(m.Main().Root(), "OpenCreateMultiplayerGameDialog");
    CHECK(ng);
    tapAt(m, ng->screen.x + 5, ng->screen.y + 5, f);
    CHECK(m.DialogOpen());
    printf(fails ? "%d FAILED\n" : "main menu tests passed\n", fails);
    return fails != 0;
}
