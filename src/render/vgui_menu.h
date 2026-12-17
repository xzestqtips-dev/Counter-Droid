#pragma once
#include <SDL3/SDL.h>
#include <string>

class Game;

// Real CS 1.6 buy / team / class menus (cs_ui). Every open* returns false when the .res files are
// not installed, so the caller can use the built-in menu instead.
namespace vgui {
struct Result {
    std::string buy;          // command for Game::onCommand, "" = none
    int team = 0;             // 1 = T, 2 = CT, 5 = auto
    int model = 0;            // 1..4 = class picked
};
void init(SDL_Renderer* r, const std::string& assets);
void shutdown();
bool openBuy(const Game& g, int w, int h);
bool openTeam(int w, int h);
bool isOpen();
bool isBuyOpen();
void close();
void draw(int w, int h, const Game& g);
Result pointer(float x, float y, bool down);
Result key(SDL_Scancode sc);
}
