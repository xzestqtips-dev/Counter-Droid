#include "render/viewmodel_math.h"
#include <algorithm>
#include <cmath>

namespace vm {

#ifndef KNIFE_UP
#define KNIFE_UP 1.5f
#endif

float gunOffsetRight(cs::Id id) {      // values copied from cs16-client cl_dll/view.cpp GetGunOffset()
    using I = cs::Id;
    switch (id) {
    case I::Glock18:   return -4.55f;
    case I::USP:       return -4.64f;
    case I::P228:      return -4.65f;
    case I::Deagle:    return -4.71f;
    case I::FiveSeven: return -4.84f;
    case I::M3:        return -5.03f;
    case I::XM1014:    return -5.82f;
    case I::MAC10:     return -5.05f;
    case I::TMP:       return -6.47f;
    case I::MP5N:      return -5.53f;
    case I::UMP45:     return -5.53f;
    case I::P90:       return -4.32f;
    case I::Scout:     return -5.14f;
    case I::AWP:       return -6.02f;
    case I::Famas:     return -4.84f;
    case I::AUG:       return -6.02f;
    case I::M4A1:      return -7.0f;
    case I::SG550:     return -7.11f;
    case I::AK47:      return -6.79f;
    case I::G3SG1:     return -6.19f;
    case I::SG552:     return -5.27f;
    case I::Galil:     return -4.78f;
    case I::M249:      return -5.13f;
    default:           return 0.f;
    }
}

float gunOffsetUp(cs::Id id) {          // extra camera-space lift in game units
    return id == cs::Id::Knife ? KNIFE_UP : 0.f;
}

void angleVectors(float pitch, float yaw, float roll, float f[3], float r[3], float u[3]) {
    const float k = 0.01745329252f;
    float sp = std::sin(pitch * k), cp = std::cos(pitch * k), sy = std::sin(yaw * k), cy = std::cos(yaw * k);
    float sr = std::sin(roll * k), cr = std::cos(roll * k);
    f[0] = cp * cy;                      f[1] = cp * sy;                      f[2] = -sp;
    r[0] = -sr * sp * cy + cr * sy;      r[1] = -sr * sp * sy - cr * cy;      r[2] = -sr * cp;
    u[0] = cr * sp * cy + sr * sy;       u[1] = cr * sp * sy - sr * cy;       u[2] = cr * cp;
}

static float dot(const float* a, const float* b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }

Placement placement(cs::Id id, float pitch, float yaw, const cs::Vec3& punch, bool rightHand) {
    float fc[3], rc[3], uc[3], fg[3], rg[3], ug[3];
    angleVectors(pitch + punch.x, yaw + punch.y, punch.z, fc, rc, uc);   // camera: view angles + punch
    angleVectors(pitch, yaw, 0.f, fg, rg, ug);                           // gun: cl_viewangles only
    const float sinp = std::sin(pitch * 0.01745329252f);                 // pitch + = down
    const float down = std::clamp(sinp, 0.f, 1.f), up = std::clamp(-sinp, 0.f, 1.f);
    float o[3] = {0, 0, -1};                                             // view->origin[2] -= 1
    // GetGunOffset()/V_CalcQuakeGuns is cs16-client's optional centered-gun shift: it drags every gun ~5-7 units
    // toward the screen centre. Stock CS 1.6 draws the model at the eye with no shift, so it is not applied here.
    (void)gunOffsetRight;
    Placement p;
    if (kGunIsCameraChild) {
        // Camera is the parent, the gun is its child: the gun's frame IS the camera frame (view angles + punch), so
        // the rotation is identity and the only thing left is a fixed local offset. The punch now moves the gun with the camera.
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) p.R[i][j] = (i == j) ? 1.f : 0.f;
        p.t[0] = 0.f; p.t[1] = 0.f; p.t[2] = o[2];                       // local offset (0, 0, -1), same as view->origin[2] -= 1
        if (rightHand != (id == cs::Id::Knife))                          // root-bone Y flip (see header)
            for (int i = 0; i < 3; ++i) p.R[i][1] = -p.R[i][1];
        p.t[0] += kLookDownFar * down;
        p.t[2] -= kLookUpLower * up;
        p.t[2] += gunOffsetUp(id);
        return p;
    }
    float ax[3][3] = { {fg[0], fg[1], fg[2]}, {-rg[0], -rg[1], -rg[2]}, {ug[0], ug[1], ug[2]} };   // model x, y(left), z in world
    for (int j = 0; j < 3; ++j) { p.R[0][j] = dot(ax[j], fc); p.R[1][j] = -dot(ax[j], rc); p.R[2][j] = dot(ax[j], uc); }
    if (rightHand != (id == cs::Id::Knife))                                // root-bone Y flip (see header)
        for (int i = 0; i < 3; ++i) p.R[i][1] = -p.R[i][1];
    p.t[0] = dot(o, fc); p.t[1] = -dot(o, rc); p.t[2] = dot(o, uc);
    p.t[0] += kLookDownFar * down;                                       // looking down: a little farther from the eye
    p.t[2] -= kLookUpLower * up;                                         // looking up: a little lower
    p.t[2] += gunOffsetUp(id);                                           // camera-space raise (knife sat too low)
    return p;
}

namespace {
struct CV { float x, y, z, u, v, s, cu, cv; };   // cu / cv: chrome (environment-map) texture coords from the view-space normal
CV lerp(const CV& a, const CV& b, float t) {
    return { a.x + (b.x-a.x)*t, a.y + (b.y-a.y)*t, a.z + (b.z-a.z)*t, a.u + (b.u-a.u)*t, a.v + (b.v-a.v)*t, a.s + (b.s-a.s)*t, a.cu + (b.cu-a.cu)*t, a.cv + (b.cv-a.cv)*t };
}
}

// CS 1.6 widescreen is Hor+: fov 90 is measured across a 4:3 frame and wider screens see more at the sides.
// Using the full width instead zoomed the gun in and pushed its bottom off a phone screen.
float focal(const View& v) {
    return std::min(float(v.w), v.h * 4.f / 3.f) * 0.5f / std::tan(v.fov * 0.5f * 0.01745329252f);
}

void project(const mdl::MeshBuffer& mesh, const Placement& pl, const View& v, int cull, std::vector<STri>& out) {
    out.clear();
    const float near = 1.f;
    const float f = focal(v);
    const float L[3] = {0.35f, 0.15f, 0.9f};
    const float Ln = std::sqrt(dot(L, L));
    std::vector<CV> cv(mesh.verts.size());
    for (size_t i = 0; i < mesh.verts.size(); ++i) {
        const mdl::DrawVertex& d = mesh.verts[i];
        const float p[3] = {d.x, d.y, d.z}, n[3] = {d.nx, d.ny, d.nz};
        float c[3], nc[3];
        for (int r = 0; r < 3; ++r) { c[r] = dot(pl.R[r], p) + pl.t[r]; nc[r] = dot(pl.R[r], n); }
        float lit = (nc[0]*L[0] + nc[1]*L[1] + nc[2]*L[2]) / Ln;
        // GoldSrc StudioChrome: s = (n . view-right + 1) / 2, t = (n . view-up + 1) / 2 (camera space here: y is left, z is up)
        cv[i] = { c[0], c[1], c[2], d.u, d.v, 0.55f + 0.45f * (lit > 0 ? lit : 0), (-nc[1] + 1.f) * 0.5f, (nc[2] + 1.f) * 0.5f };
    }
    auto emit = [&](const CV& a, const CV& b, const CV& c, int tex) {
        const CV* q[3] = {&a, &b, &c};
        STri t; t.tex = tex; t.depth = (a.x + b.x + c.x) / 3.f;
        for (int k = 0; k < 3; ++k)
            t.v[k] = { v.w * 0.5f - q[k]->y * f / q[k]->x, v.h * 0.5f - q[k]->z * f / q[k]->x, q[k]->x, q[k]->u, q[k]->v, q[k]->s };
        float area = (t.v[1].x - t.v[0].x) * (t.v[2].y - t.v[0].y) - (t.v[1].y - t.v[0].y) * (t.v[2].x - t.v[0].x);
        if ((cull > 0 && area < 0) || (cull < 0 && area > 0)) return;
        out.push_back(t);
    };
    for (const mdl::DrawBatch& b : mesh.batches) {
        for (uint32_t i = 0; i + 2 < b.count; i += 3) {
            CV tri[3] = { cv[b.first + i], cv[b.first + i + 1], cv[b.first + i + 2] };
            if (b.flags & mdl::NF_CHROME) for (CV& q : tri) { q.u = q.cu; q.v = q.cv; }
            CV poly[4]; int n = 0;                                   // clip against x >= near
            for (int k = 0; k < 3; ++k) {
                const CV& a = tri[k]; const CV& c = tri[(k + 1) % 3];
                bool ain = a.x >= near, cin = c.x >= near;
                if (ain) poly[n++] = a;
                if (ain != cin) poly[n++] = lerp(a, c, (near - a.x) / (c.x - a.x));
            }
            if (n >= 3) emit(poly[0], poly[1], poly[2], b.texture);
            if (n == 4) emit(poly[0], poly[2], poly[3], b.texture);
        }
    }
}

} // namespace vm
