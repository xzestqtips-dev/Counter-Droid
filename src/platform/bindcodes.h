#pragma once
#include <SDL3/SDL.h>
#include <string>

// Key binds are stored as ints. 1..SDL_SCANCODE_COUNT-1 are keyboard scancodes (as before);
// the codes below are mouse buttons and the wheel. 0 = unbound.
namespace bind {
constexpr int kMouseLeft = 1001, kMouseMiddle = 1002, kMouseRight = 1003, kMouseX1 = 1004,
              kMouseX2 = 1005, kWheelUp = 1010, kWheelDown = 1011;

inline bool isMouse(int c) {
    return c >= 1000;
}

inline bool isWheel(int c) {
    return c == kWheelUp || c == kWheelDown;
}

inline bool valid(int c) {
    return c == 0 || (c > 0 && c < SDL_SCANCODE_COUNT) || (c >= kMouseLeft && c <= kMouseX2) ||
           isWheel(c);
}

inline int fromButton(int b) {
    switch (b) {
    case SDL_BUTTON_LEFT:
        return kMouseLeft;
    case SDL_BUTTON_MIDDLE:
        return kMouseMiddle;
    case SDL_BUTTON_RIGHT:
        return kMouseRight;
    case SDL_BUTTON_X1:
        return kMouseX1;
    case SDL_BUTTON_X2:
        return kMouseX2;
    default:
        return 0;
    }
}

// Physical wheel direction (undoes the OS "natural scrolling" flip).
inline int fromWheel(const SDL_MouseWheelEvent &w) {
    const float y = w.direction == SDL_MOUSEWHEEL_FLIPPED ? -w.y : w.y;
    return y > 0.f ? kWheelUp : y < 0.f ? kWheelDown : 0;
}

// Held right now (keyboard or mouse button; the wheel has no held state).
inline bool down(int c) {
    if (c > 0 && c < SDL_SCANCODE_COUNT) {
        return SDL_GetKeyboardState(nullptr)[c];
    }
    if (c >= kMouseLeft && c <= kMouseX2) {
        return (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_MASK(c - 1000)) != 0;
    }
    return false;
}

inline std::string name(int c) {
    switch (c) {
    case kMouseLeft:
        return "mouse left";
    case kMouseMiddle:
        return "mouse middle";
    case kMouseRight:
        return "mouse right";
    case kMouseX1:
        return "mouse 4";
    case kMouseX2:
        return "mouse 5";
    case kWheelUp:
        return "wheel up";
    case kWheelDown:
        return "wheel down";
    default:
        break;
    }
    if (c > 0 && c < SDL_SCANCODE_COUNT) {
        const char *n = SDL_GetScancodeName(SDL_Scancode(c));
        return n ? n : "";
    }
    return "";
}
} // namespace bind
