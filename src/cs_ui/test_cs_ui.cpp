// Headless test against the real cstrike/resource files. Usage: test_cs_ui <gameRoot>   (folder
// containing resource/)
#include "cs_ui.hpp"
#include <cstdio>
using namespace csui;

struct Dump : Renderer {
    int fills = 0, texts = 0, imgs = 0;

    void FillRect(const Rect &, Color) override {
        fills++;
    }

    void StrokeRect(const Rect &, Color) override {
    }

    void DrawText(const std::string &t, const Rect &r, Align, Color, int px) override {
        texts++;
        if (texts <= 40) {
            printf("  text '%s' @%.0f,%.0f %.0fx%.0f px%d\n", t.c_str(), r.x, r.y, r.w, r.h, px);
        }
    }

    void DrawImage(const std::string &p, const Rect &) override {
        imgs++;
        printf("  image %s\n", p.c_str());
    }
};

int main(int argc, char **argv) {
    Context ctx;
    if (!ctx.Init(argc > 1 ? argv[1] : ".")) {
        puts("FAIL: scheme/strings");
        return 1;
    }
    printf("loc test: #Cstrike_Famas -> '%s', #GameUI_GameMenu_NewGame -> '%s'\n",
           ctx.loc.Get("#Cstrike_Famas").c_str(),
           ctx.loc.Get("#GameUI_GameMenu_NewGame").c_str());
    int bad = 0;
    for (const char *f : {"Resource/UI/Teammenu.res",
                          "Resource/UI/Classmenu_CT.res",
                          "Resource/UI/MainBuyMenu.res",
                          "Resource/UI/BuyRifles.res",
                          "Resource/UI/BuyEquipment.res",
                          "Resource/UI/MOTD.res",
                          "Resource/UI/ScoreBoard.res"}) {
        Page p;
        bool ok = p.Load(ctx, f, "CT");
        if (ok) {
            p.Layout(2400, 1080);
        }
        printf("%-32s %s (%zu widgets)\n", f, ok ? "ok" : "FAIL", p.Root().kids.size());
        bad += !ok;
    }
    Page gm;
    gm.LoadGameMenu(ctx, false);
    gm.Layout(2400, 1080);
    printf("GameMenu (main menu):\n");
    Dump d;
    gm.Draw(d);
    Page buy;
    buy.Load(ctx, "Resource/UI/BuyRifles.res", "CT");
    buy.Layout(2400, 1080);
    buy.SetMoney(2500);
    printf("BuyRifles_CT with $2500:\n");
    for (auto &k : buy.Root().kids) {
        if (k.hasCost) {
            printf("  %-8s '%s' $%d %s at %.0f,%.0f\n",
                   k.name.c_str(),
                   k.text.c_str(),
                   k.cost,
                   k.enabled ? "buyable" : "greyed",
                   k.screen.x,
                   k.screen.y);
        }
    }
    // click the first buyable item
    const Widget *fam = nullptr;
    for (auto &k : buy.Root().kids) {
        if (k.name == "famas") {
            fam = &k;
        }
    }
    float cx = fam->screen.x + 5, cy = fam->screen.y + 5;
    buy.Pointer(cx, cy, true, nullptr);
    buy.Pointer(cx, cy, false, [](const Action &a) {
        printf("CLICK -> cmd='%s' cost=%d buyItem=%d\n", a.cmd.c_str(), a.cost, a.isBuyItem);
    });
    return bad;
}
