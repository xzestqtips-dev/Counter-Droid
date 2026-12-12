#include "platform/input.h"
#include <algorithm>
#include <cmath>

Input::~Input() { closePad(); }

void Input::openPad(SDL_JoystickID id) {
    if (pad_) return;
    pad_ = SDL_OpenGamepad(id);
    if (pad_) SDL_Log("gamepad: %s", SDL_GetGamepadName(pad_));
}

void Input::closePad() {
    if (pad_) SDL_CloseGamepad(pad_);
    pad_ = nullptr;
    std::fill(std::begin(axis_), std::end(axis_), 0.f); std::fill(std::begin(pbtn_), std::end(pbtn_), false);
}

void Input::handleEvent(const SDL_Event& e) {
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (e.key.scancode < SDL_SCANCODE_COUNT) keys_[e.key.scancode] = e.key.down;
        break;
    case SDL_EVENT_MOUSE_MOTION:
        dyaw_ -= e.motion.xrel * 0.022f * 3.0f * mouseSens_;
        dpitch_ += e.motion.yrel * 0.022f * 3.0f * mouseSens_ * (invertY_ ? -1.f : 1.f);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e.button.button == SDL_BUTTON_LEFT) fire_ = e.button.down;
        break;
    case SDL_EVENT_GAMEPAD_ADDED:
        openPad(e.gdevice.which);
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        if (pad_ && SDL_GetGamepadID(pad_) == e.gdevice.which) {
            closePad();
            int n = 0; SDL_JoystickID* ids = SDL_GetGamepads(&n);          // another one still plugged in takes over
            if (ids) { if (n > 0) openPad(ids[0]); SDL_free(ids); }
        }
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (pad_ && SDL_GetGamepadID(pad_) == e.gaxis.which && e.gaxis.axis < SDL_GAMEPAD_AXIS_COUNT)
            axis_[e.gaxis.axis] = std::max(-1.f, std::min(1.f, float(e.gaxis.value) / 32767.f));
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        if (!pad_ || SDL_GetGamepadID(pad_) != e.gbutton.which || e.gbutton.button >= SDL_GAMEPAD_BUTTON_COUNT) break;
        pbtn_[e.gbutton.button] = e.gbutton.down;
        if (e.gbutton.down) switch (e.gbutton.button) {
            case SDL_GAMEPAD_BUTTON_DPAD_UP:    cmds_.push_back("slot1"); break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: cmds_.push_back("slot2"); break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN:  cmds_.push_back("slot3"); break;
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT:  cmds_.push_back("slot4"); break;
            case SDL_GAMEPAD_BUTTON_BACK:       cmds_.push_back("buy"); break;
            case SDL_GAMEPAD_BUTTON_START:      cmds_.push_back("menu"); break;
            default: break;
        }
        break;
    // Fingers are not handled here: TouchControls (touch.cpp) consumes SDL_EVENT_FINGER_* and the engine disables touch -> mouse events.
    default: break;
    }
}

namespace {
// Radial dead zone, rescaled so the response starts at 0, then a squared curve for fine aim near the centre.
void stick(float x, float y, float dz, float& ox, float& oy) {
    const float m = std::sqrt(x * x + y * y);
    if (m <= dz) { ox = oy = 0.f; return; }
    const float k = std::min(1.f, (m - dz) / (1.f - dz));
    ox = x / m * k; oy = y / m * k;
}
}

UserCmd Input::sample(float dt) {
    float lx = 0, ly = 0, rx = 0, ry = 0;
    if (pad_) {
        stick(axis_[SDL_GAMEPAD_AXIS_LEFTX], axis_[SDL_GAMEPAD_AXIS_LEFTY], 0.22f, lx, ly);
        stick(axis_[SDL_GAMEPAD_AXIS_RIGHTX], axis_[SDL_GAMEPAD_AXIS_RIGHTY], 0.18f, rx, ry);
        const float mag = std::sqrt(rx * rx + ry * ry);
        dyaw_ -= rx * mag * 220.f * dt;                       // right = turn right (yaw falls); stick up = look up (pitch falls)
        dpitch_ += ry * mag * 140.f * dt;
    }
    yaw_ += dyaw_; pitch_ = std::clamp(pitch_ + dpitch_, -89.f, 89.f);
    dyaw_ = dpitch_ = 0;
    UserCmd c;
    c.forwardmove = (keys_[SDL_SCANCODE_W] ? 1.f : 0.f) - (keys_[SDL_SCANCODE_S] ? 1.f : 0.f);
    c.sidemove    = (keys_[SDL_SCANCODE_D] ? 1.f : 0.f) - (keys_[SDL_SCANCODE_A] ? 1.f : 0.f);
    c.jump = keys_[SDL_SCANCODE_SPACE];
    c.duck = keys_[SDL_SCANCODE_LCTRL];
    c.use  = keys_[SDL_SCANCODE_E];
    c.walk = keys_[SDL_SCANCODE_LSHIFT] || keys_[SDL_SCANCODE_RSHIFT];
    c.fire = fire_;
    if (pad_) {
        c.forwardmove = std::max(-1.f, std::min(1.f, c.forwardmove - ly));
        c.sidemove    = std::max(-1.f, std::min(1.f, c.sidemove + lx));
        c.jump   = c.jump || pbtn_[SDL_GAMEPAD_BUTTON_SOUTH];
        c.duck   = c.duck || pbtn_[SDL_GAMEPAD_BUTTON_EAST];
        c.reload = pbtn_[SDL_GAMEPAD_BUTTON_WEST];
        c.use    = c.use || pbtn_[SDL_GAMEPAD_BUTTON_NORTH];
        c.walk   = c.walk || pbtn_[SDL_GAMEPAD_BUTTON_LEFT_STICK];
        c.fire    = c.fire || axis_[SDL_GAMEPAD_AXIS_RIGHT_TRIGGER] > 0.5f;
        c.attack2 = axis_[SDL_GAMEPAD_AXIS_LEFT_TRIGGER] > 0.5f;
    }
    c.yaw = yaw_; c.pitch = pitch_;
    return c;
}
