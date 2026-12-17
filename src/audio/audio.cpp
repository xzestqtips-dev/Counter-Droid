#include "audio/audio.h"
#include "platform/gamefs.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace audio {

std::string Audio::normalise(const std::string& in) {
    std::string n = in;
    if (n.rfind("sound/", 0) == 0) {
        n.erase(0, 6);
    }
    if (n.size() < 4 || n.compare(n.size() - 4, 4, ".wav") != 0) {
        n += ".wav";
    }
    return n;
}

bool Audio::init(const std::string& assetsDir) {
    shutdown();
    dir_ = assetsDir + "sound/";
    if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        SDL_Log("audio: no audio subsystem: %s", SDL_GetError());
        return false;
    }
    lock_ = SDL_CreateMutex();
    SDL_AudioSpec spec{};
    spec.format = SDL_AUDIO_F32;
    spec.channels = 2;
    spec.freq = deviceRate_;
    stream_ =
        SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &Audio::callback, this);
    if (!stream_) {
        SDL_Log("audio: cannot open playback device: %s", SDL_GetError());
        if (lock_) {
            SDL_DestroyMutex(lock_);
        }
        lock_ = nullptr;
        return false;
    }
    SDL_ResumeAudioStreamDevice(stream_);
    return true;
}

void Audio::shutdown() {
    if (stream_) {
        SDL_DestroyAudioStream(stream_);
        stream_ = nullptr;
    }
    if (lock_) {
        SDL_DestroyMutex(lock_);
        lock_ = nullptr;
    }
    for (Voice& v : voices_) {
        v.s.reset();
        v.active = false;
    }
    cache_.clear();
}

void Audio::setVolumes(int master, int fx, int music, int maxStep) {
    const float m = std::clamp(master, 0, maxStep) / float(maxStep),
                f = std::clamp(fx, 0, maxStep) / float(maxStep);
    gain_.store(m * f);
    volMusic_ = music;
}

std::shared_ptr<const Sample> Audio::load(const std::string& raw) {
    const std::string name = normalise(raw);
    auto it = cache_.find(name);
    if (it != cache_.end()) {
        return it->second;
    }
    std::shared_ptr<const Sample> out;
    size_t n = 0;
    void* data = gfs::load((dir_ + name).c_str(), &n);
    if (data) {
        SDL_IOStream* io = SDL_IOFromConstMem(data, n);
        SDL_AudioSpec spec{};
        Uint8* buf = nullptr;
        Uint32 len = 0;
        if (io && SDL_LoadWAV_IO(io, true, &spec, &buf, &len)) {
            SDL_AudioSpec dst{};
            dst.format = SDL_AUDIO_S16;
            dst.channels = 1;
            dst.freq = spec.freq;
            Uint8* conv = nullptr;
            int convLen = 0;
            if (SDL_ConvertAudioSamples(&spec, buf, int(len), &dst, &conv, &convLen) && conv) {
                auto s = std::make_shared<Sample>();
                s->rate = spec.freq > 0 ? spec.freq : 22050;
                s->pcm.resize(size_t(convLen) / sizeof(int16_t));
                std::memcpy(s->pcm.data(), conv, s->pcm.size() * sizeof(int16_t));
                SDL_free(conv);
                if (!s->pcm.empty()) {
                    out = std::move(s);
                }
            }
            SDL_free(buf);
        }
        SDL_free(data);
    }
    if (!out) {
        SDL_Log("audio: cannot load sound/%s", name.c_str());
    }
    cache_[name] = out;
    return out;
}

void Audio::precache(const std::vector<std::string>& names) {
    if (!ok()) {
        return;
    }
    for (const std::string& n : names) {
        load(n);
    }
}

static SDL_EnumerationResult SDLCALL collectWav(void* ud, const char*, const char* fname) {
    const std::string f = fname;
    if (f.size() > 4 && f.compare(f.size() - 4, 4, ".wav") == 0) {
        static_cast<std::vector<std::string>*>(ud)->push_back(f);
    }
    return SDL_ENUM_CONTINUE;
}

void Audio::precacheDir(const std::string& subdir) {
    if (!ok()) {
        return;
    }
    std::vector<std::string> files;
    SDL_EnumerateDirectory((dir_ + subdir).c_str(), collectWav, &files);
    for (const std::string& f : files) {
        load(subdir + f);
    }
}

void Audio::precacheDirLater(const std::string& subdir) {
    if (!ok()) {
        return;
    }
    std::vector<std::string> files;
    SDL_EnumerateDirectory((dir_ + subdir).c_str(), collectWav, &files);
    for (auto it = files.rbegin(); it != files.rend(); ++it) {
        pending_.push_back(subdir + *it);
    }
}

bool Audio::precacheStep(double budgetMs) {
    if (pending_.empty()) {
        return false;
    }
    const Uint64 t0 = SDL_GetTicksNS();
    while (!pending_.empty() && double(SDL_GetTicksNS() - t0) < budgetMs * 1e6) {
        const std::string n = pending_.back();
        pending_.pop_back();
        load(n);
    }
    return !pending_.empty();
}

void Audio::start(const std::shared_ptr<const Sample>& s, float gl, float gr, float pitch) {
    if (!s || !lock_) {
        return;
    }
    SDL_LockMutex(lock_);
    Voice* v = nullptr;
    for (Voice& c : voices_) {
        if (!c.active) {
            v = &c;
            break;
        }
    }
    if (!v) {
        double best = -1;
        for (Voice& c : voices_) {
            const double f = c.pos / std::max<size_t>(1, c.s->pcm.size());
            if (f > best) {
                best = f;
                v = &c;
            }
        }
    }
    v->s = s;
    v->pos = 0;
    v->step = double(s->rate) / deviceRate_ * std::clamp(pitch, 0.25f, 4.f);
    v->gl = gl;
    v->gr = gr;
    v->serial = ++serial_;
    v->active = true;
    SDL_UnlockMutex(lock_);
}

void Audio::play(const std::string& name, float volume, float pitch) {
    if (!ok() || gain_.load() <= 0.f) {
        return;
    }
    const float g = std::clamp(volume, 0.f, 1.f);
    start(load(name), g, g, pitch);
}

void Audio::setListener(const float pos[3], float yaw) {
    lpos_[0] = pos[0];
    lpos_[1] = pos[1];
    lpos_[2] = pos[2];
    lyaw_ = yaw;
}

void Audio::play3d(const std::string& name, const float pos[3], float volume, float attenuation,
                   float pitch) {
    if (!ok() || gain_.load() <= 0.f) {
        return;
    }
    const float dx = pos[0] - lpos_[0], dy = pos[1] - lpos_[1], dz = pos[2] - lpos_[2];
    const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
    const float g = std::clamp(volume, 0.f, 1.f) * (1.f - dist * attenuation / 1000.f);
    if (g <= 0.f) {
        return;
    }
    const float yr = lyaw_ * 3.14159265f / 180.f;
    const float rx = std::sin(yr), ry = -std::cos(yr);
    const float flat = std::sqrt(dx * dx + dy * dy);
    const float pan = flat > 1.f ? (dx * rx + dy * ry) / flat : 0.f;
    start(load(name), std::min(1.f, g * (1.f - pan)), std::min(1.f, g * (1.f + pan)), pitch);
}

void Audio::stopAll() {
    if (!lock_) {
        return;
    }
    SDL_LockMutex(lock_);
    for (Voice& v : voices_) {
        v.active = false;
        v.s.reset();
    }
    SDL_UnlockMutex(lock_);
}

void SDLCALL Audio::callback(void* ud, SDL_AudioStream* st, int additional, int) {
    if (additional > 0) {
        static_cast<Audio*>(ud)->mix(st, additional);
    }
}

void Audio::mix(SDL_AudioStream* st, int bytes) {
    int frames = bytes / int(2 * sizeof(float));
    const float master = gain_.load() / 32768.f;
    float buf[kChunk * 2];
    while (frames > 0) {
        const int n = std::min(frames, kChunk);
        std::memset(buf, 0, sizeof(float) * size_t(n) * 2);
        SDL_LockMutex(lock_);
        for (Voice& v : voices_) {
            if (!v.active) {
                continue;
            }
            const int16_t* p = v.s->pcm.data();
            const double size = double(v.s->pcm.size());
            for (int i = 0; i < n; ++i) {
                if (v.pos >= size - 1) {
                    v.active = false;
                    v.s.reset();
                    break;
                }
                const int k = int(v.pos);
                const float f = float(v.pos - k);
                const float x = (float(p[k]) + (float(p[k + 1]) - float(p[k])) * f) * master;
                buf[i * 2] += x * v.gl;
                buf[i * 2 + 1] += x * v.gr;
                v.pos += v.step;
            }
        }
        SDL_UnlockMutex(lock_);
        for (int i = 0; i < n * 2; ++i) {
            buf[i] = std::clamp(buf[i], -1.f, 1.f);
        }
        SDL_PutAudioStreamData(st, buf, n * int(2 * sizeof(float)));
        frames -= n;
    }
}

} // namespace audio
