#pragma once
// First-person weapon view models (v_*.mdl). Picks the model + sequences from the weapon logic (cs::Arsenal events),
// places it with the real cs16-client offsets (viewmodel_math.h) and rasterizes it with a per-pixel z-buffer (zraster.h),
// then composites that layer over the frame. No view bobbing, tilt or idle sway.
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

namespace gw { class GpuWorld; }

// How much a muzzle flash brightens the gun at its peak (the engine adds a dlight at the eye for ~0.1 s). 0 disables it.
static constexpr float kFlashGunLight = 0.3f;
// Speed of the firing animation (the "shoot*" sequences) relative to the model's own fps: 1 = stock, lower = slower. Reload / draw / idle are not touched.
static constexpr float kFireAnimSpeed = 0.75f;
// Pistols (P228, Glock, Elite, Five-seven, USP, Deagle) use their own, faster firing-animation speed so the slide / recoil clip settles
// before the next shot. 1 = stock model speed, higher = snappier.
static constexpr float kPistolFireAnimSpeed = 1.5f;
// Muzzle-flash strength for pistols (world dlight + gun brightening), 0..1 relative to rifles. Lower = subtler, also fades out faster.
static constexpr float kPistolFlashStrength = 0.45f;

// The gun is rasterized on the CPU; above this many screen lines it is rendered smaller and upscaled (linear) to keep phones fast.
// Raise it (or set it huge) for full-resolution rendering.
static constexpr int kViewModelMaxLines = 720;

// Knife auto-inspect: the stock v_knife.mdl has no inspect sequence, so after the knife has sat idle (nothing fired, no draw / switch) for
// kKnifeInspectAfter seconds the view model is turned and rolled to show the blade for kKnifeInspectLen seconds (procedural, on top of the
// idle animation), then it settles back and the timer starts over. Any other animation cancels it at once. Set kKnifeInspectAfter <= 0 to disable.
static constexpr float kKnifeInspectAfter = 8.f, kKnifeInspectLen = 2.6f;

class ViewModel {
public:
    ~ViewModel() { unload(); }
    void init(SDL_Renderer* r, const std::string& modelDir);        // modelDir e.g. "assets/models/"
    void unload();
    bool leftHand = false;   // Options > Game > Left hand: mirror the gun to the left side of the screen (cl_righthand 0)
    float stretchX = 1.f;   // 4:3 stretched: the gun is projected on a 4:3 canvas and widened by this
    void setGpu(gw::GpuWorld* g) { gpu_ = g; }                     // draw the gun on the GPU when it is ready
    cs::Id weapon() const { return id_; }
    void setWeapon(cs::Id id);                                      // swaps model and plays the draw animation
    // Per frame, after Game::takeEvents(): anim triggers + state the sequences depend on.
    void feed(const cs::Events& ev, const cs::Arsenal& a);
    void update(float dt);
    void draw(SDL_Renderer* r, int w, int h, float pitch, float yaw, const cs::Vec3& punch, int fov,
              const float* light = nullptr);   // light: optional RGB multiplier (0..1) from the lightmap under the player
    const std::string& currentSequence() const;
    bool inspecting() const { return inspectT_ >= 0.f; }            // the knife is showing off its blade right now
    void startInspect() { if (id_ == cs::Id::Knife && cur_) { inspectT_ = 0.f; idleT_ = 0.f; } }   // also used by tests
    // Muzzle flash (GoldSrc studio events 5001/5011/5021/5031 -> R_MuzzleFlash), exposed for tests.
    bool flashActive() const { return flash_.life > 0.f; }
    float flashLevel() const { return flashLight_; }               // 1 right after a shot, fading to 0 over ~0.1 s (drives the world dlight)
    // Shell ejection: studio events queue ports (muzzle event for most guns, the bolt sound event for AWP/Scout). Call after update():
    // pops one pending port and returns its world position (eye + view angles + punch, same placement as draw()). false = none pending.
    bool takeEject(const float eye[3], float pitch, float yaw, const cs::Vec3& punch, float outPos[3]);
    // Sounds baked into the sequences (AE_SV_PLAYSOUND 1004 / AE_CL_PLAYSOUND 5004: clip in/out, bolts, pump, deploy, silencer, pin).
    // update() queues them as the animation passes their frame; the engine drains the queue and plays them.
    struct Snd { std::string name; float volume = 1.f; };
    std::vector<Snd> takeSounds() { std::vector<Snd> out; out.swap(sounds_); return out; }
private:
    std::vector<Snd> sounds_;
    void queueSound(const std::string& options);
    void queueEject(int muzzleAttach);
    struct Flash { float life = 0; bool shown = false; int attach = 0, index = 0, frame = 0; float scale = 0.5f, roll = 0; };
    struct SpriteTex { spr::Sprite spr; std::vector<SDL_Texture*> tex; };
    void loadSprites(const std::string& dir);
    void spawnFlash(int attach, int type);
    void fireEvents(float from, float to);
    void drawFlash(SDL_Renderer* r, const vm::Placement& pl, const vm::View& v);
    zr::Layer layer_;                                              // z-buffered gun, composited over the frame
    std::vector<int> ejectQueue_;                                  // attachment indices waiting for takeEject()
    SpriteTex sprites_[4]; Flash flash_; float flashLight_ = 0.f; float evFrame_ = -1.f;
    struct Entry {
        mdl::Model model; bool ok = false; bool unsil = false;
        int find(const std::string& n) const { return model.findSequence(n); }
    };
    Entry* entryFor(cs::Id id);
    bool play(std::initializer_list<std::string> names);            // first existing sequence wins
    void playIdle();
    void playDraw();
    void playFire(int clip);
    std::string sfx() const { return (cur_ && cur_->unsil && !silenced_) ? "_unsil" : ""; }
    uint32_t rnd() { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return rng_; }

    gw::GpuWorld* gpu_ = nullptr;
    SDL_Renderer* r_ = nullptr; std::string dir_;
    std::map<int, std::unique_ptr<Entry>> cache_;
    Entry* cur_ = nullptr; cs::Id id_ = cs::Id::None;
    int seq_ = -1; float frame_ = 0; bool idle_ = true, silenced_ = false, shotgunTail_ = false, leftNext_ = true;
    float idleT_ = 0.f, inspectT_ = -1.f;                         // knife auto-inspect: seconds idle / seconds into the inspect (-1 = not inspecting)
    float sinceDraw_ = 10.f; uint32_t rng_ = 0xC516C516u;
    std::vector<mdl::Mat34> bones_; mdl::MeshBuffer mesh_; std::vector<vm::STri> tris_; std::string seqName_;
};
