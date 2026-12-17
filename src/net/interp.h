#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace netinterp {
constexpr double kDelay = 0.10;
constexpr double kMinDelay = 0.04, kMaxDelay = 0.25;
constexpr double kMaxExtrap = 0.12;
constexpr float kTeleport = 200.f;
constexpr size_t kKeep = 24;

struct Sample {
    double t = 0;
    float o[3] = {0, 0, 0}, v[3] = {0, 0, 0};
    float yaw = 0, pitch = 0;
    unsigned char flags = 0;
    char weapon[15] = {0};
    unsigned char health = 100, armor = 0, clip = 0, reserve = 0, fov = 90;
};

class Buffer {
public:
    void clear() {
        s_.clear();
        haveOff_ = false;
        jit_ = 0.02;
    }

    double delay() const {
        return std::min(std::max(0.025 + 3.0 * jit_, kMinDelay), kMaxDelay);
    }

    void pushStamped(double senderSec, double arrivalSec, Sample s) {
        const double d = arrivalSec - senderSec;
        if (!haveOff_ || d < off_) {
            off_ = d;
            haveOff_ = true;
        } else {
            off_ += (d - off_) * 0.01;
        }
        {
            const double dev = std::fabs(d - off_);
            jit_ += (std::min(dev, 0.5) - jit_) * 0.05;
        }
        s.t = senderSec + off_;
        push(s);
    }

    size_t size() const {
        return s_.size();
    }

    void push(const Sample &s) {
        if (!s_.empty() && !(s.t > s_.back().t)) {
            return;
        }
        s_.push_back(s);
        if (s_.size() > kKeep) {
            s_.erase(s_.begin(), s_.begin() + (s_.size() - kKeep));
        }
    }

    bool sample(double rt, Sample &out) const {
        if (s_.empty()) {
            return false;
        }
        if (rt <= s_.front().t) {
            out = s_.front();
            return true;
        }
        if (rt >= s_.back().t) {
            out = s_.back();
            const double dt = std::fmin(rt - s_.back().t, kMaxExtrap);
            for (int i = 0; i < 3; ++i) {
                if (i == 2 && (out.flags & 2)) {
                    continue;
                }
                out.o[i] += float(out.v[i] * dt);
            }
            return true;
        }
        size_t i = 0;
        while (i + 2 < s_.size() && s_[i + 1].t <= rt) {
            ++i;
        }
        const Sample &a = s_[i], &b = s_[i + 1];
        const double span = b.t - a.t;
        const float k = span > 1e-4 ? float((rt - a.t) / span) : 1.f;
        out = a;
        const float dx = b.o[0] - a.o[0], dy = b.o[1] - a.o[1], dz = b.o[2] - a.o[2];
        if (dx * dx + dy * dy + dz * dz > kTeleport * kTeleport) {
            return true;
        }
        for (int j = 0; j < 3; ++j) {
            out.o[j] = a.o[j] + (b.o[j] - a.o[j]) * k;
            out.v[j] = a.v[j] + (b.v[j] - a.v[j]) * k;
        }
        float dyaw = std::fmod(b.yaw - a.yaw, 360.f);
        if (dyaw > 180.f) {
            dyaw -= 360.f;
        }
        if (dyaw < -180.f) {
            dyaw += 360.f;
        }
        out.yaw = a.yaw + dyaw * k;
        out.pitch = a.pitch + (b.pitch - a.pitch) * k;
        return true;
    }

private:
    std::vector<Sample> s_;
    double off_ = 0, jit_ = 0.02;
    bool haveOff_ = false;
};
} // namespace netinterp
