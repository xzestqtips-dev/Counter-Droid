#include "platform/input.h"
#include <algorithm>
#include <cmath>

Input::~Input() {
    closePad();
}

void Input::openPad(SDL_JoystickID id) {
    if (pad_) {
        return;
    }
    pad_ = SDL_OpenGamepad(id);
    if (pad_) {
        SDL_Log("gamepad: %s", SDL_GetGamepadName(pad_));
    }
}

void Input::closePad() {
    if (pad_) {
        SDL_CloseGamepad(pad_);
    }
    pad_ = nullptr;
    std::fill(std::begin(axis_), std::end(axis_), 0.f);
    std::fill(std::begin(pbtn_), std::end(pbtn_), false);
}

void Input::handleEvent(const SDL_Event &e) {
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (e.key.scancode < SDL_SCANCODE_COUNT) {
            keys_[e.key.scancode] = e.key.down;
        }
        break;
    case SDL_EVENT_MOUSE_MOTION:
        dyaw_ -= e.motion.xrel * 0.022f * 3.0f * mouseSens_;
        dpitch_ += e.motion.yrel * 0.022f * 3.0f * mouseSens_ * (invertY_ ? -1.f : 1.f);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e.button.button == SDL_BUTTON_LEFT) {
            fire_ = e.button.down;
        }
        if (e.button.button < 8) {
            mouse_[e.button.button] = e.button.down;
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL: {
        const int w = bind::fromWheel(e.wheel);
        if (w == bind::kWheelUp) {
            wheelUp_ = kWheelHold;
        } else if (w == bind::kWheelDown) {
            wheelDn_ = kWheelHold;
        }
        break;
    }
    case SDL_EVENT_GAMEPAD_ADDED:
        openPad(e.gdevice.which);
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        if (pad_ && SDL_GetGamepadID(pad_) == e.gdevice.which) {
            closePad();
            int n = 0;
            SDL_JoystickID *ids = SDL_GetGamepads(&n);
            if (ids) {
                if (n > 0) {
                    openPad(ids[0]);
                }
                SDL_free(ids);
            }
        }
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (pad_ && SDL_GetGamepadID(pad_) == e.gaxis.which &&
            e.gaxis.axis < SDL_GAMEPAD_AXIS_COUNT) {
            axis_[e.gaxis.axis] = std::max(-1.f, std::min(1.f, float(e.gaxis.value) / 32767.f));
        }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        if (!pad_ || SDL_GetGamepadID(pad_) != e.gbutton.which ||
            e.gbutton.button >= SDL_GAMEPAD_BUTTON_COUNT) {
            break;
        }
        pbtn_[e.gbutton.button] = e.gbutton.down;
        if (e.gbutton.down) {
            switch (e.gbutton.button) {
            case SDL_GAMEPAD_BUTTON_DPAD_UP:
                cmds_.push_back("slot1");
                break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
                cmds_.push_back("slot2");
                break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
                cmds_.push_back("slot3");
                break;
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
                cmds_.push_back("slot4");
                break;
            case SDL_GAMEPAD_BUTTON_BACK:
                cmds_.push_back("buy");
                break;
            case SDL_GAMEPAD_BUTTON_START:
                cmds_.push_back("menu");
                break;
            default:
                break;
            }
        }
        break;

    default:
        break;
    }
}

namespace {

void stick(float x, float y, float dz, float &ox, float &oy) {
    const float m = std::sqrt(x * x + y * y);
    if (m <= dz) {
        ox = oy = 0.f;
        return;
    }
    const float k = std::min(1.f, (m - dz) / (1.f - dz));
    ox = x / m * k;
    oy = y / m * k;
}
} // namespace

UserCmd Input::sample(float dt) {
    float lx = 0, ly = 0, rx = 0, ry = 0;
    if (pad_) {
        stick(axis_[SDL_GAMEPAD_AXIS_LEFTX], axis_[SDL_GAMEPAD_AXIS_LEFTY], 0.22f, lx, ly);
        stick(axis_[SDL_GAMEPAD_AXIS_RIGHTX], axis_[SDL_GAMEPAD_AXIS_RIGHTY], 0.18f, rx, ry);
        const float mag = std::sqrt(rx * rx + ry * ry);
        dyaw_ -= rx * mag * 220.f * dt;
        dpitch_ += ry * mag * 140.f * dt;
    }
    yaw_ += dyaw_;
    pitch_ = std::clamp(pitch_ + dpitch_, -89.f, 89.f);
    dyaw_ = dpitch_ = 0;
    UserCmd c;
    c.forwardmove = (held(0) ? 1.f : 0.f) - (held(1) ? 1.f : 0.f);
    c.sidemove = (held(3) ? 1.f : 0.f) - (held(2) ? 1.f : 0.f);
    c.jump = held(4);
    c.duck = held(5);
    c.use = held(7);
    c.walk = held(6) || (bind_[6] == SDL_SCANCODE_LSHIFT && keys_[SDL_SCANCODE_RSHIFT]);
    c.fire = fire_ && !leftBound_;
    wheelUp_ = std::max(0.f, wheelUp_ - dt);
    wheelDn_ = std::max(0.f, wheelDn_ - dt);
    if (pad_) {
        c.forwardmove = std::max(-1.f, std::min(1.f, c.forwardmove - ly));
        c.sidemove = std::max(-1.f, std::min(1.f, c.sidemove + lx));
        c.jump = c.jump || pbtn_[SDL_GAMEPAD_BUTTON_SOUTH];
        c.duck = c.duck || pbtn_[SDL_GAMEPAD_BUTTON_EAST];
        c.reload = pbtn_[SDL_GAMEPAD_BUTTON_WEST];
        c.use = c.use || pbtn_[SDL_GAMEPAD_BUTTON_NORTH];
        c.walk = c.walk || pbtn_[SDL_GAMEPAD_BUTTON_LEFT_STICK];
        c.fire = c.fire || axis_[SDL_GAMEPAD_AXIS_RIGHT_TRIGGER] > 0.5f;
        c.attack2 = axis_[SDL_GAMEPAD_AXIS_LEFT_TRIGGER] > 0.5f;
    }
    c.yaw = yaw_;
    c.pitch = pitch_;
    return c;
}
