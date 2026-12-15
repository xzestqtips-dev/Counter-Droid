#include "render/gpu_world.h"
#include "render/viewmodel_math.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace gw {
using namespace gl;

namespace {
// ---------------------------------------------------------------- shaders (GLSL 1.30 / GLSL ES 3.00 common subset)
const char* kWorldVS = R"(
in vec3 aPos; in vec2 aUv; in vec2 aLm; in vec4 aRect; in vec3 aN;
uniform mat4 uVP;
out vec3 vPos; out vec2 vUv; out vec2 vLm; flat out vec4 vRect; flat out vec3 vN;
void main() { vPos = aPos; vUv = aUv; vLm = aLm; vRect = aRect; vN = aN; gl_Position = uVP * vec4(aPos, 1.0); }
)";
// Lightmap: the atlas holds the light-gamma-curved multiplier (RGBA16F, linear filter = the CPU's bilinear after the LUT).
// Each triangle owns a w x 2h block: front side on top, back side below; the lit side is the one the camera is on.
const char* kWorldFS = R"(
in vec3 vPos; in vec2 vUv; in vec2 vLm; flat in vec4 vRect; flat in vec3 vN;
uniform sampler2D uTex; uniform sampler2D uLm; uniform vec2 uAtlasInv; uniform vec3 uEye; uniform int uUseLm; uniform vec3 uSun; uniform vec4 uDl; uniform vec3 uDlCol;
out vec4 oColor;
void main() {
    vec4 t = texture(uTex, vUv);
    if (t.a < 0.5) discard;
    float side = dot(vN, uEye - vPos);
    vec3 m;
    if (uUseLm != 0) {
        vec2 l = clamp(vLm, vec2(0.0), vRect.zw - vec2(1.001));
        if (side < 0.0) l.y += vRect.w;
        m = texture(uLm, (vRect.xy + l + vec2(0.5)) * uAtlasInv).rgb;
    } else {
        float lit = (side >= 0.0 ? 1.0 : -1.0) * dot(vN, uSun);
        m = vec3(0.55 + 0.45 * max(0.0, lit));
    }
    if (uDl.w > 0.0) {                                   // muzzle-flash dlight: linear falloff, facing term, no occlusion
        vec3 dv = uDl.xyz - vPos; float dd = length(dv);
        float fall = max(0.0, 1.0 - dd / uDl.w);
        float face = max(0.0, (side >= 0.0 ? 1.0 : -1.0) * dot(vN, dv / max(dd, 0.001)));
        m += uDlCol * (fall * (0.35 + 0.65 * face));
    }
    oColor = vec4(min(t.rgb * m, vec3(1.0)), 1.0);
}
)";
// Full-screen triangle at the far plane: sky only shows where the map left depth at 1.
const char* kSkyVS = R"(
out vec2 vNdc;
void main() { vec2 p = vec2(float((gl_VertexID & 1) * 4 - 1), float((gl_VertexID >> 1) * 4 - 1)); vNdc = p; gl_Position = vec4(p, 1.0, 1.0); }
)";
const char* kSkyFS = R"(
in vec2 vNdc;
uniform sampler2DArray uSky; uniform int uHasSky; uniform vec3 uF; uniform vec3 uR; uniform vec3 uU; uniform vec2 uInvF; uniform vec3 uFlat;
out vec4 oColor;
void main() {
    if (uHasSky == 0) { float k = 0.75 + 0.25 * (0.5 - 0.5 * vNdc.y); oColor = vec4(uFlat * k, 1.0); return; }
    vec3 d = uF + uR * (vNdc.x * uInvF.x) + uU * (vNdc.y * uInvF.y);
    vec3 a = abs(d); float face; vec2 uv; float m;
    // Same face selection and orientation as wr::Skybox::sample (GoldSrc ft bk lf rt up dn)
    if (a.z >= a.x && a.z >= a.y) { m = a.z; if (d.z > 0.0) { face = 4.0; uv = vec2(-d.x, -d.y); } else { face = 5.0; uv = vec2(d.x, -d.y); } }
    else if (a.x >= a.y)          { m = a.x; if (d.x > 0.0) { face = 0.0; uv = vec2(-d.y, -d.z); } else { face = 1.0; uv = vec2(d.y, -d.z); } }
    else                          { m = a.y; if (d.y > 0.0) { face = 2.0; uv = vec2(d.x, -d.z); }  else { face = 3.0; uv = vec2(-d.x, -d.z); } }
    oColor = vec4(texture(uSky, vec3(uv / m * 0.5 + 0.5, face)).rgb, 1.0);
}
)";
// Decal quads are pulled toward / pushed away from the eye by the CPU path's tolerance (0.5 + 0.004 * depth units);
// pass 1 (pulled, LEQUAL) marks stencil, pass 2 (pushed, GEQUAL, stencil == 1) blends: the decal only lands where the
// world surface lies within the tolerance of its plane, as in drawDecals().
const char* kDecalVS = R"(
in vec3 aPos; in vec2 aUv;
uniform mat4 uVP; uniform vec3 uEye; uniform float uSign;
out vec2 vUv;
void main() {
    vec3 d = aPos - uEye; float dist = max(length(d), 0.001);
    vec3 p = uEye + d * (1.0 + uSign * (0.5 + 0.004 * dist) / dist);
    vUv = aUv; gl_Position = uVP * vec4(p, 1.0);
}
)";
const char* kDecalFS = R"(
in vec2 vUv; uniform sampler2D uTex; out vec4 oColor;
void main() { vec4 t = texture(uTex, vUv); if (t.a <= 0.0) discard; oColor = t; }
)";
const char* kPuffVS = R"(
in vec3 aPos; in vec2 aUv; uniform mat4 uVP; out vec2 vUv;
void main() { vUv = aUv; gl_Position = uVP * vec4(aPos, 1.0); }
)";
const char* kPuffFS = R"(
in vec2 vUv; uniform sampler2D uTex; uniform float uGain; uniform float uDark; uniform vec3 uTint; out vec4 oColor;
void main() {
    vec3 c = texture(uTex, vUv).rgb;
    if (uDark > 0.5) oColor = vec4(uTint, clamp(max(c.r, max(c.g, c.b)) * uGain, 0.0, 1.0));   // smoke grenade: dark, opaque where the sprite is bright
    else oColor = vec4(c * uGain * uTint, 1.0);
}
)";
const char* kMeshVS = R"(
in vec3 aPos; in vec3 aN; in vec2 aUv;
uniform mat4 uVP; uniform mat3 uAxis; uniform vec3 uOrigin;
uniform vec3 uLight; uniform int uLambert; uniform vec3 uL;
uniform int uFlags; uniform vec3 uCamR; uniform vec3 uCamU; uniform vec4 uDl; uniform vec3 uDlCol;
out vec2 vUv; out vec3 vK;
// Vertex lighting only (GoldSrc studio models): the light, the muzzle dlight and the chrome environment-map coordinates are worked out per vertex
// and interpolated; the fragment shader just multiplies the texture by the colour.
void main() {
    vec3 n = normalize(uAxis * aN);
    vec3 wp = uOrigin + uAxis * aPos;
    vUv = aUv;
    if ((uFlags & 2) != 0) vUv = vec2(dot(n, uCamR) + 1.0, dot(n, uCamU) + 1.0) * 0.5;   // NF_CHROME
    vec3 k = uLight;
    if (uLambert != 0) k = min(vec3(1.0), uLight * (0.55 + 0.45 * max(0.0, dot(n, uL))));
    if (uDl.w > 0.0) {                                   // muzzle-flash dlight
        vec3 dv = uDl.xyz - wp; float dd = length(dv);
        k += uDlCol * (max(0.0, 1.0 - dd / uDl.w) * (0.35 + 0.65 * max(0.0, dot(n, dv / max(dd, 0.001)))));
    }
    if ((uFlags & 4) != 0) k = vec3(1.0);                // NF_FULLBRIGHT
    vK = k;
    gl_Position = uVP * vec4(wp, 1.0);
}
)";
const char* kMeshFS = R"(
in vec2 vUv; in vec3 vK;
uniform sampler2D uTex; uniform float uAlpha;
out vec4 oColor;
void main() {
    vec4 t = texture(uTex, vUv);
    if (t.a < 0.5) discard;
    oColor = vec4(min(t.rgb * vK, vec3(1.0)), uAlpha);
}
)";
// Upscale (nearest) + the final tone pass: gamma, contrast about mid grey, brightness (identity at 1/1/1).
const char* kPostVS = R"(
out vec2 vUv;
void main() { vec2 p = vec2(float((gl_VertexID & 1) * 4 - 1), float((gl_VertexID >> 1) * 4 - 1)); vUv = p * 0.5 + 0.5; gl_Position = vec4(p, 0.0, 1.0); }
)";
const char* kPostFS = R"(
in vec2 vUv; uniform sampler2D uTex; uniform vec3 uTone; out vec4 oColor;
void main() {
    vec3 c = texture(uTex, vUv).rgb;
    c = pow(c, vec3(1.0 / uTone.x));
    c = ((c - 0.5) * uTone.z + 0.5) * uTone.y;
    oColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
)";

// Viewmodel: aPos = screen x, y (pixels, top-left origin) and camera depth. Writing clip.w = depth keeps the texturing perspective-correct.
const char* kGunVS = R"(
in vec3 aPos; in vec3 aUvS; uniform vec2 uScreen; out vec2 vUv; out float vS;
void main() {
    float w = aPos.z;
    vec2 ndc = vec2(aPos.x / uScreen.x * 2.0 - 1.0, 1.0 - aPos.y / uScreen.y * 2.0);
    vUv = aUvS.xy; vS = aUvS.z;
    gl_Position = vec4(ndc * w, w - 2.0, w);           // near plane = 1, no far plane
}
)";
// Output is premultiplied: opaque texels write alpha 1, additive ones alpha 0 (so they add onto the frame when composited).
const char* kGunFS = R"(
in vec2 vUv; in float vS; uniform sampler2D uTex; uniform vec3 uTint; uniform float uAlpha; out vec4 oColor;
void main() {
    vec4 t = texture(uTex, vUv);
    if (t.a < 0.5) discard;
    oColor = vec4(min(t.rgb * vS * uTint, vec3(1.0)), uAlpha);
}
)";
const char* kGunPostFS = R"(
in vec2 vUv; uniform sampler2D uTex; out vec4 oColor;
void main() { oColor = texture(uTex, vUv); }
)";

// column-major 4x4: P * V for the GoldSrc camera (x forward, y left, z up), horizontal fov, square pixels
void viewProj(const wr::Camera& cam, float aspect, float nearZ, float farZ, float out[16], float f[3], float r[3], float u[3], float* Fx) {
    vm::angleVectors(cam.pitch, cam.yaw, cam.roll, f, r, u);
    const float fx = 1.f / std::tan(cam.fov * 0.5f * 0.01745329252f), fy = fx * aspect;
    *Fx = fx;
    const float a = (farZ + nearZ) / (nearZ - farZ), b = 2.f * farZ * nearZ / (nearZ - farZ);
    // view rows: right, up, -forward (GL looks down -z); translation = -row . eye
    const float* rows[3] = {r, u, f}; const float sg[3] = {1, 1, -1}; float V[3][4];
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) V[i][j] = rows[i][j] * sg[i];
        V[i][3] = -(V[i][0] * cam.eye[0] + V[i][1] * cam.eye[1] + V[i][2] * cam.eye[2]);
    }
    // P rows: (fx,0,0,0) (0,fy,0,0) (0,0,a,b) (0,0,-1,0)
    float M[4][4];
    for (int j = 0; j < 4; ++j) { M[0][j] = fx * V[0][j]; M[1][j] = fy * V[1][j]; M[2][j] = a * V[2][j] + (j == 3 ? b : 0.f); M[3][j] = -V[2][j]; }
    for (int c = 0; c < 4; ++c) for (int rr = 0; rr < 4; ++rr) out[c * 4 + rr] = M[rr][c];
}

// GoldSrc's default gl_texturemode is GL_LINEAR_MIPMAP_LINEAR: world and model textures are trilinear, so far walls do not shimmer.
// CS16_MIPS=0 turns the mipmaps off (plain bilinear) for comparing.
bool mipsOn() { static const bool on = [] { const char* e = std::getenv("CS16_MIPS"); return !(e && *e == '0'); }(); return on; }

GLuint makeTex(int w, int h, const void* rgba, bool repeat, bool mips = false) {
    GLuint t = 0; GenTextures(1, &t); BindTexture(TEXTURE_2D, t);
    mips = mips && rgba && mipsOn();
    TexParameteri(TEXTURE_2D, TEXTURE_MIN_FILTER, mips ? LINEAR_MIPMAP_LINEAR : LINEAR); TexParameteri(TEXTURE_2D, TEXTURE_MAG_FILTER, LINEAR);
    TexParameteri(TEXTURE_2D, TEXTURE_WRAP_S, repeat ? REPEAT : CLAMP_TO_EDGE); TexParameteri(TEXTURE_2D, TEXTURE_WRAP_T, repeat ? REPEAT : CLAMP_TO_EDGE);
    TexImage2D(TEXTURE_2D, 0, RGBA8, w, h, 0, RGBA, UNSIGNED_BYTE, rgba);
    if (mips) GenerateMipmap(TEXTURE_2D);
    return t;
}
} // namespace

GLint GpuWorld::Prog::u(const char* n) {
    auto it = loc.find(n);
    if (it != loc.end()) return it->second;
    return loc[n] = GetUniformLocation(id, n);
}

bool GpuWorld::build(Prog& p, const char* vs, const char* fs, std::initializer_list<const char*> attribs) {
    const char* head = es_ ? "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision mediump sampler2DArray;\n" : "#version 130\n";
    auto compile = [&](GLenum type, const char* src) -> GLuint {
        GLuint s = CreateShader(type); const char* parts[2] = {head, src};
        ShaderSource(s, 2, parts, nullptr); CompileShader(s);
        GLint ok = 0; GetShaderiv(s, COMPILE_STATUS, &ok);
        if (!ok) { char log[1024] = {}; GetShaderInfoLog(s, sizeof log, nullptr, log); SDL_Log("gpu_world: shader: %s", log); DeleteShader(s); return 0; }
        return s;
    };
    GLuint v = compile(VERTEX_SHADER, vs), f = compile(FRAGMENT_SHADER, fs);
    if (!v || !f) return false;
    p.id = CreateProgram(); AttachShader(p.id, v); AttachShader(p.id, f);
    GLuint i = 0; for (const char* a : attribs) BindAttribLocation(p.id, i++, a);
    LinkProgram(p.id); DeleteShader(v); DeleteShader(f);
    GLint ok = 0; GetProgramiv(p.id, LINK_STATUS, &ok);
    if (!ok) { char log[1024] = {}; GetProgramInfoLog(p.id, sizeof log, nullptr, log); SDL_Log("gpu_world: link: %s", log); return false; }
    return true;
}

bool GpuWorld::init(char* why, size_t whyLen) {
    if (!gl::load(&es_, why, whyLen)) return false;
    SavedState st; st.save();
    bool ok = build(world_, kWorldVS, kWorldFS, {"aPos", "aUv", "aLm", "aRect", "aN"}) && build(sky_p_, kSkyVS, kSkyFS, {})
           && build(decal_, kDecalVS, kDecalFS, {"aPos", "aUv"}) && build(puff_, kPuffVS, kPuffFS, {"aPos", "aUv"})
           && build(mesh_, kMeshVS, kMeshFS, {"aPos", "aN", "aUv"}) && build(post_, kPostVS, kPostFS, {})
           && build(gun_, kGunVS, kGunFS, {"aPos", "aUvS"}) && build(gunPost_, kPostVS, kGunPostFS, {});
    if (ok) {
        GetIntegerv(MAX_TEXTURE_SIZE, &maxTex_);
        GenVertexArrays(1, &vaoWorld_); GenBuffers(1, &vboWorld_);
        GenVertexArrays(1, &vaoStream_); GenBuffers(1, &vboStream_);
        GenVertexArrays(1, &vaoMesh_); GenBuffers(1, &vboMesh_);
        GenVertexArrays(1, &vaoEmpty_); GenBuffers(1, &eboWorld_);
        const GLsizei ws = 14 * sizeof(float);                     // pos3 uv2 lm2 rect4 n3
        BindVertexArray(vaoWorld_); BindBuffer(ARRAY_BUFFER, vboWorld_);
        const int wn[5] = {3, 2, 2, 4, 3}; size_t off = 0;
        for (int a = 0; a < 5; ++a) { EnableVertexAttribArray(a); VertexAttribPointer(a, wn[a], FLOAT, 0, ws, (const void*)(off * 4)); off += wn[a]; }
        BindBuffer(ELEMENT_ARRAY_BUFFER, eboWorld_);                          // the visible triangles of the frame are drawn through this index buffer
        BindVertexArray(vaoStream_); BindBuffer(ARRAY_BUFFER, vboStream_);    // pos3 uv2 (decals, puffs)
        EnableVertexAttribArray(0); VertexAttribPointer(0, 3, FLOAT, 0, 20, (const void*)0);
        EnableVertexAttribArray(1); VertexAttribPointer(1, 2, FLOAT, 0, 20, (const void*)12);
        BindVertexArray(vaoMesh_); BindBuffer(ARRAY_BUFFER, vboMesh_);        // mdl::DrawVertex: x y z nx ny nz u v
        static_assert(sizeof(mdl::DrawVertex) == 32, "DrawVertex layout");
        EnableVertexAttribArray(0); VertexAttribPointer(0, 3, FLOAT, 0, 32, (const void*)0);
        EnableVertexAttribArray(1); VertexAttribPointer(1, 3, FLOAT, 0, 32, (const void*)12);
        EnableVertexAttribArray(2); VertexAttribPointer(2, 2, FLOAT, 0, 32, (const void*)24);
        ml_.origin = mesh_.u("uOrigin"); ml_.light = mesh_.u("uLight"); ml_.alpha = mesh_.u("uAlpha"); ml_.lambert = mesh_.u("uLambert"); ml_.axis = mesh_.u("uAxis"); ml_.flags = mesh_.u("uFlags");
    } else std::snprintf(why, whyLen, "shader build failed (see log)");
    st.restore();
    ready_ = ok;
    return ok;
}

void GpuWorld::shutdown() {
    if (!ready_) return;
    SavedState st; st.save();
    for (Prog* p : {&world_, &sky_p_, &decal_, &puff_, &mesh_, &post_}) if (p->id) DeleteProgram(p->id);
    GLuint vaos[4] = {vaoWorld_, vaoStream_, vaoMesh_, vaoEmpty_}; DeleteVertexArrays(4, vaos);
    GLuint bufs[4] = {vboWorld_, vboStream_, vboMesh_, eboWorld_}; DeleteBuffers(4, bufs);
    if (!mapTex_.empty()) DeleteTextures(GLsizei(mapTex_.size()), mapTex_.data());
    for (GLuint t : {atlas_, skyTex_, colorTex_}) if (t) DeleteTextures(1, &t);
    for (GLuint t : decalGl_) if (t) DeleteTextures(1, &t);
    for (auto& v : puffGl_) if (!v.empty()) DeleteTextures(GLsizei(v.size()), v.data());
    for (auto& kv : meshTex_) DeleteTextures(1, &kv.second);
    if (depthRb_) DeleteRenderbuffers(1, &depthRb_);
    if (fbo_) DeleteFramebuffers(1, &fbo_);
    st.restore();
    ready_ = false;
}

// ---------------------------------------------------------------- static uploads
void GpuWorld::uploadMap() {
    mapDirty_ = false;
    if (!mapTex_.empty()) DeleteTextures(GLsizei(mapTex_.size()), mapTex_.data());
    mapTex_.clear(); mapTris_ = 0;
    if (!map_) return;
    const auto& tris = map_->tris(); const auto& tex = map_->textures();
    for (const map::Texture& t : tex) mapTex_.push_back(makeTex(t.w, t.h, t.rgba.data(), true, true));
    if (mapTex_.empty()) { static const uint8_t mag[4] = {255, 0, 255, 255}; mapTex_.push_back(makeTex(1, 1, mag, true)); }
    // Lightmap atlas layout: shelf-pack one w x 2h block per triangle (front + back), tallest first.
    hasLm_ = map_->hasLightmaps() && map_->lmFrames().size() == tris.size();
    lmBlock_.assign(tris.size(), Block{0, 0});
    atlasW_ = atlasH_ = 0;
    if (hasLm_) {
        const auto& fr = map_->lmFrames();
        std::vector<uint32_t> idx(tris.size()); for (size_t i = 0; i < idx.size(); ++i) idx[i] = uint32_t(i);
        std::sort(idx.begin(), idx.end(), [&](uint32_t a, uint32_t b) { return fr[a].h > fr[b].h; });
        const int W = std::min(2048, int(maxTex_)); int x = 0, y = 0, shelf = 0;
        for (uint32_t i : idx) {
            const int bw = fr[i].w, bh = fr[i].h * 2;
            if (x + bw > W) { x = 0; y += shelf; shelf = 0; }
            lmBlock_[i] = {x, y}; x += bw; shelf = std::max(shelf, bh);
        }
        atlasW_ = W; atlasH_ = y + shelf;
        if (atlasH_ > maxTex_) { SDL_Log("gpu_world: lightmap atlas %dx%d exceeds GL_MAX_TEXTURE_SIZE, lightmaps off", atlasW_, atlasH_); hasLm_ = false; }
        atlasGamma_ = -1;                                   // force the content upload
    }
    // Vertex buffer: triangles in the culler's (texture, BVH leaf) order, so every visible (texture, leaf) group is a contiguous run
    // and the frame's visible set becomes one indexed draw per texture.
    cull_.build(tris, tex, order_);
    idx16_ = tris.size() * 3 <= 65535;
    std::vector<float> v; v.reserve(tris.size() * 3 * 14);
    float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
    for (uint32_t ti : order_) {
        const map::Tri& t = tris[ti];
        const map::TriLM* f = hasLm_ ? &map_->lmFrames()[ti] : nullptr;
        for (int k = 0; k < 3; ++k) {
            const float* p = t.p[k];
            float ls = 0, lt = 0;
            if (f) {
                const float w[3] = {p[0] - f->o[0], p[1] - f->o[1], p[2] - f->o[2]};
                ls = ((w[0]*f->s[0] + w[1]*f->s[1] + w[2]*f->s[2]) - f->smin) / f->lux;
                lt = ((w[0]*f->t[0] + w[1]*f->t[1] + w[2]*f->t[2]) - f->tmin) / f->lux;
            }
            const float rect[4] = {f ? float(lmBlock_[ti].x) : 0.f, f ? float(lmBlock_[ti].y) : 0.f, f ? float(f->w) : 2.f, f ? float(f->h) : 2.f};
            const float row[14] = {p[0], p[1], p[2], t.uv[k][0], t.uv[k][1], ls, lt, rect[0], rect[1], rect[2], rect[3], t.n[0], t.n[1], t.n[2]};
            v.insert(v.end(), row, row + 14);
            for (int a = 0; a < 3; ++a) { mn[a] = std::min(mn[a], p[a]); mx[a] = std::max(mx[a], p[a]); }
        }
    }
    mapTris_ = int(tris.size());
    BindBuffer(ARRAY_BUFFER, vboWorld_);
    BufferData(ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), STATIC_DRAW);
    float diag = 0; for (int a = 0; a < 3; ++a) diag += (mx[a] - mn[a]) * (mx[a] - mn[a]);
    far_ = std::max(4096.f, std::sqrt(diag) * 1.1f + 512.f);
    SDL_Log("gpu_world: map uploaded: %d tris, %d BVH leaves, %zu textures, lightmap atlas %dx%d", mapTris_, cull_.stats().leavesTotal, mapTex_.size(), atlasW_, atlasH_);
}

// Lightmap bytes -> light-gamma multiplier, as world_raster's LUT (8.8 fixed there, float here). Rebuilt when Look changes.
void GpuWorld::uploadAtlas() {
    const wr::Look& lk = wr::look();
    atlasGamma_ = lk.lightGamma; atlasBright_ = lk.lightBright;
    float lut[256];
    for (int i = 0; i < 256; ++i) lut[i] = float(int(256.f * wr::goldsrcLight(i, lk.lightGamma, lk.lightBright))) / 256.f;
    std::vector<float> px(size_t(atlasW_) * atlasH_ * 4, 0.f);
    const auto& fr = map_->lmFrames(); const uint8_t* data = map_->lmData();
    for (size_t i = 0; i < fr.size(); ++i) {
        const map::TriLM& f = fr[i]; const Block& b = lmBlock_[i];
        for (int side = 0; side < 2; ++side) {
            const uint8_t* src = data + (size_t(f.off) + size_t(side) * f.w * f.h) * 3;
            for (int y = 0; y < f.h; ++y) for (int x = 0; x < f.w; ++x) {
                const uint8_t* s = src + (size_t(y) * f.w + x) * 3;
                float* d = &px[(size_t(b.y + side * f.h + y) * atlasW_ + size_t(b.x + x)) * 4];
                d[0] = lut[s[0]]; d[1] = lut[s[1]]; d[2] = lut[s[2]]; d[3] = 1.f;
            }
        }
    }
    if (!atlas_) GenTextures(1, &atlas_);
    BindTexture(TEXTURE_2D, atlas_);
    TexParameteri(TEXTURE_2D, TEXTURE_MIN_FILTER, LINEAR); TexParameteri(TEXTURE_2D, TEXTURE_MAG_FILTER, LINEAR);
    TexParameteri(TEXTURE_2D, TEXTURE_WRAP_S, CLAMP_TO_EDGE); TexParameteri(TEXTURE_2D, TEXTURE_WRAP_T, CLAMP_TO_EDGE);
    TexImage2D(TEXTURE_2D, 0, RGBA16F, atlasW_, atlasH_, 0, RGBA, FLOAT, px.data());
}

void GpuWorld::uploadSky() {
    skyDirty_ = false;
    if (skyTex_) { DeleteTextures(1, &skyTex_); skyTex_ = 0; }
    if (!sky_ || !sky_->ready) return;
    int W = 0, H = 0;
    for (const auto& f : sky_->face) { W = std::max(W, f.w); H = std::max(H, f.h); }
    std::vector<uint8_t> px(size_t(W) * H * 4 * 6);
    for (int i = 0; i < 6; ++i) {                          // faces of different sizes are nearest-scaled to the largest
        const auto& f = sky_->face[i];
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x)
            std::memcpy(&px[((size_t(i) * H + y) * W + x) * 4], &f.rgba[(size_t(y * f.h / H) * f.w + size_t(x * f.w / W)) * 4], 4);
    }
    GenTextures(1, &skyTex_); BindTexture(TEXTURE_2D_ARRAY, skyTex_);
    TexParameteri(TEXTURE_2D_ARRAY, TEXTURE_MIN_FILTER, NEAREST); TexParameteri(TEXTURE_2D_ARRAY, TEXTURE_MAG_FILTER, NEAREST);
    TexParameteri(TEXTURE_2D_ARRAY, TEXTURE_WRAP_S, CLAMP_TO_EDGE); TexParameteri(TEXTURE_2D_ARRAY, TEXTURE_WRAP_T, CLAMP_TO_EDGE);
    TexImage3D(TEXTURE_2D_ARRAY, 0, RGBA8, W, H, 6, 0, RGBA, UNSIGNED_BYTE, px.data());
}

void GpuWorld::uploadDecals() {
    decalDirty_ = false;
    for (GLuint& t : decalGl_) { if (t) DeleteTextures(1, &t); t = 0; }
    if (!decalTex_ || !decalTex_->ready()) return;
    for (int i = 0; i < decal::kSlots; ++i) {
        const decal::Texture* t = decalTex_->slot(i);
        if (t && t->w > 0) decalGl_[i] = makeTex(t->w, t->h, t->rgba.data(), false);
    }
}

void GpuWorld::uploadPuffs() {
    puffDirty_ = false;
    for (auto& v : puffGl_) { if (!v.empty()) DeleteTextures(GLsizei(v.size()), v.data()); v.clear(); }
    if (!puffSpr_) return;
    for (int i = 0; i < puff::kVariants; ++i)
        for (const spr::Frame& f : puffSpr_->s[i].frames) puffGl_[i].push_back(f.w > 0 ? makeTex(f.w, f.h, f.rgba.data(), false) : 0);
}

GLuint GpuWorld::meshTexture(const mdl::Texture& t) {
    uint32_t h = 2166136261u; const size_t n = t.rgba.size();
    for (size_t i = 0; i < 64 && n; ++i) { h ^= t.rgba[(i * 2654435761u) % n]; h *= 16777619u; }
    const TexKey key{t.rgba.data(), t.width, t.height, h};
    auto it = meshTex_.find(key);
    if (it != meshTex_.end()) return it->second;
    if (meshTex_.size() > 512) { for (auto& kv : meshTex_) DeleteTextures(1, &kv.second); meshTex_.clear(); }   // weapon swaps: bounded cache
    const GLuint g = (t.width > 0 && t.height > 0) ? makeTex(t.width, t.height, t.rgba.data(), false, true) : 0;
    meshTex_[key] = g;
    return g;
}

// meshTexture() hashes the pixels to notice a changed texture at the same address; within one frame that cannot happen, so resolve each once.
GLuint GpuWorld::meshTextureCached(const mdl::Texture& t) {
    for (const TexMemo& m : frameTex_) if (m.p == static_cast<const void*>(t.rgba.data()) && m.w == t.width && m.h == t.height) return m.g;
    const GLuint g = meshTexture(t);
    frameTex_.push_back({t.rgba.data(), t.width, t.height, g});
    return g;
}

void GpuWorld::ensureTarget(int iw, int ih) {
    if (fbo_ && fbW_ == iw && fbH_ == ih) return;
    if (!fbo_) { GenFramebuffers(1, &fbo_); GenRenderbuffers(1, &depthRb_); }
    if (colorTex_) DeleteTextures(1, &colorTex_);
    colorTex_ = makeTex(iw, ih, nullptr, false);
    BindRenderbuffer(RENDERBUFFER, depthRb_); RenderbufferStorage(RENDERBUFFER, DEPTH24_STENCIL8, iw, ih);
    BindFramebuffer(FRAMEBUFFER, fbo_);
    FramebufferTexture2D(FRAMEBUFFER, COLOR_ATTACHMENT0, TEXTURE_2D, colorTex_, 0);
    FramebufferRenderbuffer(FRAMEBUFFER, DEPTH_STENCIL_ATTACHMENT, RENDERBUFFER, depthRb_);
    if (CheckFramebufferStatus(FRAMEBUFFER) != FRAMEBUFFER_COMPLETE) SDL_Log("gpu_world: framebuffer incomplete");
    fbW_ = iw; fbH_ = ih;
}

// ---------------------------------------------------------------- per frame
FrameStats GpuWorld::render(const wr::Camera& cam, int outW, int outH, int iw, int ih,
                            const std::vector<decal::Instance>* decals, const std::vector<puff::Instance>* puffs,
                            const std::vector<MeshItem>& items) {
    FrameStats fs;
    if (!ready_ || iw <= 0 || ih <= 0) return fs;
    SavedState st; st.save();
    PixelStorei(UNPACK_ALIGNMENT, 1);
    ActiveTexture(TEXTURE0);
    if (mapDirty_) uploadMap();
    if (hasLm_ && (atlasGamma_ != wr::look().lightGamma || atlasBright_ != wr::look().lightBright)) uploadAtlas();
    if (skyDirty_) uploadSky();
    if (decalDirty_) uploadDecals();
    if (puffDirty_) uploadPuffs();
    ensureTarget(iw, ih);

    float VP[16], f[3], r[3], u[3], Fx;
    viewProj(cam, float(iw) / float(ih), 2.f, far_, VP, f, r, u, &Fx);
    const float Fy = Fx * float(iw) / float(ih);

    BindFramebuffer(FRAMEBUFFER, fbo_);
    Viewport(0, 0, iw, ih);
    Disable(SCISSOR_TEST); Disable(CULL_FACE); Disable(BLEND); Disable(STENCIL_TEST);
    ColorMask(1, 1, 1, 1); DepthMask(1); StencilMask(0xFF);
    ClearColor(0, 0, 0, 1); ClearStencil(0);
    Clear(COLOR_BUFFER_BIT | DEPTH_BUFFER_BIT | STENCIL_BUFFER_BIT);
    Enable(DEPTH_TEST); DepthFunc(LESS);

    // 1. map: BVH + frustum + software-occlusion culling picks the visible (texture, leaf) runs; they are drawn through one dynamic
    //    index buffer, one indexed draw per texture.
    const bool cullOn = map_ && cull_.built() && cullFrustum_;
    frameTex_.clear();
    if (map_ && cull_.built()) {
        const wr::Look& lk = wr::look();
        wc::WorldCull::Options co; co.frustum = cullFrustum_; co.occlusion = cullOcclusion_ && cullFrustum_; co.nearZ = 2.f;
        co.occW = 128; co.occH = std::max(8, int(128.f * float(ih) / float(iw) + 0.5f));
        cull_.cull(VP, cam.eye, co);
        const wc::Stats& cs = cull_.stats();
        fs.mapTris = cs.trisVisible; fs.mapTrisTotal = cs.trisTotal; fs.leavesDrawn = cs.leavesVisible; fs.leavesTotal = cs.leavesTotal; fs.leavesFrustum = cs.leavesFrustum;
        struct Dr { int tex; size_t firstIdx; int count; }; std::vector<Dr> draws;
        idx32_.clear(); idx16buf_.clear();
        for (int t = 0; t < cull_.numTextures(); ++t) {
            const size_t start = idx16_ ? idx16buf_.size() : idx32_.size();
            for (const wc::Run* r = cull_.runsBegin(t); r != cull_.runsEnd(t); ++r) {
                const uint32_t v0 = r->first * 3u, v1 = (r->first + r->count) * 3u;
                if (idx16_) for (uint32_t v = v0; v < v1; ++v) idx16buf_.push_back(uint16_t(v));
                else for (uint32_t v = v0; v < v1; ++v) idx32_.push_back(v);
            }
            const size_t end = idx16_ ? idx16buf_.size() : idx32_.size();
            if (end > start) draws.push_back({t, start, int(end - start)});
        }
        if (!draws.empty()) {
            UseProgram(world_.id);
            UniformMatrix4fv(world_.u("uVP"), 1, 0, VP);
            Uniform1i(world_.u("uTex"), 0); Uniform1i(world_.u("uLm"), 1);
            Uniform3f(world_.u("uEye"), cam.eye[0], cam.eye[1], cam.eye[2]);
            const int useLm = (lk.lightmaps && hasLm_ && atlas_) ? 1 : 0;
            Uniform1i(world_.u("uUseLm"), useLm);
            const float Ll = std::sqrt(0.42f*0.42f + 0.30f*0.30f + 0.86f*0.86f);
            Uniform3f(world_.u("uSun"), 0.42f / Ll, 0.30f / Ll, 0.86f / Ll);
            Uniform4f(world_.u("uDl"), dlPos_[0], dlPos_[1], dlPos_[2], dlRadius_); Uniform3f(world_.u("uDlCol"), dlCol_[0], dlCol_[1], dlCol_[2]);
            if (useLm) { Uniform2f(world_.u("uAtlasInv"), 1.f / atlasW_, 1.f / atlasH_); ActiveTexture(TEXTURE0 + 1); BindTexture(TEXTURE_2D, atlas_); ActiveTexture(TEXTURE0); }
            BindVertexArray(vaoWorld_); BindBuffer(ELEMENT_ARRAY_BUFFER, eboWorld_);
            const size_t isz = idx16_ ? sizeof(uint16_t) : sizeof(uint32_t), total = idx16_ ? idx16buf_.size() : idx32_.size();
            BufferData(ELEMENT_ARRAY_BUFFER, GLsizeiptr(total * isz), idx16_ ? static_cast<const void*>(idx16buf_.data()) : static_cast<const void*>(idx32_.data()), STREAM_DRAW);
            for (const Dr& d : draws) {
                BindTexture(TEXTURE_2D, mapTex_[size_t(d.tex) < mapTex_.size() ? size_t(d.tex) : 0]);
                DrawElements(TRIANGLES, d.count, idx16_ ? UNSIGNED_SHORT : UNSIGNED_INT, reinterpret_cast<const void*>(d.firstIdx * isz)); ++fs.drawCalls;
            }
        }
    }

    auto dot = [](const float* a, const float* b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; };
    // visible test for a dynamic object's bounding box (frustum + the occlusion buffer the map pass just filled)
    auto boxSeen = [&](const float c[3], float rad) {
        if (!cullOn) return true;
        const float mn[3] = {c[0] - rad, c[1] - rad, c[2] - rad}, mx[3] = {c[0] + rad, c[1] + rad, c[2] + rad};
        return cull_.boxVisible(mn, mx);
    };
    // 2. decals (stencil two-pass depth window, see kDecalVS)
    if (decals && !decals->empty() && map_) {
        std::vector<float>& v = scratch_; v.clear();
        int first[decal::kSlots + 1] = {};
        for (int var = 0; var < decal::kSlots; ++var) {
            first[var] = int(v.size() / 5);
            const decal::Texture* tx = decalTex_ ? decalTex_->slot(var) : nullptr;
            if (!tx || !decalGl_[var]) continue;
            for (const decal::Instance& d : *decals) {
                if (((d.variant % decal::kSlots) + decal::kSlots) % decal::kSlots != var) continue;
                const float e[3] = {cam.eye[0] - d.pos[0], cam.eye[1] - d.pos[1], cam.eye[2] - d.pos[2]};
                if (dot(d.n, e) <= 0.01f) continue;
                if (!boxSeen(d.pos, std::max(tx->w, tx->h) * decal::kUnitsPerTexel * 0.75f + 1.f)) { ++fs.decalsCulled; continue; }
                const float ref[3] = {std::fabs(d.n[2]) > 0.9f ? 1.f : 0.f, 0.f, std::fabs(d.n[2]) > 0.9f ? 0.f : 1.f};
                float T[3] = {ref[1]*d.n[2] - ref[2]*d.n[1], ref[2]*d.n[0] - ref[0]*d.n[2], ref[0]*d.n[1] - ref[1]*d.n[0]};
                const float tl = std::sqrt(dot(T, T)); if (tl < 1e-6f) continue;
                for (float& c : T) c /= tl;
                const float B0[3] = {d.n[1]*T[2] - d.n[2]*T[1], d.n[2]*T[0] - d.n[0]*T[2], d.n[0]*T[1] - d.n[1]*T[0]};
                const float cr = std::cos(d.roll), sr = std::sin(d.roll);
                float Tr[3], Br[3];
                for (int i = 0; i < 3; ++i) { Tr[i] = T[i]*cr + B0[i]*sr; Br[i] = -T[i]*sr + B0[i]*cr; }
                const float hw = tx->w * decal::kUnitsPerTexel * 0.5f, hh = tx->h * decal::kUnitsPerTexel * 0.5f;
                static const int corner[6] = {0, 1, 3, 0, 3, 2};
                for (int c : corner) {
                    const float sa = (c & 1) ? hw : -hw, sb = (c & 2) ? hh : -hh;
                    v.push_back(d.pos[0] + Tr[0]*sa + Br[0]*sb); v.push_back(d.pos[1] + Tr[1]*sa + Br[1]*sb); v.push_back(d.pos[2] + Tr[2]*sa + Br[2]*sb);
                    v.push_back((c & 1) ? 1.f : 0.f); v.push_back((c & 2) ? 0.f : 1.f);   // image row 0 is the +B side
                }
            }
        }
        first[decal::kSlots] = int(v.size() / 5);
        if (!v.empty()) {
            BindVertexArray(vaoStream_); BindBuffer(ARRAY_BUFFER, vboStream_);
            BufferData(ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), STREAM_DRAW);
            UseProgram(decal_.id);
            UniformMatrix4fv(decal_.u("uVP"), 1, 0, VP); Uniform3f(decal_.u("uEye"), cam.eye[0], cam.eye[1], cam.eye[2]); Uniform1i(decal_.u("uTex"), 0);
            DepthMask(0); Enable(STENCIL_TEST);
            for (int var = 0; var < decal::kSlots; ++var) {
                const int n = first[var + 1] - first[var];
                if (!n) continue;
                BindTexture(TEXTURE_2D, decalGl_[var]);
                // pass 1: pulled toward the eye; the world must not be in front -> stencil 1, no colour
                ColorMask(0, 0, 0, 0); DepthFunc(LEQUAL); Uniform1f(decal_.u("uSign"), -1.f);
                StencilFunc(ALWAYS, 1, 0xFF); StencilOp(KEEP, KEEP, REPLACE);
                DrawArrays(TRIANGLES, first[var], n);
                // pass 2: pushed away; the world must not be behind it either -> blend, clear the stencil again
                ColorMask(1, 1, 1, 1); DepthFunc(GEQUAL); Uniform1f(decal_.u("uSign"), 1.f);
                StencilFunc(EQUAL, 1, 0xFF); StencilOp(KEEP, ZERO, ZERO);
                Enable(BLEND); BlendFuncSeparate(SRC_ALPHA, ONE_MINUS_SRC_ALPHA, ZERO, ONE);
                DrawArrays(TRIANGLES, first[var], n);
                Disable(BLEND);
                fs.drawCalls += 2;
            }
            Disable(STENCIL_TEST); DepthMask(1); DepthFunc(LESS);
        }
    }

    // 3. skinned models: players (opaque) then casings (fading -> blended, far to near)
    std::vector<const MeshItem*> vis;                          // what survives culling: bounded items are tested against frustum + occlusion
    vis.reserve(items.size());
    for (const MeshItem& it : items) {
        if (!it.mesh || it.mesh->verts.empty() || !it.tex) continue;
        if (it.radius > 0.f && !boxSeen(it.pos, it.radius)) { ++fs.itemsCulled; continue; }
        vis.push_back(&it);
    }
    if (!vis.empty()) {
        // each distinct mesh uploaded once per frame (all actors of one player model share one skinned mesh)
        std::vector<const mdl::MeshBuffer*> meshes; std::vector<int> base;
        size_t total = 0;
        for (const MeshItem* it : vis) {
            if (std::find(meshes.begin(), meshes.end(), it->mesh) == meshes.end()) { meshes.push_back(it->mesh); base.push_back(int(total)); total += it->mesh->verts.size(); }
        }
        if (total) {
            BindVertexArray(vaoMesh_); BindBuffer(ARRAY_BUFFER, vboMesh_);
            BufferData(ARRAY_BUFFER, GLsizeiptr(total * sizeof(mdl::DrawVertex)), nullptr, STREAM_DRAW);
            for (size_t i = 0; i < meshes.size(); ++i)
                BufferSubData(ARRAY_BUFFER, GLintptr(size_t(base[i]) * sizeof(mdl::DrawVertex)), GLsizeiptr(meshes[i]->verts.size() * sizeof(mdl::DrawVertex)), meshes[i]->verts.data());
            fs.meshVerts = int(total);
            UseProgram(mesh_.id);
            UniformMatrix4fv(mesh_.u("uVP"), 1, 0, VP); Uniform1i(mesh_.u("uTex"), 0);
            // viewmodel_math's light: camera-space (0.35 fwd, 0.15 left, 0.9 up)
            float L[3]; for (int i = 0; i < 3; ++i) L[i] = 0.35f * f[i] - 0.15f * r[i] + 0.9f * u[i];
            const float Ln = std::sqrt(dot(L, L)); Uniform3f(mesh_.u("uL"), L[0] / Ln, L[1] / Ln, L[2] / Ln);
            Uniform3f(mesh_.u("uCamR"), r[0], r[1], r[2]); Uniform3f(mesh_.u("uCamU"), u[0], u[1], u[2]);
            Uniform4f(mesh_.u("uDl"), dlPos_[0], dlPos_[1], dlPos_[2], dlRadius_); Uniform3f(mesh_.u("uDlCol"), dlCol_[0], dlCol_[1], dlCol_[2]);
            std::vector<const MeshItem*>& order = vis;
            auto depthOf = [&](const MeshItem* it) { const float d[3] = {it->pos[0] - cam.eye[0], it->pos[1] - cam.eye[1], it->pos[2] - cam.eye[2]}; return dot(f, d); };
            std::stable_sort(order.begin(), order.end(), [&](const MeshItem* a, const MeshItem* b) {
                const bool ta = a->alpha < 1.f, tb = b->alpha < 1.f;
                if (ta != tb) return tb;                     // opaque first
                return ta && depthOf(a) > depthOf(b);        // translucent far -> near
            });
            GLuint lastTex = ~0u;
            auto texFlags = [](const MeshItem* it, const mdl::DrawBatch& b) { return (*it->tex)[size_t(b.texture)].flags; };
            auto setItem = [&](const MeshItem* it) {
                const float ax[9] = {it->axis[0][0], it->axis[0][1], it->axis[0][2], it->axis[1][0], it->axis[1][1], it->axis[1][2], it->axis[2][0], it->axis[2][1], it->axis[2][2]};
                Uniform3f(ml_.origin, it->pos[0], it->pos[1], it->pos[2]);
                Uniform3f(ml_.light, it->light[0], it->light[1], it->light[2]);
                Uniform1f(ml_.alpha, it->alpha); Uniform1i(ml_.lambert, it->lambert ? 1 : 0);
                UniformMatrix3fv(ml_.axis, 1, 0, ax);
            };
            auto drawBatches = [&](const MeshItem* it, bool additive) {
                const int b0 = base[size_t(std::find(meshes.begin(), meshes.end(), it->mesh) - meshes.begin())];
                for (const mdl::DrawBatch& b : it->mesh->batches) {
                    if (b.texture < 0 || size_t(b.texture) >= it->tex->size() || !b.count) continue;
                    const int tf = texFlags(it, b);
                    if (((tf & mdl::NF_ADDITIVE) != 0) != additive) continue;
                    const GLuint g = meshTextureCached((*it->tex)[size_t(b.texture)]);
                    if (g != lastTex) { BindTexture(TEXTURE_2D, g); lastTex = g; }
                    Uniform1i(ml_.flags, ((tf & mdl::NF_CHROME) ? 2 : 0) | ((tf & mdl::NF_FULLBRIGHT) ? 4 : 0));
                    DrawArrays(TRIANGLES, b0 + int(b.first), int(b.count)); ++fs.drawCalls;
                }
            };
            // pass A: opaque / fading items, additive batches left out
            bool blendOn = false;
            for (const MeshItem* it : order) {
                setItem(it);
                const bool wantBlend = it->alpha < 1.f;
                if (wantBlend != blendOn) { if (wantBlend) { Enable(BLEND); BlendFuncSeparate(SRC_ALPHA, ONE_MINUS_SRC_ALPHA, ZERO, ONE); } else Disable(BLEND); blendOn = wantBlend; }
                drawBatches(it, false);
            }
            // pass B: additive batches (GoldSrc kRenderTransAdd textures: muzzle glow, lenses, ...) on top: colour added, no depth write,
            // item alpha scales the strength. Addition does not care about order, so the sort stays as it was.
            bool anyAdd = false;
            for (const MeshItem* it : order) for (const mdl::DrawBatch& b : it->mesh->batches)
                if (b.count && b.texture >= 0 && size_t(b.texture) < it->tex->size() && (texFlags(it, b) & mdl::NF_ADDITIVE)) { anyAdd = true; break; }
            if (anyAdd) {
                Enable(BLEND); BlendFuncSeparate(SRC_ALPHA, ONE, ZERO, ONE); DepthMask(0);
                for (const MeshItem* it : order) { setItem(it); drawBatches(it, true); }
                DepthMask(1);
            }
            Disable(BLEND);
        }
    }

    // 4. sky behind everything (depth 1, no depth write)
    {
        DepthFunc(LEQUAL); DepthMask(0);
        UseProgram(sky_p_.id); BindVertexArray(vaoEmpty_);
        const bool has = skyTex_ != 0;
        Uniform1i(sky_p_.u("uHasSky"), has ? 1 : 0); Uniform1i(sky_p_.u("uSky"), 0);
        if (has) BindTexture(TEXTURE_2D_ARRAY, skyTex_);
        Uniform3f(sky_p_.u("uF"), f[0], f[1], f[2]); Uniform3f(sky_p_.u("uR"), r[0], r[1], r[2]); Uniform3f(sky_p_.u("uU"), u[0], u[1], u[2]);
        Uniform2f(sky_p_.u("uInvF"), 1.f / Fx, 1.f / Fy);
        const uint8_t* fl = map_ ? map_->sky() : nullptr;
        Uniform3f(sky_p_.u("uFlat"), fl ? fl[0] / 255.f : 0.59f, fl ? fl[1] / 255.f : 0.67f, fl ? fl[2] / 255.f : 0.77f);
        DrawArrays(TRIANGLES, 0, 3); ++fs.drawCalls;
        if (has) BindTexture(TEXTURE_2D_ARRAY, 0);
    }

    // 5. smoke puffs: additive camera-facing quads, depth-tested, no depth write. Additive blending does not care about order, so the
    //    quads are sorted by texture and every run of one texture is a single draw call.
    if (puffs && !puffs->empty() && puffSpr_) {
        struct Q { GLuint tex; float v[30]; float dist; }; std::vector<Q> qs[3], dk; qs[0].reserve(puffs->size());
        for (const puff::Instance& p : *puffs) {
            const int var = int(unsigned(p.variant) % puff::kVariants);
            const spr::Sprite& s = puffSpr_->s[var];
            const int n = puff::frameOf(p);
            if (n < 0 || n >= int(s.frames.size()) || size_t(n) >= puffGl_[var].size() || !puffGl_[var][size_t(n)]) continue;
            const spr::Frame& fr = s.frames[size_t(n)];
            const float d[3] = {p.pos[0] - cam.eye[0], p.pos[1] - cam.eye[1], p.pos[2] - cam.eye[2]};
            if (dot(f, d) < 4.f) continue;
            const float k = puff::kScale * p.scale;
            const float ext = std::max({std::fabs(float(fr.ox)), std::fabs(float(fr.ox + fr.w)), std::fabs(float(fr.oy)), std::fabs(float(fr.oy - fr.h))}) * k;
            if (!boxSeen(p.pos, ext + 1.f)) { ++fs.puffsCulled; continue; }
            static const int corner[6] = {0, 1, 3, 0, 3, 2};
            Q q; q.tex = puffGl_[var][size_t(n)]; q.dist = dot(f, d); int o = 0;
            for (int c : corner) {
                const float x = (c & 1) ? float(fr.w) : 0.f, y = (c & 2) ? float(fr.h) : 0.f;
                const float a = (fr.ox + x) * k, b = (fr.oy - y) * k;
                for (int i = 0; i < 3; ++i) q.v[o++] = p.pos[i] + r[i] * a + u[i] * b;
                q.v[o++] = x / fr.w; q.v[o++] = y / fr.h;
            }
            (p.dark ? dk : qs[unsigned(p.fire) % 3u]).push_back(q);
        }
        for (int kind = 0; kind < 3; ++kind) {       // additive: plain smoke, then fireball (orange), then hot core
            std::vector<Q>& add = qs[kind];
            if (add.empty()) continue;
            std::stable_sort(add.begin(), add.end(), [](const Q& a, const Q& b) { return a.tex < b.tex; });
            std::vector<float>& v = scratch_; v.clear(); v.reserve(add.size() * 30);
            for (const Q& q : add) v.insert(v.end(), q.v, q.v + 30);
            BindVertexArray(vaoStream_); BindBuffer(ARRAY_BUFFER, vboStream_);
            BufferData(ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), STREAM_DRAW);
            UseProgram(puff_.id); UniformMatrix4fv(puff_.u("uVP"), 1, 0, VP); Uniform1i(puff_.u("uTex"), 0);
            Uniform1f(puff_.u("uGain"), puff::kFireGain[kind]); Uniform1f(puff_.u("uDark"), 0.f);
            Uniform3f(puff_.u("uTint"), puff::kFireTint[kind][0], puff::kFireTint[kind][1], puff::kFireTint[kind][2]);
            Enable(BLEND); BlendFuncSeparate(ONE, ONE, ZERO, ONE); DepthFunc(LEQUAL); DepthMask(0);
            for (size_t i = 0; i < add.size();) {
                size_t j = i; while (j < add.size() && add[j].tex == add[i].tex) ++j;
                BindTexture(TEXTURE_2D, add[i].tex); DrawArrays(TRIANGLES, int(i * 6), int((j - i) * 6)); ++fs.drawCalls;
                i = j;
            }
            Disable(BLEND);
        }
        if (!dk.empty()) {   // smoke grenade clouds: alpha blended, so far to near
            std::stable_sort(dk.begin(), dk.end(), [](const Q& a, const Q& b) { return a.dist > b.dist; });
            std::vector<float>& v = scratch_; v.clear(); v.reserve(dk.size() * 30);
            for (const Q& q : dk) v.insert(v.end(), q.v, q.v + 30);
            BindVertexArray(vaoStream_); BindBuffer(ARRAY_BUFFER, vboStream_);
            BufferData(ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), STREAM_DRAW);
            UseProgram(puff_.id); UniformMatrix4fv(puff_.u("uVP"), 1, 0, VP); Uniform1i(puff_.u("uTex"), 0);
            Uniform1f(puff_.u("uGain"), puff::kDarkGain); Uniform1f(puff_.u("uDark"), 1.f);
            Uniform3f(puff_.u("uTint"), puff::kDarkTint[0], puff::kDarkTint[1], puff::kDarkTint[2]);
            Enable(BLEND); BlendFuncSeparate(SRC_ALPHA, ONE_MINUS_SRC_ALPHA, ZERO, ONE); DepthFunc(LEQUAL); DepthMask(0);
            for (size_t i = 0; i < dk.size();) {
                size_t j = i; while (j < dk.size() && dk[j].tex == dk[i].tex) ++j;
                BindTexture(TEXTURE_2D, dk[i].tex); DrawArrays(TRIANGLES, int(i * 6), int((j - i) * 6)); ++fs.drawCalls;
                i = j;
            }
            Disable(BLEND);
        }
    }

    // 6. upscale + tone onto the framebuffer SDL was drawing into
    BindFramebuffer(DRAW_FRAMEBUFFER, GLuint(st.drawFb));
    Viewport(outX_, outY_, outW, outH);
    Disable(DEPTH_TEST); DepthMask(0);
    UseProgram(post_.id); BindVertexArray(vaoEmpty_);
    BindTexture(TEXTURE_2D, colorTex_); Uniform1i(post_.u("uTex"), 0);
    const wr::Look& lk = wr::look();
    Uniform3f(post_.u("uTone"), std::max(0.1f, lk.gamma), lk.bright, lk.contrast);
    DrawArrays(TRIANGLES, 0, 3); ++fs.drawCalls;

    st.restore();
    return fs;
}

bool GpuWorld::drawViewModel(const std::vector<vm::STri>& tris, const std::vector<mdl::Texture>& tex, int w, int h, const float tint[3]) {
    if (!ready_ || w <= 0 || h <= 0) return false;
    SavedState st; st.save();
    PixelStorei(UNPACK_ALIGNMENT, 1);
    PixelStorei(0x0CF2 /* GL_UNPACK_ROW_LENGTH */, 0);             // SDL's desktop GL renderer leaves it set after its own uploads
    ActiveTexture(TEXTURE0);

    if (!gunFbo_) {
        GenFramebuffers(1, &gunFbo_); GenRenderbuffers(1, &gunDepth_);
        GenVertexArrays(1, &gunVao_); GenBuffers(1, &gunVbo_);
        BindVertexArray(gunVao_); BindBuffer(ARRAY_BUFFER, gunVbo_);
        EnableVertexAttribArray(0); VertexAttribPointer(0, 3, FLOAT, 0, 6 * sizeof(float), nullptr);
        EnableVertexAttribArray(1); VertexAttribPointer(1, 3, FLOAT, 0, 6 * sizeof(float), reinterpret_cast<const void*>(3 * sizeof(float)));
    }
    if (w != gunW_ || h != gunH_) {
        if (gunColor_) DeleteTextures(1, &gunColor_);
        gunColor_ = makeTex(w, h, nullptr, false);
        BindRenderbuffer(RENDERBUFFER, gunDepth_); RenderbufferStorage(RENDERBUFFER, DEPTH24_STENCIL8, w, h);
        BindFramebuffer(FRAMEBUFFER, gunFbo_);
        FramebufferTexture2D(FRAMEBUFFER, COLOR_ATTACHMENT0, TEXTURE_2D, gunColor_, 0);
        FramebufferRenderbuffer(FRAMEBUFFER, DEPTH_STENCIL_ATTACHMENT, RENDERBUFFER, gunDepth_);
        if (CheckFramebufferStatus(FRAMEBUFFER) != FRAMEBUFFER_COMPLETE) { SDL_Log("gpu_world: viewmodel framebuffer incomplete"); st.restore(); return false; }
        gunW_ = w; gunH_ = h;
    }

    // one vertex stream, split into runs of one texture: opaque first, additive after
    struct Run { int tex; bool add; int first, count; };
    std::vector<Run> runs; std::vector<float>& v = scratch_; v.clear(); v.reserve(tris.size() * 18);
    for (int pass = 0; pass < 2; ++pass)
        for (const vm::STri& t : tris) {
            if (t.tex < 0 || t.tex >= int(tex.size())) continue;
            const bool add = (tex[size_t(t.tex)].flags & mdl::NF_ADDITIVE) != 0;
            if (add != (pass == 1)) continue;
            if (runs.empty() || runs.back().tex != t.tex || runs.back().add != add) runs.push_back({t.tex, add, int(v.size() / 6), 0});
            for (int k = 0; k < 3; ++k) v.insert(v.end(), {t.v[k].x, t.v[k].y, t.v[k].depth, t.v[k].u, t.v[k].v, t.v[k].shade});
            runs.back().count += 3;
        }

    BindFramebuffer(FRAMEBUFFER, gunFbo_);
    Viewport(0, 0, w, h);
    Disable(SCISSOR_TEST); Disable(CULL_FACE); Disable(BLEND); Disable(STENCIL_TEST);
    ColorMask(1, 1, 1, 1); DepthMask(1);
    ClearColor(0, 0, 0, 0); Clear(COLOR_BUFFER_BIT | DEPTH_BUFFER_BIT);
    Enable(DEPTH_TEST); DepthFunc(LESS);

    UseProgram(gun_.id); Uniform1i(gun_.u("uTex"), 0);
    Uniform2f(gun_.u("uScreen"), float(w), float(h)); Uniform3f(gun_.u("uTint"), tint[0], tint[1], tint[2]);
    BindVertexArray(gunVao_); BindBuffer(ARRAY_BUFFER, gunVbo_);
    BufferData(ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), STREAM_DRAW);
    for (const Run& r : runs) {
        if (r.add) { Enable(BLEND); BlendFuncSeparate(ONE, ONE, ZERO, ONE); DepthMask(0); }
        Uniform1f(gun_.u("uAlpha"), r.add ? 0.f : 1.f);
        BindTexture(TEXTURE_2D, meshTexture(tex[size_t(r.tex)]));
        DrawArrays(TRIANGLES, r.first, r.count);
    }

    // composite over SDL's framebuffer
    BindFramebuffer(DRAW_FRAMEBUFFER, GLuint(st.drawFb));
    Viewport(0, 0, w, h);
    Disable(DEPTH_TEST); DepthMask(0);
    Enable(BLEND); BlendFuncSeparate(ONE, ONE_MINUS_SRC_ALPHA, ZERO, ONE);
    UseProgram(gunPost_.id); BindVertexArray(vaoEmpty_);
    BindTexture(TEXTURE_2D, gunColor_); Uniform1i(gunPost_.u("uTex"), 0);
    DrawArrays(TRIANGLES, 0, 3);

    st.restore();
    return true;
}

} // namespace gw
