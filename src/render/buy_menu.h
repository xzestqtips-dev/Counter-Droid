#pragma once

#include <SDL3/SDL.h>
#include <map>
#include <string>
#include <vector>
class Game;

class BuyMenu {
public:
    void init(SDL_Renderer *r, const std::string &assets);
    void shutdown();

    bool isOpen() const {
        return open_;
    }

    void open() {
        open_ = true;
        level_ = 0;
        sel_ = 0;
    }

    void close() {
        open_ = false;
    }

    void toggle() {
        if (open_) {
            close();
        } else {
            open();
        }
    }

    void setToast(const std::string &s, bool good) {
        toast_ = s;
        toastGood_ = good;
        toastT_ = 2.5f;
    }

    std::string onKey(SDL_Scancode sc, const Game &g);
    void onMove(float px, float py, int w, int h, const Game &g);
    std::string onTap(float px, float py, int w, int h, const Game &g);
    void draw(SDL_Renderer *r, int w, int h, const Game &g, float dt);

private:
    struct Item {
        std::string name, sub, desc, cmd, icon, cls;
        int price = 0;
        bool owned = false, afford = true, hasStats = false, quick = false;
        float st[5] = {0, 0, 0, 0, 0};
        std::string sv[5], line[3];
    };

    struct Icon {
        SDL_Texture *tex = nullptr;
        SDL_FRect src{};
    };

    bool open_ = false;
    int level_ = 0;
    int tab_ = 0, sel_ = 0;
    std::string toast_;
    bool toastGood_ = true;
    float toastT_ = 0;
    int lastMoney_ = -1, delta_ = 0;
    float deltaT_ = 0;
    std::map<std::string, Icon> icons_;
    std::vector<SDL_FRect> rows_;
    SDL_FRect panel_{}, btn_{};

    std::vector<Item> items(const Game &g) const;
    int rowCount(const Game &g) const;
    std::string activate(int row, const Game &g);
    void text(SDL_Renderer *r,
              const std::string &s,
              float x,
              float y,
              int sc,
              SDL_Color c,
              int align = 0,
              bool shadow = true);
};
