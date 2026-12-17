// Headless test for team / class / buy menus. Uses synthetic .res files shaped like the real ones.
// Usage: test_ingame <gameRoot>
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

int main(int, char **argv) {
    Context ctx;
    if (!ctx.Init(argv[1])) {
        return 1;
    }
    InGameMenus m;
    m.Init(ctx);
    m.Layout(1920, 1080);
    std::vector<std::string> cmds;
    auto f = [&](const Action &a) { cmds.push_back(a.cmd); };
    // team menu -> hotkey 2 -> class menu for CT -> hotkey 1 closes
    CHECK(m.ShowTeamMenu());
    m.Key('2', f);
    CHECK(cmds.size() == 1 && cmds[0] == "jointeam 2");
    CHECK(m.IsOpen()); // class menu opened
    m.Key('1', f);
    CHECK(cmds.size() == 2 && cmds[1] == "joinclass 1");
    CHECK(!m.IsOpen());
    // terrorists get the _TER class page
    cmds.clear();
    m.ShowTeamMenu();
    m.Key('1', f);
    CHECK(m.IsOpen());
    m.Key('2', f);
    CHECK(cmds.back() == "joinclass 2" && !m.IsOpen());
    // auto-select closes without a class menu
    cmds.clear();
    m.ShowTeamMenu();
    m.Key('5', f);
    CHECK(cmds.size() == 1 && !m.IsOpen());
    // buy menu: tap Rifles, money greys the M4A1, buying Famas closes the menu
    cmds.clear();
    m.SetTeam(2);
    m.SetMoney(2500);
    CHECK(m.ShowBuyMenu());
    m.Key('4', f);
    CHECK(m.IsOpen() && cmds.empty()); // sub page opened, nothing sent to the engine
    // tap by pointer on the M4A1 (can't afford): nothing happens; Famas works
    Page probe;
    probe.Load(ctx, "Resource/UI/BuyRifles.res", "CT");
    probe.Layout(1920, 1080);
    probe.SetMoney(2500);
    const Widget *m4 = byCmd(probe.Root(), "m4a1");
    const Widget *fam = byCmd(probe.Root(), "famas");
    CHECK(m4 && !m4->enabled && fam && fam->enabled);
    m.Pointer(m4->screen.x + 3, m4->screen.y + 3, true, nullptr);
    m.Pointer(m4->screen.x + 3, m4->screen.y + 3, false, f);
    CHECK(cmds.empty() && m.IsOpen());
    m.Pointer(fam->screen.x + 3, fam->screen.y + 3, true, nullptr);
    m.Pointer(fam->screen.x + 3, fam->screen.y + 3, false, f);
    CHECK(cmds.size() == 1 && cmds[0] == "famas" && !m.IsOpen());
    // ESC: sub page -> main buy -> closed
    m.ShowBuyMenu();
    m.Key('4', f);
    CHECK(m.Back() && m.IsOpen());
    CHECK(m.Back() && !m.IsOpen());
    CHECK(!m.Back());
    printf(fails ? "%d FAILED\n" : "in-game menu tests passed\n", fails);
    return fails != 0;
}
