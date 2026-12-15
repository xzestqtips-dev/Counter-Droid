#pragma once
// Old-school (2000s / CS 1.6 VGUI) buy menu + money HUD.
// Look: olive-green translucent window with beveled edges, orange text with drop shadow, numbered list, weapon preview box on the right.
// Uses SDL's built-in 8x8 pixel font at integer scale (no TTF needed); weapon icons are the silhouettes from
// assets/touch/weapon_icons/<weapon>.png tinted orange (a weapon without a file shows its class name).
// Flow: main list (1 Handguns ... 7 Ammo, 0 Exit) -> weapon list (1..n buy, 0 Back). Number keys, Up/Down + Enter, mouse hover/click,
// touch taps (first tap selects, BUY button or a second tap buys; tap outside the window closes it), B / Esc close. Purchases come back as console commands ("buy ak47", "vest", ...)
// for Game::onCommand().
#include <SDL3/SDL.h>
#include <map>
#include <string>
#include <vector>
class Game;

class BuyMenu {
public:
    void init(SDL_Renderer* r, const std::string& assets);     // loads weapon icons (safe to skip: no icons)
    void shutdown();
    bool isOpen() const { return open_; }
    void open() { open_ = true; level_ = 0; sel_ = 0; }
    void close() { open_ = false; }
    void toggle() { if (open_) close(); else open(); }
    void setToast(const std::string& s, bool good) { toast_ = s; toastGood_ = good; toastT_ = 2.5f; }
    std::string onKey(SDL_Scancode sc, const Game& g);                          // returns a command to run, or ""
    void onMove(float px, float py, int w, int h, const Game& g);               // hover (pixel coords, render-output space)
    std::string onTap(float px, float py, int w, int h, const Game& g);
    void draw(SDL_Renderer* r, int w, int h, const Game& g, float dt);          // menu (if open), toast and money HUD

private:
    struct Item {
        std::string name, sub, desc, cmd, icon, cls;
        int price = 0; bool owned = false, afford = true, hasStats = false, quick = false;   // quick: a Quick Buy row (no price)
        float st[5] = {0, 0, 0, 0, 0}; std::string sv[5], line[3];
    };
    struct Icon { SDL_Texture* tex = nullptr; SDL_FRect src{}; };

    bool open_ = false; int level_ = 0;          // 0 = category list, 1 = weapon list of tab_
    int tab_ = 0, sel_ = 0;                      // sel_ == row count means the "0" row (Exit / Back)
    std::string toast_; bool toastGood_ = true; float toastT_ = 0;
    int lastMoney_ = -1, delta_ = 0; float deltaT_ = 0;
    std::map<std::string, Icon> icons_;
    std::vector<SDL_FRect> rows_;                // hit boxes from the last draw (last one = the 0 row)
    SDL_FRect panel_{}, btn_{};                  // window + the BUY button (from the last draw)

    std::vector<Item> items(const Game& g) const;
    int rowCount(const Game& g) const;           // selectable rows excluding the 0 row
    std::string activate(int row, const Game& g);
    void text(SDL_Renderer* r, const std::string& s, float x, float y, int sc, SDL_Color c, int align = 0, bool shadow = true);
};
