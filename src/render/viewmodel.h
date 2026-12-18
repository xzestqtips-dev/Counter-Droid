#pragma once
// Based on code from ReGameDLL_CS / cs16-client (Valve, GPL licensed).

#include <SDL3/SDL.h>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "game/weapons.h"
#include "render/mdl.h"
#include "render/sprite.h"
#include "render/viewmodel_math.h"
#include "render/zlayer.h"

namespace gw {
class GpuWorld;
}

static constexpr float kFlashGunLight = 0.3f;
// cs16-client V_CalcViewModelLag: base catch-up speed, and the cl_weaponlag gap above which it
// speeds up (Source's g_fMaxViewModelLag).
static constexpr float kWeaponLagSpeed = 5.f, kWeaponLagMax = 1.5f;

static constexpr float kFireAnimSpeed = 0.75f;

static constexpr float kPistolFireAnimSpeed = 1.5f;

static constexpr float kPistolFlashStrength = 0.45f;

static constexpr int kViewModelMaxLines = 720;

static constexpr float kKnifeInspectAfter = 8.f, kKnifeInspectLen = 2.6f;

class ViewModel {
public:
    ~ViewModel() { unload(); }

    void init(SDL_Renderer* r, const std::string& modelDir);
    void unload();
    bool leftHand = false;
    bool weaponLag = true; // CS 1.6 cl_weaponlag: gun trails behind the aim while turning
    float stretchX = 1.f;

    void setGpu(gw::GpuWorld* g) { gpu_ = g; }

    cs::Id weapon() const { return id_; }
    void showC4(); // planting; setWeapon() puts the gun back
    bool showingC4() const { return c4_; }

    void setWeapon(cs::Id id);

    void feed(const cs::Events& ev, const cs::Arsenal& a);
    void update(float dt);
    void draw(SDL_Renderer* r, int w, int h, float pitch, float yaw, const cs::Vec3& punch, int fov,
              const float* light = nullptr);
    const std::string& currentSequence() const;

    bool inspecting() const { return inspectT_ >= 0.f; }

    void startInspect() {
        if (id_ == cs::Id::Knife && cur_) {
            if (ownInspect()) {
                play({"inspect"});
            }
            inspectT_ = 0.f;
            idleT_ = 0.f;
        }
    }

    bool flashActive() const { return flash_.life > 0.f; }

    float flashLevel() const { return flashLight_; }

    bool takeEject(const float eye[3], float pitch, float yaw, const cs::Vec3& punch,
                   float outPos[3]);

    struct Snd {
        std::string name;
        float volume = 1.f;
    };

    std::vector<Snd> takeSounds() {
        std::vector<Snd> out;
        out.swap(sounds_);
        return out;
    }

private:
    std::vector<Snd> sounds_;
    void queueSound(const std::string& options);
    void queueEject(int muzzleAttach);

    struct Flash {
        float life = 0;
        bool shown = false;
        int attach = 0, index = 0, frame = 0;
        float scale = 0.5f, roll = 0;
    };

    struct SpriteTex {
        spr::Sprite spr;
        std::vector<SDL_Texture*> tex;
    };

    void loadSprites(const std::string& dir);
    void spawnFlash(int attach, int type);
    void fireEvents(float from, float to);
    void drawFlash(SDL_Renderer* r, const vm::Placement& pl, const vm::View& v);
    zr::Layer layer_;
    std::vector<int> ejectQueue_;
    SpriteTex sprites_[4];
    Flash flash_;
    float flashLight_ = 0.f;
    float evFrame_ = -1.f;

    struct Entry {
        mdl::Model model;
        bool ok = false;
        bool unsil = false;

        int find(const std::string& n) const { return model.findSequence(n); }
    };

    Entry* entryFor(cs::Id id);
    bool play(std::initializer_list<std::string> names);

    // Models with their own inspect animation are never tilted by the game.
    bool ownInspect() const { return cur_ && cur_->find("inspect") >= 0; }

    void playIdle();
    void playDraw();
    void playFire(int clip);

    std::string sfx() const { return (cur_ && cur_->unsil && !silenced_) ? "_unsil" : ""; }

    uint32_t rnd() {
        rng_ ^= rng_ << 13;
        rng_ ^= rng_ >> 17;
        rng_ ^= rng_ << 5;
        return rng_;
    }

    gw::GpuWorld* gpu_ = nullptr;
    SDL_Renderer* r_ = nullptr;
    std::string dir_;
    std::map<int, std::unique_ptr<Entry>> cache_;
    Entry* cur_ = nullptr;
    cs::Id id_ = cs::Id::None;
    bool c4_ = false;
    int seq_ = -1;
    float frame_ = 0;
    bool idle_ = true, silenced_ = false, shotgunTail_ = false, leftNext_ = true;
    float idleT_ = 0.f, inspectT_ = -1.f;
    float sinceDraw_ = 10.f;
    float lagFacing_[3] = {1.f, 0.f, 0.f}, lagOff_[3] = {0.f, 0.f, 0.f};
    bool lagInit_ = false;
    uint64_t lagTick_ = 0;
    uint32_t rng_ = 0xC516C516u;
    std::vector<mdl::Mat34> bones_;
    mdl::MeshBuffer mesh_;
    std::vector<vm::STri> tris_;
    std::string seqName_;
};
