#pragma once
#include <SDL3/SDL.h>
#include <string>
#include <vector>

// Per-frame player command, shaped like the GoldSrc usercmd the pm code expects.
struct UserCmd {
    float forwardmove = 0, sidemove = 0, upmove = 0;
    float yaw = 0, pitch = 0;      // degrees
    bool jump = false, duck = false, fire = false, use = false, attack2 = false, reload = false;
    bool walk = false;             // +speed (shift-walk): move at 0.52 x weapon max speed, quiet and accurate
};

class Input {
public:
    void handleEvent(const SDL_Event& e);
    void setAngles(float yaw, float pitch) { yaw_ = yaw; pitch_ = pitch; dyaw_ = dpitch_ = 0; }
    void addLook(float dyaw, float dpitch) { dyaw_ += dyaw * touchSens_; dpitch_ += dpitch * touchSens_ * (invertY_ ? -1.f : 1.f); }   // touch look
    // Options > Touch: speed multipliers of the mouse and of the touch look (1 = the built-in speed), and the vertical inversion of both.
    void setLookOptions(float mouseSens, float touchSens, bool invertY) { mouseSens_ = mouseSens; touchSens_ = touchSens; invertY_ = invertY; }
    UserCmd sample(float dt = 0.01f);   // call once per tick (dt = tick length: the gamepad's look stick turns at a rate)
    // One-shot commands from gamepad buttons (slot1..4, buy, menu): route them like TouchControls::takeCommands().
    std::vector<std::string> takeCommands() { std::vector<std::string> c; c.swap(cmds_); return c; }
    bool gamepadConnected() const { return pad_ != nullptr; }
    ~Input();
    // Gamepad layout (SDL standard mapping): left stick move, right stick look, RT fire, LT secondary fire / scope, A jump, B duck (hold),
    // X reload, Y use / pick up, L3 walk (hold), D-pad up/right/down/left = slot1 / slot2 / slot3 / slot4, Back = buy menu, Start = menu.
    // Touch screens are handled by TouchControls (finger events) and the engine turns off finger -> mouse events, so nothing here.
private:
    void openPad(SDL_JoystickID id);
    void closePad();
    SDL_Gamepad* pad_ = nullptr;
    float axis_[SDL_GAMEPAD_AXIS_COUNT] = {};
    bool pbtn_[SDL_GAMEPAD_BUTTON_COUNT] = {};
    std::vector<std::string> cmds_;
    bool keys_[SDL_SCANCODE_COUNT] = {};
    float yaw_ = 0, pitch_ = 0, dyaw_ = 0, dpitch_ = 0;
    bool fire_ = false;
    float mouseSens_ = 1.f, touchSens_ = 1.f; bool invertY_ = false;
};
