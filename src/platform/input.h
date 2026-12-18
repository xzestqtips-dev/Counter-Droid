#pragma once
#include <SDL3/SDL.h>
#include "platform/bindcodes.h"
#include <string>
#include <vector>

struct UserCmd {
    float forwardmove = 0, sidemove = 0, upmove = 0;
    float yaw = 0, pitch = 0;
    bool jump = false, duck = false, fire = false, use = false, attack2 = false, reload = false;
    bool autoJump = false;
    bool walk = false;
};

class Input {
public:
    void handleEvent(const SDL_Event& e);

    void setAngles(float yaw, float pitch) {
        yaw_ = yaw;
        pitch_ = pitch;
        dyaw_ = dpitch_ = 0;
    }

    void addLook(float dyaw, float dpitch) {
        dyaw_ += dyaw * touchSens_;
        dpitch_ += dpitch * touchSens_ * (invertY_ ? -1.f : 1.f);
    }

    // CS 1.6: look speed scales with the zoom, sens * (fov / 90) * zoom_sensitivity_ratio (1.2).
    void setZoomFov(int fov) {
        constexpr float kZoomSensitivityRatio = 1.2f;
        lookScale_ = (fov > 0 && fov < 90) ? float(fov) / 90.f * kZoomSensitivityRatio : 1.f;
    }

    void setLookOptions(float mouseSens, float touchSens, bool invertY) {
        mouseSens_ = mouseSens;
        touchSens_ = touchSens;
        invertY_ = invertY;
    }

    void setBinds(const int* keys, int n) {
        leftBound_ = false;
        for (int i = 0; i < n && i < kBinds; ++i) {
            bind_[i] = keys[i];
            if (keys[i] == bind::kMouseLeft) {
                leftBound_ = true;
            }
        }
    }

    UserCmd sample(float dt = 0.01f);

    std::vector<std::string> takeCommands() {
        std::vector<std::string> c;
        c.swap(cmds_);
        return c;
    }

    bool gamepadConnected() const { return pad_ != nullptr; }

    ~Input();

private:
    void openPad(SDL_JoystickID id);
    void closePad();
    SDL_Gamepad* pad_ = nullptr;
    float axis_[SDL_GAMEPAD_AXIS_COUNT] = {};
    bool pbtn_[SDL_GAMEPAD_BUTTON_COUNT] = {};
    std::vector<std::string> cmds_;
    bool keys_[SDL_SCANCODE_COUNT] = {};
    static constexpr int kBinds = 16;
    int bind_[kBinds] = {SDL_SCANCODE_W,      SDL_SCANCODE_S,     SDL_SCANCODE_A,
                         SDL_SCANCODE_D,      SDL_SCANCODE_SPACE, SDL_SCANCODE_LCTRL,
                         SDL_SCANCODE_LSHIFT, SDL_SCANCODE_E};
    bool leftBound_ = false;
    bool mouse_[8] = {};
    float wheelUp_ = 0.f, wheelDn_ = 0.f;
    static constexpr float kWheelHold = 0.06f;

    bool held(int b) const {
        const int c = bind_[b];
        if (c > 0 && c < SDL_SCANCODE_COUNT) {
            return keys_[c];
        }
        if (c >= bind::kMouseLeft && c <= bind::kMouseX2) {
            return mouse_[c - 1000];
        }
        if (c == bind::kWheelUp) {
            return wheelUp_ > 0.f;
        }
        if (c == bind::kWheelDown) {
            return wheelDn_ > 0.f;
        }
        return false;
    }

    float yaw_ = 0, pitch_ = 0, dyaw_ = 0, dpitch_ = 0, lookScale_ = 1.f;
    bool fire_ = false;
    float mouseSens_ = 1.f, touchSens_ = 1.f;
    bool invertY_ = false;
};
