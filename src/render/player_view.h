#pragma once

#include <deque>
#include <map>
#include <string>
#include <vector>
#include "render/mdl.h"
#include "render/world_raster.h"
#include "render/gpu_world.h"

namespace pv {
enum class Action {
    Idle,
    Walk,
    Run,
    Crouch,
    CrouchRun,
    Shoot,
    Reload,
    Jump,
    Flinch,
    Death,
    CrouchDeath,
    Count
};

struct Actor {
    float pos[3];
    float yaw;
    int model;
    Action action = Action::Idle;
    float time = 0;
    int variant = 0;
    std::string weapon;
    float pitch = 0;
    bool ducking = false;
    int move = 0; // 0 idle, 1 walk, 2 run (used by Shoot to pick legs)
    Action gait = Action::Idle;
    float gaitTime = 0;
};

class PlayerView {
public:
    static constexpr int kModels = 8;
    int load(const std::string& playerDir, const mdl::FileReader& rd);
    bool setWeapon(const std::string& name);

    int matchedBones() const { return matched_; }

    void setAction(Action a) {
        forced_ = true;
        forcedAction_ = a;
    }

    void clearForced() { forced_ = false; }

    bool forced() const { return forced_; }

    Action action() const { return forcedAction_; }

    void drive(Actor& a, bool alive, bool hurt, float dt);

    void play(Actor& a, Action act);
    // CS 1.6: HEAD/CHEST -> head_flinch, GENERIC -> random, everything else -> gut_flinch.
    static int flinchVariant(int hitgroup, int randomBit) {
        return hitgroup == 0 ? (randomBit & 1) : ((hitgroup == 1 || hitgroup == 2) ? 1 : 0);
    }
    float flinchDuration(const Actor& a) const;
    int render(const map::Map* m, const std::vector<Actor>& actors, const wr::Camera& cam,
               wr::Framebuffer& fb);

    int collect(const map::Map* m, const std::vector<Actor>& actors, const wr::Camera& cam,
                float aspect, std::vector<gw::MeshItem>& out);

    bool poseReference(const mdl::Model& ref, const Actor& a, std::vector<mdl::Mat34>& out) const;

private:
    mdl::Model models_[kModels];
    bool ok_[kModels] = {};
    bool forced_ = false;
    Action forcedAction_ = Action::Idle;
    mdl::Model weapon_;

    struct WeaponSlot {
        mdl::Model m;
        std::string ext;
        bool ok = false;
    };

    std::map<std::string, WeaponSlot> slots_;
    WeaponSlot* slotFor(const std::string& name);
    std::string weaponName_, ext_ = "rifle", modelDir_;
    mdl::FileReader rd_;
    bool hasWeapon_ = false;
    int matched_ = 0;

    struct Skinned {
        mdl::MeshBuffer body, gun;
        int model = -1, up = -1, legs = -1;
        float fu = 0, fl = 0, blend = 0.5f;
        const mdl::Model* gunModel = nullptr;
    };

    mdl::MeshBuffer shadowMesh_;
    std::vector<mdl::Texture> shadowTex_;
    void buildShadow();
    std::deque<Skinned> cache_;
    size_t used_ = 0;
    bool pickSeqs(const mdl::Model& md, const Actor& a, const std::string& ext, int& up, int& legs,
                  bool& full, float& fu, float& fl) const;
    bool prepare(const Actor& a, Skinned*& sk);
    std::vector<mdl::Mat34> bones_, held_;
};
} // namespace pv
