#pragma once
// Snapshot interpolation for remote players. Every received state is stored with its arrival time; the game draws the other player
// a short, fixed time in the past (kDelay) and blends between the two states around that moment, so 20 Hz updates look continuous.
// If the newest state is older than the render time (packet loss), it extrapolates with the reported velocity for a short while, then holds.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace netinterp {
constexpr double kDelay = 0.10;          // seconds behind the newest data that remote players are drawn (the starting value; Buffer::delay() adapts it)
constexpr double kMinDelay = 0.04, kMaxDelay = 0.25;   // limits of the adaptive delay: about two or three 60 Hz updates .. a bad Wi-Fi / internet link
constexpr double kMaxExtrap = 0.12;      // seconds of velocity extrapolation when the newest state is late
constexpr float kTeleport = 200.f;       // a jump larger than this between two states is a respawn / teleport: no blending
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
    void clear() { s_.clear(); haveOff_ = false; jit_ = 0.02; }
    // How far behind the newest data to draw this player: two update intervals plus a margin that follows how unevenly his packets arrive
    // (a steady LAN link stays near kMinDelay, a jittery one backs off so there are always two states to blend between).
    double delay() const { return std::min(std::max(0.025 + 3.0 * jit_, kMinDelay), kMaxDelay); }
    // Preferred: `senderSec` = the sender's own clock when he sent it, `arrivalSec` = our clock when it came in. The sender's clock gives evenly
    // spaced times (network jitter does not wobble the motion); the offset between the two clocks follows the fastest recent delivery.
    void pushStamped(double senderSec, double arrivalSec, Sample s) {
        const double d = arrivalSec - senderSec;
        if (!haveOff_ || d < off_) { off_ = d; haveOff_ = true; } else off_ += (d - off_) * 0.01;
        { const double dev = std::fabs(d - off_); jit_ += (std::min(dev, 0.5) - jit_) * 0.05; }   // mean deviation of the delivery time from the fastest recent one
        s.t = senderSec + off_;
        push(s);
    }
    size_t size() const { return s_.size(); }
    void push(const Sample& s) {
        if (!s_.empty() && !(s.t > s_.back().t)) return;     // out of order / duplicate time: ignore
        s_.push_back(s);
        if (s_.size() > kKeep) s_.erase(s_.begin(), s_.begin() + (s_.size() - kKeep));
    }
    // State to show at time `rt` (same clock as Sample::t). false = no data yet.
    bool sample(double rt, Sample& out) const {
        if (s_.empty()) return false;
        if (rt <= s_.front().t) { out = s_.front(); return true; }
        if (rt >= s_.back().t) {
            out = s_.back();
            const double dt = std::fmin(rt - s_.back().t, kMaxExtrap);
            for (int i = 0; i < 3; ++i) {
                if (i == 2 && (out.flags & 2)) continue;                              // standing on the floor (State::kGround): do not sink him by extrapolating a stale vertical speed
                out.o[i] += float(out.v[i] * dt);
            }
            return true;
        }
        size_t i = 0; while (i + 2 < s_.size() && s_[i + 1].t <= rt) ++i;
        const Sample &a = s_[i], &b = s_[i + 1];
        const double span = b.t - a.t;
        const float k = span > 1e-4 ? float((rt - a.t) / span) : 1.f;
        out = a;
        const float dx = b.o[0] - a.o[0], dy = b.o[1] - a.o[1], dz = b.o[2] - a.o[2];
        if (dx * dx + dy * dy + dz * dz > kTeleport * kTeleport) return true;   // keep `a` until the jump is behind us
        for (int j = 0; j < 3; ++j) { out.o[j] = a.o[j] + (b.o[j] - a.o[j]) * k; out.v[j] = a.v[j] + (b.v[j] - a.v[j]) * k; }
        float dyaw = std::fmod(b.yaw - a.yaw, 360.f); if (dyaw > 180.f) dyaw -= 360.f; if (dyaw < -180.f) dyaw += 360.f;
        out.yaw = a.yaw + dyaw * k;
        out.pitch = a.pitch + (b.pitch - a.pitch) * k;
        return true;                                                              // flags / weapon: those of `a` (the state already reached)
    }
private:
    std::vector<Sample> s_; double off_ = 0, jit_ = 0.02; bool haveOff_ = false;
};
}  // namespace netinterp
