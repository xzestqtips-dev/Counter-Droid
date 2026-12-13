#pragma once
// Small SDL3 software mixer: WAV samples (assets/sound/<name>) -> up to kVoices voices -> one stereo float stream.
// 2D sounds (own weapon, UI) play at the volume given; 3D sounds follow GoldSrc's SND_Spatialize: gain = 1 - dist * attenuation / 1000,
// left / right = gain * (1 -/+ dot with the listener's right vector), clamped to 1. Mixing is like the engine's paint buffer: scaled, summed, hard clipped.
// Failing to open an audio device is not fatal: everything becomes a no-op.
#include <SDL3/SDL.h>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace audio {

struct Sample { std::vector<int16_t> pcm; int rate = 22050; };      // mono, signed 16 bit

class Audio {
public:
    ~Audio() { shutdown(); }
    bool init(const std::string& assetsDir);                        // assetsDir ends with '/'; sounds live in <assetsDir>sound/
    void shutdown();
    bool ok() const { return stream_ != nullptr; }

    // Options > Sound steps (0..maxStep). Music is stored for later; nothing plays on that bus yet.
    void setVolumes(int master, int fx, int music, int maxStep = 10);

    void precache(const std::vector<std::string>& names);
    void precacheDir(const std::string& subdir);                    // every .wav in assets/sound/<subdir> (e.g. "weapons/")
    // The same, spread over frames: queue a directory, then call precacheStep() every frame; it loads files for at most budgetMs. false = nothing left.
    void precacheDirLater(const std::string& subdir);
    bool precacheStep(double budgetMs);

    // name: path below assets/sound/, e.g. "weapons/ak47-1.wav" (a leading "sound/" and a missing ".wav" are tolerated).
    void play(const std::string& name, float volume = 1.f, float pitch = 1.f);
    void setListener(const float pos[3], float yaw);                // degrees, GoldSrc yaw
    void play3d(const std::string& name, const float pos[3], float volume = 1.f, float attenuation = 0.8f, float pitch = 1.f);
    void stopAll();

private:
    static constexpr int kVoices = 32, kChunk = 512;
    std::vector<std::string> pending_;                              // precacheDirLater() queue (names below assets/sound/)
    struct Voice { std::shared_ptr<const Sample> s; double pos = 0, step = 1; float gl = 1, gr = 1; bool active = false; uint64_t serial = 0; };
    static void SDLCALL callback(void* ud, SDL_AudioStream* st, int additional, int total);
    void mix(SDL_AudioStream* st, int bytes);
    std::shared_ptr<const Sample> load(const std::string& name);
    void start(const std::shared_ptr<const Sample>& s, float gl, float gr, float pitch);
    static std::string normalise(const std::string& name);

    SDL_AudioStream* stream_ = nullptr;
    SDL_Mutex* lock_ = nullptr;
    int deviceRate_ = 44100;
    std::string dir_;
    std::unordered_map<std::string, std::shared_ptr<const Sample>> cache_;   // game thread only; a null entry = failed load (logged once)
    Voice voices_[kVoices];
    uint64_t serial_ = 0;
    std::atomic<float> gain_{0.8f};
    int volMusic_ = 6;
    float lpos_[3] = {0, 0, 0}, lyaw_ = 0;
};

}  // namespace audio
