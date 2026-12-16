#pragma once
// First-person viewmodel placement + projection (no SDL). Mirrors cs16-client cl_dll/view.cpp V_CalcNormalRefdef
// for the gun entity, minus all bobbing (no bob origin/tilt, no idle sway, no weapon lag).
#include <vector>
#include "game/weapons.h"
#include "render/mdl.h"

namespace vm {

// cs16-client GetGunOffset(): sideways gun offset along the view's right vector. 0 = weapon is not offset at all
// (pistol-grip extras: Elite, knife, grenades, C4), exactly like V_CalcQuakeGuns() returning early.
float gunOffsetRight(cs::Id id);
float gunOffsetUp(cs::Id id);          // extra upward shift (camera space); only the knife uses it

struct View {                       // everything the viewmodel needs from the game
    float pitch = 0, yaw = 0;       // cl_viewangles, GoldSrc convention (pitch + = down)
    cs::Vec3 punch;                 // view punch: camera gets it, the gun does not (as in V_CalcNormalRefdef)
    float fov = 90;                 // horizontal degrees
    int w = 1280, h = 720;
};

struct Placement { float R[3][3]; float t[3]; };   // model space (x fwd, y left, z up) -> camera space: p' = R*p + t

// Same maths as V_CalcNormalRefdef (origin = eye, z -1 "shift" trick) + V_CalcQuakeGuns (+1 fwd, +1 up, right * GetGunOffset).
// rightHand = cl_righthand (default 1): StudioModelRenderer negates the root bone's Y row for view models, except while
// holding the knife (g_bHoldingKnife inverts it). The offsets above only make sense on top of that mirror.
Placement placement(cs::Id id, float pitch, float yaw, const cs::Vec3& punch, bool rightHand = true);

// Pitch-dependent gun offsets, in game units, on top of stock GoldSrc's view->origin[2] -= 1 (which on its own moves the gun 1 unit farther at full
// look-down and 1 unit nearer at full look-up). Looking down pushes the gun kLookDownFar units further from the eye (camera forward) and looking up
// drops it kLookUpLower units (camera down); both scale with sin(pitch), so they are 0 at pitch 0 and full at +-89 degrees. Set both to 0 for stock.
constexpr float kLookDownFar = 1.5f, kLookUpLower = 1.5f;

// true: the camera is the parent and the viewmodel its child (rigid, inherits view angles + recoil punch).
// false: the old behaviour, the gun follows cl_viewangles only so the punch kicks it against the camera.
constexpr bool kGunIsCameraChild = true;

struct SVert { float x, y, depth, u, v, shade; };
struct STri { SVert v[3]; int tex; float depth; };

float focal(const View& v);            // projection scale in pixels (fov is 4:3 horizontal, like CS 1.6)

// Transforms, near-clips (x >= 1) and projects a skinned mesh. cull: 0 none, +1 drops one winding, -1 the other.
// Output is NOT sorted; the viewmodel feeds it to the z-buffered rasterizer (zraster.h), so no sorting is needed (sort far -> near only if painting without a z-buffer).
void project(const mdl::MeshBuffer& mesh, const Placement& pl, const View& v, int cull, std::vector<STri>& out);

void angleVectors(float pitch, float yaw, float roll, float f[3], float r[3], float u[3]);   // = pfnAngleVectors

} // namespace vm
