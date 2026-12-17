#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace camshake {

struct Tuning {
    float hitPitch = 0.045f, hitPitchMax = 3.0f;
    float hitRoll = 0.06f, hitRollMax = 3.0f;
    float landMinSpeed = 250.f, landRollPerSpeed = 0.013f;
    float fallPitchPerDmg = 0.10f, fallPitchMax = 9.0f;
    float fallShakeBase = 5.f, fallShakePerDmg = 0.25f, fallShakeMax = 18.f, fallShakeTime = 0.7f;
    float shakeOffsetScale = 0.30f;
    float shakeRollScale = 0.20f;
};

class CamShake {
public:
    Tuning tune;

    void hit(float dmg, float side) {
        const float up = std::min(dmg * tune.hitPitch, tune.hitPitchMax);
        const float roll = std::min(dmg * tune.hitRoll, tune.hitRollMax) * side;
        px_ -= up;
        pz_ += roll;
    }

    void land(float fallSpeed) {
        if (fallSpeed < tune.landMinSpeed) {
            return;
        }
        pz_ = fallSpeed * tune.landRollPerSpeed;
    }

    void fallDamage(float dmg) {
        px_ += std::min(dmg * tune.fallPitchPerDmg, tune.fallPitchMax);
        shake(std::min(tune.fallShakeBase + dmg * tune.fallShakePerDmg, tune.fallShakeMax),
              25.f,
              tune.fallShakeTime + std::min(dmg * 0.01f, 0.5f));
    }

    void shake(float amplitude, float frequency, float duration) {
        if (amplitude <= 0.f || duration <= 0.f) {
            return;
        }
        if (amplitude_ > 0.f && left_ > 0.f && amplitude_ * (left_ / dur_) > amplitude) {
            return;
        }
        amplitude_ = amplitude;
        freq_ = std::max(frequency, 1.f);
        dur_ = left_ = duration;
        nextAt_ = 0.f;
    }

    void blast(float distance,
               float radius,
               float amplitude,
               float frequency,
               float duration,
               bool onGround) {
        if (!onGround || radius <= 0.f || distance >= radius) {
            return;
        }
        shake(amplitude * (1.f - distance / radius), frequency, duration);
    }

    void tick(float dt) {

        const float len = std::sqrt(px_ * px_ + pz_ * pz_);
        if (len > 0.f) {
            const float k = std::max(len - (10.f + len * .5f) * dt, 0.f) / len;
            px_ *= k;
            pz_ *= k;
        }
        if (left_ > 0.f) {
            left_ -= dt;
            nextAt_ -= dt;
            if (nextAt_ <= 0.f) {
                nextAt_ = 1.f / freq_;
                for (float &o : off_) {
                    o = rnd() * amplitude_;
                }
                roll_ = rnd() * amplitude_;
            }
            if (left_ <= 0.f) {
                left_ = 0.f;
                amplitude_ = 0.f;
                for (float &o : off_) {
                    o = 0.f;
                }
                roll_ = 0.f;
            }
        }
    }

    void reset() {
        px_ = pz_ = 0.f;
        left_ = amplitude_ = 0.f;
        for (float &o : off_) {
            o = 0.f;
        }
        roll_ = 0.f;
    }

    float punchPitch() const {
        return px_;
    }

    float punchRoll() const {
        return pz_ + shakeRoll();
    }

    void offset(float o[3]) const {
        const float f = fade() * tune.shakeOffsetScale;
        for (int i = 0; i < 3; ++i) {
            o[i] = off_[i] * f;
        }
    }

    bool active() const {
        return left_ > 0.f || std::fabs(px_) > 1e-3f || std::fabs(pz_) > 1e-3f;
    }

private:
    float fade() const {
        return dur_ > 0.f && left_ > 0.f ? left_ / dur_ : 0.f;
    }

    float shakeRoll() const {
        return roll_ * fade() * tune.shakeRollScale;
    }

    float rnd() {
        s_ ^= s_ << 13;
        s_ ^= s_ >> 17;
        s_ ^= s_ << 5;
        return float(s_ & 0xFFFF) / 32768.f - 1.f;
    }

    float px_ = 0, pz_ = 0;
    float amplitude_ = 0, freq_ = 1, dur_ = 0, left_ = 0, nextAt_ = 0, off_[3] = {0, 0, 0},
          roll_ = 0;
    uint32_t s_ = 2463534242u;
};

} // namespace camshake
