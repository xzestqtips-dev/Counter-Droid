#pragma once
#include <SDL3/SDL.h>
#include <functional>
#include <string>
#include <utility>
#include <vector>

class Game;

// Real CS 1.6 buy / team / class menus (cs_ui). Every open* returns false when the .res files are
// not installed, so the caller can use the built-in menu instead.
namespace vgui {
struct Result {
    std::string buy; // command for Game::onCommand, "" = none
    int team = 0;    // 1 = T, 2 = CT, 5 = auto
    int model = 0;   // 1..4 = class picked
};

void init(SDL_Renderer* r, const std::string& assets);
void shutdown();
bool openBuy(const Game& g, int w, int h);
bool openTeam(int w, int h);
bool openClass(bool ct, int w, int h); // the "Choose Class" menu for the current team
bool isOpen();
bool isBuyOpen();
void close();
void draw(int w, int h, const Game& g);
Result pointer(float x, float y, bool down);
Result key(SDL_Scancode sc);

// Real GameMenu.res top-level menu (main menu / pause menu) with the Options and Create Server
// dialogs. mainMenuActive() returns false when the .res files are not installed, so the caller keeps
// using the built-in menu.
struct MainAction {
    std::string cmd; // lowercase: "resumegame", "quit", ... or for a dialog button "apply"/"ok"/"start"
    bool submit = false;
    std::vector<std::pair<std::string, std::string>> values; // cvar/value pairs of a submit
};

void setCvarGet(std::function<std::string(const std::string&)> fn);
void setLists(const std::vector<std::string>& maps,
              const std::vector<std::pair<std::string, std::string>>& modes);
bool mainMenuActive(bool inGame, int w, int h);
void drawMainMenu(int w, int h);
MainAction mainMenuPointer(float x, float y, bool down);
bool mainMenuDialogOpen();
bool mainMenuWantsText();
void mainMenuText(const std::string& s);
void mainMenuBackspace();
void mainMenuEnter();
void mainMenuWheel(int n);
void mainMenuCloseDialog();
} // namespace vgui
