#pragma once
// Third-person player models. One shared animator (an Action -> sequence names) drives every model, so all players
// animate identically. Drawn into the world framebuffer with its depth buffer. No SDL dependency.
#include <deque>
#include <map>
#include <string>
#include <vector>
#include "render/mdl.h"
#include "render/world_raster.h"
#include "render/gpu_world.h"

namespace pv {
enum class Action { Idle, Walk, Run, Crouch, CrouchRun, Shoot, Reload,
                    Jump, Flinch, Death, CrouchDeath, Count };   // Flinch is a one-shot upper-body overlay, the deaths hold their last frame
// pos = hull centre, like a player origin. action / time / variant are this actor's own animation state (see PlayerView::drive).
struct Actor { float pos[3]; float yaw; int model; Action action = Action::Idle; float time = 0; int variant = 0;
               std::string weapon; float pitch = 0; };   // pitch: where he looks, degrees, positive = down   // weapon: "" = the shared one (setWeapon), else this actor holds assets/models/p_<weapon>.mdl (bots)

class PlayerView {
public:
    static constexpr int kModels = 8;                    // 0..3 T, 4..7 CT
    int load(const std::string& playerDir, const mdl::FileReader& rd);   // returns models loaded
    bool setWeapon(const std::string& name);             // "ak47", ...: every actor holds assets/models/p_<name>.mdl
    int matchedBones() const { return matched_; }        // weapon bones that followed the player skeleton last frame
    // Debug override: every actor plays this action until clearForced() (F7 cycles through them).
    void setAction(Action a) { forced_ = true; forcedAction_ = a; }
    void clearForced() { forced_ = false; }
    bool forced() const { return forced_; }
    Action action() const { return forcedAction_; }
    // Advance one actor's clock and pick its action: dead -> a death (variant rotates 1..3), hurt -> flinch (lets it finish),
    // otherwise Idle (stand-ins do not move yet). Call once per frame per actor.
    void drive(Actor& a, bool alive, bool hurt, float dt);
    // Switch an actor to an action directly (restarts its clock). Use for jump / walk / run once something moves them.
    void play(Actor& a, Action act);
    int render(const map::Map* m, const std::vector<Actor>& actors, const wr::Camera& cam, wr::Framebuffer& fb);  // actors drawn
    // GPU path: same culling, posing and skinning on the CPU, but instead of rasterising, appends one MeshItem per
    // body / held weapon for gw::GpuWorld. aspect = viewport width / height. Returns actors emitted.
    int collect(const map::Map* m, const std::vector<Actor>& actors, const wr::Camera& cam, float aspect, std::vector<gw::MeshItem>& out);
    // Skeleton of `ref` (e.g. the hitbox model) in the exact pose this actor is drawn in (same action, sequences and frames as render / collect).
    // false when the actor's action has no sequence on `ref`.
    bool poseReference(const mdl::Model& ref, const Actor& a, std::vector<mdl::Mat34>& out) const;
private:
    mdl::Model models_[kModels];
    bool ok_[kModels] = {};
    bool forced_ = false;
    Action forcedAction_ = Action::Idle;
    mdl::Model weapon_;
    // Held weapons of individual actors (bots): loaded on first use, kept for the session.
    struct WeaponSlot { mdl::Model m; std::string ext; bool ok = false; };
    std::map<std::string, WeaponSlot> slots_;
    WeaponSlot* slotFor(const std::string& name);
    std::string weaponName_, ext_ = "rifle", modelDir_;
    mdl::FileReader rd_;
    bool hasWeapon_ = false;
    int matched_ = 0;
    // Actors showing the same pose (same model, sequences and frames) share one skinned mesh within a frame.
    struct Skinned { mdl::MeshBuffer body, gun; int model = -1, up = -1, legs = -1; float fu = 0, fl = 0, blend = 0.5f; const mdl::Model* gunModel = nullptr; };
    // Blob shadow under every actor (GPU path): one flat translucent black disc per actor, laid on the floor below it.
    mdl::MeshBuffer shadowMesh_; std::vector<mdl::Texture> shadowTex_;
    void buildShadow();
    std::deque<Skinned> cache_;                          // deque: pointers handed out in MeshItem stay valid as it grows
    size_t used_ = 0;                                    // entries filled this frame
    bool pickSeqs(const mdl::Model& md, const Actor& a, const std::string& ext, int& up, int& legs, bool& full, float& fu, float& fl) const;
    bool prepare(const Actor& a, Skinned*& sk);          // pose + skin (or reuse an identical pose from this frame)
    std::vector<mdl::Mat34> bones_, held_;               // scratch, reused every frame
};
} // namespace pv
