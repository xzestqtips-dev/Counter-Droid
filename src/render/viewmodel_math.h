#pragma once
// Based on code from ReGameDLL_CS / cs16-client (Valve, GPL licensed).

#include <vector>
#include "game/weapons.h"
#include "render/mdl.h"

namespace vm {

float gunOffsetRight(cs::Id id);
float gunOffsetUp(cs::Id id);

struct View {
    float pitch = 0, yaw = 0;
    cs::Vec3 punch;
    float fov = 90;
    int w = 1280, h = 720;
};

struct Placement {
    float R[3][3];
    float t[3];
};

// bob: the view bob (viewcalc), CS 1.6 moves the gun up by bob and forward by 0.4 * bob on top of the bobbed camera.
Placement placement(cs::Id id, float pitch, float yaw, const cs::Vec3& punch,
                    bool rightHand = true, float bob = 0.f);

constexpr float kLookDownFar = 1.5f, kLookUpLower = 1.5f;

constexpr bool kGunIsCameraChild = true;

struct SVert {
    float x, y, depth, u, v, shade;
};

struct STri {
    SVert v[3];
    int tex;
    float depth;
};

float focal(const View& v);

void project(const mdl::MeshBuffer& mesh, const Placement& pl, const View& v, int cull,
             std::vector<STri>& out);

void angleVectors(float pitch, float yaw, float roll, float f[3], float r[3], float u[3]);

} // namespace vm
