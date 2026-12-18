#pragma once
// CS 1.6 client view: the camera effects that hl_dll / cs16-client view.cpp (V_CalcBob, V_CalcNormalRefdef) add on top of
// origin + view_ofs + viewangles + punchangle. Header-only, no dependencies.
//
//  * View bob:  bob = speed2D * cl_bob, shaped by a sine over cl_bobcycle, clamped to [-7, 4]. Added to the eye height
//    and (by the viewmodel) to the gun. It keeps its last value in the air (V_CalcBob returns the old bob when off ground).
//  * Stair smoothing: while on the ground the view height follows the player's origin upward at 150 u/s, never lagging
//    more than 18 units behind it. Stepping down is instant. This is also what makes standing up from a duck smooth.
//
// CS 1.6 defaults: cl_bob 0.01, cl_bobcycle 0.8, cl_bobup 0.5.

#include <algorithm>
#include <cmath>

namespace viewcalc {

struct Tuning {
    float bob = 0.01f, bobCycle = 0.8f, bobUp = 0.5f;
    float stairSpeed = 150.f, stairMax = 18.f;
    float snapDistance = 64.f; // a bigger jump than this is a teleport / respawn, not a step
};

class ViewCalc {
public:
    Tuning tune;

    void reset() {
        started_ = false;
        bob_ = 0.f;
        bobTime_ = 0.0;
        lag_ = 0.f;
    }

    // Once per rendered frame. `time` is a running clock (a repeated time is ignored), `dt` the frame time.
    void update(double time, float dt, const float origin[3], const float vel[3], bool onGround) {
        if (!started_) {
            started_ = true;
            lastTime_ = time;
            oldZ_ = origin[2];
            lag_ = 0.f;
            return;
        }
        if (time == lastTime_) {
            return;
        }
        lastTime_ = time;

        if (onGround) {
            bobTime_ += dt;
            float cycle = float(bobTime_ - std::floor(bobTime_ / tune.bobCycle) * tune.bobCycle);
            cycle /= tune.bobCycle;
            constexpr float kPi = 3.14159265358979f;
            cycle = cycle < tune.bobUp ? kPi * cycle / tune.bobUp
                                       : kPi + kPi * (cycle - tune.bobUp) / (1.f - tune.bobUp);
            const float speed = std::sqrt(vel[0] * vel[0] + vel[1] * vel[1]) * tune.bob;
            bob_ = speed * 0.3f + speed * 0.7f * std::sin(cycle);
            bob_ = std::max(std::min(bob_, 4.f), -7.f);
        }

        if (onGround && origin[2] - oldZ_ > 0.f && origin[2] - oldZ_ < tune.snapDistance) {
            oldZ_ += dt * tune.stairSpeed;
            if (oldZ_ > origin[2]) {
                oldZ_ = origin[2];
            }
            if (origin[2] - oldZ_ > tune.stairMax) {
                oldZ_ = origin[2] - tune.stairMax;
            }
        } else {
            oldZ_ = origin[2];
        }
        lag_ = oldZ_ - origin[2];
    }

    float bob() const { return bob_; }

    // Add to the eye height (<= 0): how far the smoothed view trails the real origin.
    float eyeLag() const { return lag_; }

private:
    bool started_ = false;
    double lastTime_ = 0.0, bobTime_ = 0.0;
    float bob_ = 0.f, oldZ_ = 0.f, lag_ = 0.f;
};

} // namespace viewcalc
