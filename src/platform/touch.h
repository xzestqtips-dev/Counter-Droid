#pragma once
#include <SDL3/SDL.h>
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include "platform/input.h"

class TouchControls {
public:
    enum class Kind { Button, Look, Move, Joy };

    struct Button {
        std::string name, tex, cmd;
        float x1, y1, x2, y2;
        Uint8 r = 255, g = 255, b = 255, a = 255;
        int flags = 0;
        float aspect = 0;
        Kind kind = Kind::Button;
        SDL_FRect px{};
        SDL_Texture *texture = nullptr;
        int pressCount = 0;
    };

    bool enabled = false;

    bool loadLayoutText(const char *cfg);
    bool loadLayoutFile(const std::string &path);
    void loadTextures(SDL_Renderer *r, const std::string &dir);
    void setScreen(int w, int h);
    void event(const SDL_Event &e);
    void setSuppressed(bool on);

    void setVisible(const std::string &buttonName, bool on) {
        if (on) {
            hidden_.erase(buttonName);
        } else {
            hidden_.insert(buttonName);
        }
    }

    bool onControl(float x, float y) const {
        if (suppressed_) {
            return false;
        }
        for (const Button &b : buttons_) {
            if ((b.kind == Kind::Button || b.kind == Kind::Joy) && !hidden_.count(b.name) &&
                x >= b.px.x && x <= b.px.x + b.px.w && y >= b.px.y && y <= b.px.y + b.px.h) {
                return true;
            }
        }
        return false;
    }

    void loadWeaponIcons(SDL_Renderer *r, const std::string &dir);
    void setSlotIcon(const std::string &buttonName, const std::string &weapon);

    bool scoresHeld() const {
        return isHeld("+showscores");
    }

    void takeLook(float &dyaw, float &dpitch, float dt = 0.f);
    void merge(UserCmd &c) const;
    std::vector<std::string> takeCommands();
    void draw(SDL_Renderer *r) const;

    const std::vector<Button> &buttons() const {
        return buttons_;
    }

    ~TouchControls();

private:
    struct Finger {
        enum Role { None, Btn, Joy, Move, Look } role = None;

        int btn = -1;
        float cx = 0, cy = 0, x = 0, y = 0, radius = 1;
    };

    std::vector<Button> buttons_;
    std::unordered_set<std::string> hidden_;
    std::unordered_map<SDL_FingerID, Finger> fingers_;
    std::unordered_map<std::string, int> held_;
    std::vector<std::string> commands_;
    float scrW_ = 1920, scrH_ = 1080, lookYaw_ = 0, lookPitch_ = 0;
    int joyIdx_ = -1, moveIdx_ = -1, lookIdx_ = -1;
    bool suppressed_ = false;
    bool duckToggled_ = false;
    SDL_Texture *joyTex_ = nullptr;
    std::unordered_map<std::string, SDL_Texture *> textures_owned_;
    std::unordered_map<std::string, SDL_Texture *> weaponIcons_;
    std::unordered_map<std::string, std::string> slotIcon_;
    static constexpr float kLookDegPerPx = 0.12f;
    static constexpr float kHoldTurnDegPerSec = 140.f;
    static constexpr float kButtonScale = 0.8f;
    void press(Button &b);
    void release(Button &b);
    bool isHeld(const char *cmd) const;
    void analog(float &fwd, float &side) const;
};
