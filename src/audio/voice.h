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

    ~Voice() { shutdown(); }

    bool micOn() const { return on_; }
    bool selfTalking() const { return SDL_GetTicks() < selfUntil_; }
    bool talking(int id) const {
        auto it = peers_.find(id);
        return it != peers_.end() && SDL_GetTicks() < it->second.until;
    }

    void toggle() {
        on_ = !on_;
        if (!on_) {
            closeMic();
            return;
        }
#ifdef __ANDROID__
        perm_ = 0;
        if (!SDL_RequestAndroidPermission("android.permission.RECORD_AUDIO", &Voice::granted, this))
            on_ = false;
#else
        perm_ = 1;
#endif
    }

    // Returns one encoded frame to send, or an empty string.
    std::string capture() {
        if (!on_ || perm_ == 0)
            return {};
        if (perm_ < 0 || (!mic_ && !openMic())) {
            on_ = false;
            return {};
        }
        short pcm[kFrame];
        if (SDL_GetAudioStreamAvailable(mic_) < int(sizeof pcm) ||
            SDL_GetAudioStreamData(mic_, pcm, sizeof pcm) != int(sizeof pcm))
            return {};
        int peak = 0;
        for (short s : pcm)
            peak = std::max(peak, std::abs(int(s)));
        if (peak > 900) // noise gate, with a short tail so words are not clipped
            selfUntil_ = SDL_GetTicks() + 350;
        if (!selfTalking())
            return {};
        std::string out(kFrame, '\0');
        for (int i = 0; i < kFrame; ++i)
            out[i] = char(encode(pcm[i]));
        return out;
    }

    void play(int id, const std::string& data, float dist, float master) {
        const float g = std::clamp((kFar - dist) / (kFar - kNear), 0.f, 1.f);
        if (g <= 0.f || data.size() != size_t(kFrame))
            return;
        Peer& p = peers_[id];
        if (!p.out) {
            const SDL_AudioSpec spec{SDL_AUDIO_S16, 1, kRate};
            p.out = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr,
                                              nullptr);
            if (!p.out)
                return;
            SDL_ResumeAudioStreamDevice(p.out);
        }
        short pcm[kFrame];
        for (int i = 0; i < kFrame; ++i)
            pcm[i] = decode((unsigned char)data[i]);
        if (SDL_GetAudioStreamQueued(p.out) > kRate * 2 * 3 / 10) // drop backlog over 300 ms
            SDL_ClearAudioStream(p.out);
        SDL_SetAudioStreamGain(p.out, g * master);
        SDL_PutAudioStreamData(p.out, pcm, sizeof pcm);
        p.until = SDL_GetTicks() + 300;
    }

    void shutdown() {
        on_ = false;
        closeMic();
        for (auto& kv : peers_)
            if (kv.second.out)
                SDL_DestroyAudioStream(kv.second.out);
        peers_.clear();
    }

private:
    struct Peer {
        SDL_AudioStream* out = nullptr;
        Uint64 until = 0;
    };
    SDL_AudioStream* mic_ = nullptr;
    std::map<int, Peer> peers_;
    bool on_ = false;
    std::atomic<int> perm_{0};
    Uint64 selfUntil_ = 0;

    static void SDLCALL granted(void* ud, const char*, bool ok) {
        static_cast<Voice*>(ud)->perm_ = ok ? 1 : -1;
    }
    bool openMic() {
        const SDL_AudioSpec spec{SDL_AUDIO_S16, 1, kRate};
        mic_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_RECORDING, &spec, nullptr,
                                         nullptr);
        if (!mic_) {
            SDL_Log("voice: no microphone: %s", SDL_GetError());
            return false;
        }
        SDL_ResumeAudioStreamDevice(mic_);
        return true;
    }
    void closeMic() {
        if (mic_)
            SDL_DestroyAudioStream(mic_);
        mic_ = nullptr;
        selfUntil_ = 0;
    }
    static unsigned char encode(short s) {
        int v = s;
        const int sign = v < 0 ? 0x80 : 0;
        v = std::min(std::abs(v), 32635) + 132;
        int e = 7;
        for (int m = 0x4000; !(v & m) && e > 0; m >>= 1)
            --e;
        return (unsigned char)~(sign | (e << 4) | ((v >> (e + 3)) & 15));
    }
    static short decode(unsigned char u) {
        u = (unsigned char)~u;
        const int v = ((((u & 15) << 3) + 132) << ((u >> 4) & 7)) - 132;
        return short((u & 0x80) ? -v : v);
    }
};

}
