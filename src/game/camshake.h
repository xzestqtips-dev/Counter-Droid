#pragma once
// Camera shake, CS 1.6 style. Three things move the camera besides your own mouse:
//   1. weapon recoil punch (Arsenal::punch(), already there, drops with PM_DropPunchAngle),
//   2. view kicks: a short punch when you are hit or land hard (same decay as the recoil punch, so it feels like the same system),
//   3. screen shake (UTIL_ScreenShake / env_shake): random offset + roll that fades out, from explosions.
// The kick and shake numbers are tuned by feel, not read out of the game: change the constants below to taste.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace camshake {

struct Tuning {
    float hitPitch = 0.045f, hitPitchMax = 3.0f;     // degrees of upward flick per point of damage, capped
    float hitRoll = 0.06f, hitRollMax = 3.0f;        // degrees of roll away from the side the shot came from
    float landMinSpeed = 250.f, landRollPerSpeed = 0.013f;   // landing, PM_CheckFalling: punchangle[ROLL] = fall speed * 0.013 once the fall speed reaches 250 (no pitch dip)
    float fallPitchPerDmg = 0.10f, fallPitchMax = 9.0f;        // fall damage: harder downward slam than a plain landing
    float fallShakeBase = 5.f, fallShakePerDmg = 0.25f, fallShakeMax = 18.f, fallShakeTime = 0.7f;   // rattle after the slam
    float shakeOffsetScale = 0.30f;                  // world units of camera offset per unit of shake amplitude
    float shakeRollScale = 0.20f;                    // degrees of roll per unit of shake amplitude
};

class CamShake {
public:
    Tuning tune;

    // ---- view kicks: added to the weapon punch (degrees, GoldSrc: pitch - = up) ----
    void hit(float dmg, float side /* -1 left .. +1 right of the view, 0 = from front/behind */) {
        const float up = std::min(dmg * tune.hitPitch, tune.hitPitchMax);
        const float roll = std::min(dmg * tune.hitRoll, tune.hitRollMax) * side;
        px_ -= up; pz_ += roll;
    }
    void land(float fallSpeed) {
        if (fallSpeed < tune.landMinSpeed) return;
        pz_ = fallSpeed * tune.landRollPerSpeed;       // screen tilts sideways on touchdown (assigned, not added, like pm_shared); drops with PM_DropPunchAngle
    }

    void fallDamage(float dmg) {                      // took fall damage: slam the view down, roll a little, rattle it
        px_ += std::min(dmg * tune.fallPitchPerDmg, tune.fallPitchMax);
        shake(std::min(tune.fallShakeBase + dmg * tune.fallShakePerDmg, tune.fallShakeMax), 25.f, tune.fallShakeTime + std::min(dmg * 0.01f, 0.5f));
    }

    // ---- screen shake: amplitude (units), frequency (Hz), duration (s). Fades out linearly. ----
    void shake(float amplitude, float frequency, float duration) {
        if (amplitude <= 0.f || duration <= 0.f) return;
        if (amplitude_ > 0.f && left_ > 0.f && amplitude_ * (left_ / dur_) > amplitude) return;   // a stronger one is still running
        amplitude_ = amplitude; freq_ = std::max(frequency, 1.f); dur_ = left_ = duration; nextAt_ = 0.f;
    }
    // UTIL_ScreenShake: strength falls off linearly to 0 at `radius` from the blast; only when standing on something (no air shake).
    void blast(float distance, float radius, float amplitude, float frequency, float duration, bool onGround) {
        if (!onGround || radius <= 0.f || distance >= radius) return;
        shake(amplitude * (1.f - distance / radius), frequency, duration);
    }

    void tick(float dt) {
        // kicks drop like the weapon punch (PM_DropPunchAngle)
        const float len = std::sqrt(px_ * px_ + pz_ * pz_);
        if (len > 0.f) { const float k = std::max(len - (10.f + len * .5f) * dt, 0.f) / len; px_ *= k; pz_ *= k; }
        if (left_ > 0.f) {
            left_ -= dt; nextAt_ -= dt;
            if (nextAt_ <= 0.f) { nextAt_ = 1.f / freq_; for (float& o : off_) o = rnd() * amplitude_; roll_ = rnd() * amplitude_; }
            if (left_ <= 0.f) { left_ = 0.f; amplitude_ = 0.f; for (float& o : off_) o = 0.f; roll_ = 0.f; }
        }
    }
    void reset() { px_ = pz_ = 0.f; left_ = amplitude_ = 0.f; for (float& o : off_) o = 0.f; roll_ = 0.f; }

    // What the camera adds this frame.
    float punchPitch() const { return px_; }
    float punchRoll() const { return pz_ + shakeRoll(); }
    void offset(float o[3]) const { const float f = fade() * tune.shakeOffsetScale; for (int i = 0; i < 3; ++i) o[i] = off_[i] * f; }
    bool active() const { return left_ > 0.f || std::fabs(px_) > 1e-3f || std::fabs(pz_) > 1e-3f; }

private:
    float fade() const { return dur_ > 0.f && left_ > 0.f ? left_ / dur_ : 0.f; }
    float shakeRoll() const { return roll_ * fade() * tune.shakeRollScale; }
    float rnd() { s_ ^= s_ << 13; s_ ^= s_ >> 17; s_ ^= s_ << 5; return float(s_ & 0xFFFF) / 32768.f - 1.f; }   // -1..1
    float px_ = 0, pz_ = 0;                       // kick punch (pitch, roll)
    float amplitude_ = 0, freq_ = 1, dur_ = 0, left_ = 0, nextAt_ = 0, off_[3] = {0, 0, 0}, roll_ = 0;
    uint32_t s_ = 2463534242u;
};

} // namespace camshake
