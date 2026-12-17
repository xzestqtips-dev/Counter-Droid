// Dumps draw calls as JSON lines for a quick visual check (preview.py renders them). Not needed in
// the game.
#include "cs_ui.hpp"
#include <cstdio>
#include <cstdlib>
using namespace csui;

static void esc(const std::string &s) {
    for (char c : s) {
        if (c == '"' || c == '\\') {
            putchar('\\');
        }
        if (c == '\n') {
            fputs("\\n", stdout);
            continue;
        }
        putchar(c);
    }
}

struct J : Renderer {
    void FillRect(const Rect &r, Color c) override {
        printf("{\"t\":\"f\",\"r\":[%g,%g,%g,%g],\"c\":[%d,%d,%d,%d]}\n",
               r.x,
               r.y,
               r.w,
               r.h,
               c.r,
               c.g,
               c.b,
               c.a);
    }

    void StrokeRect(const Rect &r, Color c) override {
        printf("{\"t\":\"s\",\"r\":[%g,%g,%g,%g],\"c\":[%d,%d,%d,%d]}\n",
               r.x,
               r.y,
               r.w,
               r.h,
               c.r,
               c.g,
               c.b,
               c.a);
    }

    void DrawText(const std::string &t, const Rect &r, Align a, Color c, int px) override {
        printf("{\"t\":\"x\",\"s\":\"");
        esc(t);
        printf("\",\"r\":[%g,%g,%g,%g],\"a\":%d,\"c\":[%d,%d,%d,%d],\"px\":%d}\n",
               r.x,
               r.y,
               r.w,
               r.h,
               (int)a,
               c.r,
               c.g,
               c.b,
               c.a,
               px);
    }

    void DrawImage(const std::string &p, const Rect &r) override {
        printf("{\"t\":\"i\",\"p\":\"%s\",\"r\":[%g,%g,%g,%g]}\n", p.c_str(), r.x, r.y, r.w, r.h);
    }
};

int main(
    int argc,
    char **argv) { // preview <root> <menu|buy|equip|team|options|creategame> <w> <h> [tab] [open]
    Context ctx;
    ctx.Init(argv[1]);
    std::string m = argv[2];
    int W = atoi(argv[3]), H = atoi(argv[4]);
    Page p;
    J j;
    if (m == "options" ||
        m == "creategame") { // dialogs: optional tab index, "open" = open the first dropdown
        if (m == "options") {
            p.LoadOptions(ctx);
        } else {
            p.LoadCreateGame(ctx,
                             {"de_dust2",
                              "de_inferno",
                              "de_nuke",
                              "cs_office",
                              "as_oilrig",
                              "cs_italy",
                              "de_aztec",
                              "de_train",
                              "de_cbble"},
                             {{"Classic", "classic"}, {"Deathmatch", "dm"}});
        }
        p.Layout(W, H);
        if (argc > 5) {
            p.SetTab(atoi(argv[5]));
        }
        if (argc > 6) {
            for (auto &k : p.Root().kids) {
                if (k.type == "ComboBox" && k.visible) {
                    p.Pointer(k.screen.x + 5, k.screen.y + 5, true, nullptr);
                    p.Pointer(k.screen.x + 5, k.screen.y + 5, false, nullptr);
                    p.Pointer(k.screen.x + 8, k.screen.y + k.screen.h * 2.5f, false, nullptr);
                    break;
                } // hover the 2nd row
            }
        }
    } else if (m == "menu") {
        p.LoadGameMenu(ctx, false);
        p.Layout(W, H);
        p.Pointer(W * 0.4f, H * 0.69f, false, nullptr);
    } else {
        p.Load(ctx,
               m == "buy"     ? "Resource/UI/BuyRifles.res"
               : m == "equip" ? "Resource/UI/BuyEquipment.res"
                              : "Resource/UI/Teammenu.res",
               "CT");
        p.Layout(W, H);
        p.SetMoney(5000);
        const Widget *t = nullptr;
        for (auto &k : p.Root().kids) {
            if (k.hasCost) {
                t = &k;
                if (m == "buy" && k.name == "m4a1") {
                    break;
                }
                if (m == "equip" && k.name == "flash") {
                    break;
                }
            }
        }
        if (t) {
            p.Pointer(t->screen.x + 5, t->screen.y + 5, false, nullptr);
        }
    }
    p.Draw(j);
}
