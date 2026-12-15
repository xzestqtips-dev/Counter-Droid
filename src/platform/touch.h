#pragma once
#include <SDL3/SDL.h>
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include "platform/input.h"

// Touch controls driven by a Xash3D touch layout (touch_addbutton lines), so the
// layout made in Xash's touch editor loads unchanged.
class TouchControls {
public:
    enum class Kind { Button, Look, Move, Joy };
    struct Button {
        std::string name, tex, cmd;
        float x1, y1, x2, y2;           // normalized rect from the cfg
        Uint8 r = 255, g = 255, b = 255, a = 255;
        int flags = 0;
        float aspect = 0;               // height/width in pixels (0 = use rect as is)
        Kind kind = Kind::Button;
        SDL_FRect px{};                 // computed for the current screen size
        SDL_Texture* texture = nullptr;
        int pressCount = 0;
    };

    bool enabled = false;

    bool loadLayoutText(const char* cfg);                       // parse touch_addbutton lines
    bool loadLayoutFile(const std::string& path);               // via SDL_LoadFile (works for Android assets)
    void loadTextures(SDL_Renderer* r, const std::string& dir); // dir/<basename>.png via stb_image
    void setScreen(int w, int h);                               // recompute pixel rects
    void event(const SDL_Event& e);
    void setSuppressed(bool on);                                // dead / spectating: nothing drawn, nothing pressable, held buttons let go
    void setVisible(const std::string& buttonName, bool on) { if (on) hidden_.erase(buttonName); else hidden_.insert(buttonName); }
    bool onControl(float x, float y) const {                    // is this pixel on a button or the joystick?
        if (suppressed_) return false;
        for (const Button& b : buttons_)
            if ((b.kind == Kind::Button || b.kind == Kind::Joy) && !hidden_.count(b.name) && x >= b.px.x && x <= b.px.x + b.px.w && y >= b.px.y && y <= b.px.y + b.px.h) return true;
        return false;
    }
    void loadWeaponIcons(SDL_Renderer* r, const std::string& dir);   // dir/<weapon>.png
    void setSlotIcon(const std::string& buttonName, const std::string& weapon);  // e.g. ("slot_primary","m4a1")
    bool scoresHeld() const { return isHeld("+showscores"); }   // the hold-only scoreboard button; still works while dead / spectating
    void takeLook(float& dyaw, float& dpitch, float dt = 0.f);  // accumulated look since last call; dt > 0 adds the held < / > turn buttons (+lookleft / +lookright); while jump is held they strafe instead
    void merge(UserCmd& c) const;                               // touch -> UserCmd
    std::vector<std::string> takeCommands();                    // one-shot commands (slot2, buy, ...)
    void draw(SDL_Renderer* r) const;
    const std::vector<Button>& buttons() const { return buttons_; }
    ~TouchControls();

private:
    struct Finger { enum Role { None, Btn, Joy, Move, Look } role = None; int btn = -1;
                    float cx = 0, cy = 0, x = 0, y = 0, radius = 1; };
    std::vector<Button> buttons_;
    std::unordered_set<std::string> hidden_;     // buttons that are neither drawn nor pressable right now
    std::unordered_map<SDL_FingerID, Finger> fingers_;
    std::unordered_map<std::string, int> held_;
    std::vector<std::string> commands_;
    float scrW_ = 1920, scrH_ = 1080, lookYaw_ = 0, lookPitch_ = 0;
    int joyIdx_ = -1, moveIdx_ = -1, lookIdx_ = -1;
    bool suppressed_ = false;
    bool duckToggled_ = false;                  // "toggleduck" button: tap to crouch, tap again to stand
    SDL_Texture* joyTex_ = nullptr;
    std::unordered_map<std::string, SDL_Texture*> textures_owned_;
    std::unordered_map<std::string, SDL_Texture*> weaponIcons_;      // weapon name -> texture
    std::unordered_map<std::string, std::string> slotIcon_;          // button name -> weapon name
    static constexpr float kLookDegPerPx = 0.12f;
    static constexpr float kHoldTurnDegPerSec = 140.f;          // turn speed of the held < / > buttons
    static constexpr float kButtonScale = 0.8f;                 // size of buttons and joystick; 1 = as in the layout file
    void press(Button& b);
    void release(Button& b);
    bool isHeld(const char* cmd) const;
    void analog(float& fwd, float& side) const;
};
