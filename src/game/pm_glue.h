#pragma once
#include <string>
#include <vector>
#include "game/pm_world.h"
#include "platform/input.h"

class PmGlue {
public:
    PmGlue();
    ~PmGlue();
    void init(PmWorld* world, const float* spawn);
    void step(const UserCmd& cmd, float dt);
    void setOrigin(float x, float y, float z);
    void addVelocity(const float dv[3]);
    void scaleVelocityXY(float k);
    void setActorId(int id);
    void setMaxSpeed(float v);

    void setPhysinfo(const char* key, const char* value);
    void setAutoBhop(bool on);
    bool autoBhop() const;

    struct Sound {
        std::string name;
        float volume = 1.f, attenuation = 0.8f;
        int pitch = 100;
    };

    std::vector<Sound> takeSounds();
    const float* origin() const;
    const float* velocity() const;
    bool onGround() const;
    int waterLevel() const;
    bool ducking() const;
    float viewHeight() const;

private:
    struct Impl;
    Impl* p_;
};
