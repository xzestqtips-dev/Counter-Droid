#pragma once
// Proximity voice chat: 8 kHz mono mu-law in 20 ms frames.
#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
#include <string>

namespace audio {

class Voice {
public:
    static constexpr int kRate = 8000, kFrame = 160;
    static constexpr float kNear = 200.f, kFar = 1500.f; // full volume / silent, map units

    ~Voice() {
        shutdown();
    }

    enum Mode { kToggle = 0, kPushToTalk = 1 };

    // gate: open-mic noise gate (peak, 16-bit); gain: multiplier on what is sent.
    void configure(int mode, int gate, float gain) {
        mode_ = mode == kPushToTalk ? kPushToTalk : kToggle;
        gate_ = gate;
        gain_ = gain;
        if (mode_ != kPushToTalk) {
            hold_ = false;
        }
    }

    void setEnabled(bool on) {
        enabled_ = on;
        if (!on) {
            latched_ = hold_ = false;
            graceUntil_ = 0;
        }
    }

    bool micOn() const {
        return enabled_ && (latched_ || hold_);
    }

    bool selfTalking() const {
        return SDL_GetTicks() < selfUntil_;
    }

    bool talking(int id) const {
        auto it = peers_.find(id);
        return it != peers_.end() && SDL_GetTicks() < it->second.until;
    }

    bool anyTalking() const {
        const Uint64 now = SDL_GetTicks();
        for (const auto &kv : peers_) {
            if (now < kv.second.until) {
                return true;
            }
        }
        return false;
    }

    // The touch "voicerecord" command: latch the mic on or off.
    void toggle() {
        if (!enabled_) {
            return;
        }
        latched_ = !latched_;
        if (latched_) {
            requestMic();
        } else {
            closeIfIdle();
        }
    }

    // Call every frame with the state of the voice key.
    void key(bool down) {
        if (enabled_) {
            if (mode_ == kPushToTalk) {
                if (down && !keyDown_) {
                    hold_ = true;
                    requestMic();
                } else if (!down && keyDown_ && hold_) {
                    hold_ = false;
                    graceUntil_ = SDL_GetTicks() + 1500; // mic stays open a moment after release
                }
            } else if (down && !keyDown_) {
                toggle();
            }
        }
        keyDown_ = down;
    }

    // "Test microphone": keeps the mic open and measures its level, sending nothing.
    void setTest(bool on) {
        testing_ = on;
        level_ = 0.f;
        if (on) {
            requestMic();
        } else {
            closeIfIdle();
        }
    }

    bool testing() const {
        return testing_;
    }

    float testLevel() const {
        return level_;
    }

    // Returns one encoded frame to send, or an empty string.
    std::string capture() {
        const Uint64 now = SDL_GetTicks();
        const bool sending = enabled_ && (latched_ || hold_);
        if (!sending && !testing_ && now >= graceUntil_) {
            closeMic();
            return {};
        }
        if (perm_ == 0) {
            return {};
        }
        if (perm_ < 0 || (!mic_ && !openMic())) {
            latched_ = hold_ = testing_ = false;
            return {};
        }
        short pcm[kFrame];
        if (SDL_GetAudioStreamAvailable(mic_) < int(sizeof pcm) ||
            SDL_GetAudioStreamData(mic_, pcm, sizeof pcm) != int(sizeof pcm)) {
            return {};
        }
        int peak = 0;
        for (short &s : pcm) {
            s = short(std::clamp(int(float(s) * gain_), -32768, 32767));
            peak = std::max(peak, std::abs(int(s)));
        }
        level_ = std::max(std::min(1.f, float(peak) / 16000.f), level_ * 0.8f);
        if (!sending) { // test or grace period after letting go: drain, send nothing
            return {};
        }
        if (hold_ || peak > gate_) { // push-to-talk sends everything; open mic uses the gate
            selfUntil_ = now + 350;  // short tail so words are not clipped
        }
        if (!selfTalking()) {
            return {};
        }
        std::string out(kFrame, '\0');
        for (int i = 0; i < kFrame; ++i) {
            out[i] = char(encode(pcm[i]));
        }
        return out;
    }

    void play(int id, const std::string &data, float dist, float master) {
        const float g = std::clamp((kFar - dist) / (kFar - kNear), 0.f, 1.f);
        if (g <= 0.f || data.size() != size_t(kFrame)) {
            return;
        }
        Peer &p = peers_[id];
        if (!p.out) {
            const SDL_AudioSpec spec{SDL_AUDIO_S16, 1, kRate};
            p.out = SDL_OpenAudioDeviceStream(
                SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
            if (!p.out) {
                return;
            }
            SDL_ResumeAudioStreamDevice(p.out);
        }
        short pcm[kFrame];
        for (int i = 0; i < kFrame; ++i) {
            pcm[i] = decode((unsigned char)data[i]);
        }
        if (SDL_GetAudioStreamQueued(p.out) > kRate * 2 * 3 / 10) { // drop backlog over 300 ms
            SDL_ClearAudioStream(p.out);
        }
        SDL_SetAudioStreamGain(p.out, g * master);
        SDL_PutAudioStreamData(p.out, pcm, sizeof pcm);
        p.until = SDL_GetTicks() + 300;
    }

    void shutdown() {
        latched_ = hold_ = testing_ = false;
        closeMic();
        for (auto &kv : peers_) {
            if (kv.second.out) {
                SDL_DestroyAudioStream(kv.second.out);
            }
        }
        peers_.clear();
    }

private:
    struct Peer {
        SDL_AudioStream *out = nullptr;
        Uint64 until = 0;
    };

    SDL_AudioStream *mic_ = nullptr;
    std::map<int, Peer> peers_;
    int mode_ = kToggle, gate_ = 775;
    float gain_ = 1.f, level_ = 0.f;
    bool enabled_ = true, latched_ = false, hold_ = false, keyDown_ = false, testing_ = false;
    std::atomic<int> perm_{0};
    Uint64 selfUntil_ = 0, graceUntil_ = 0;

    void requestMic() {
#ifdef __ANDROID__
        if (perm_ == 1) {
            return;
        }
        perm_ = 0;
        if (!SDL_RequestAndroidPermission(
                "android.permission.RECORD_AUDIO", &Voice::granted, this)) {
            perm_ = -1;
        }
#else
        perm_ = 1;
#endif
    }

    void closeIfIdle() {
        if (!latched_ && !hold_ && !testing_ && SDL_GetTicks() >= graceUntil_) {
            closeMic();
        }
    }

    static void SDLCALL granted(void *ud, const char *, bool ok) {
        static_cast<Voice *>(ud)->perm_ = ok ? 1 : -1;
    }

    bool openMic() {
        const SDL_AudioSpec spec{SDL_AUDIO_S16, 1, kRate};
        mic_ =
            SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_RECORDING, &spec, nullptr, nullptr);
        if (!mic_) {
            SDL_Log("voice: no microphone: %s", SDL_GetError());
            return false;
        }
        SDL_ResumeAudioStreamDevice(mic_);
        return true;
    }

    void closeMic() {
        if (mic_) {
            SDL_DestroyAudioStream(mic_);
        }
        mic_ = nullptr;
        selfUntil_ = 0;
        level_ = 0.f;
    }

    static unsigned char encode(short s) {
        int v = s;
        const int sign = v < 0 ? 0x80 : 0;
        v = std::min(std::abs(v), 32635) + 132;
        int e = 7;
        for (int m = 0x4000; !(v & m) && e > 0; m >>= 1) {
            --e;
        }
        return (unsigned char)~(sign | (e << 4) | ((v >> (e + 3)) & 15));
    }

    static short decode(unsigned char u) {
        u = (unsigned char)~u;
        const int v = ((((u & 15) << 3) + 132) << ((u >> 4) & 7)) - 132;
        return short((u & 0x80) ? -v : v);
    }
};

} // namespace audio
