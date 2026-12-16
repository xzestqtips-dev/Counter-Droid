#pragma once
// GPU (OpenGL 3.0 / GLES 3.0) replacement for the CPU rasteriser in world_raster.cpp + player_view's triangle filler.
//
// Work split:
//   CPU  gameplay, 100 Hz movement, weapon logic, animation + skinning (mdl buildMesh), culling of whole actors,
//        per-frame lists (decals, puffs, casings, actors) - all small, branchy work the CPU is good at.
//   GPU  every pixel: map triangles (perspective-correct textures, baked lightmaps with the light-gamma curve, masked
//        textures), skybox, bullet-hole decals (two-sided depth clip via stencil), smoke puffs, third-person players,
//        shell casings, the final tone pass (gamma / contrast / brightness) and the nearest-filter upscale.
// Static data (map vertex buffer, textures, lightmap atlas) is uploaded once; per frame only the camera, a few small
// vertex streams and the skinned model vertices are sent.
//
// It draws into SDL's own GL context, between SDL_FlushRenderer and the next SDL draw, and restores every bit of GL
// state it touches, so SDL's 2D renderer (HUD, menus, touch controls, viewmodel) keeps working unchanged on top.
// Same look as the CPU path: low internal resolution (360 lines), nearest upscale, no texture filtering.
#include <cstdint>
#include <functional>
#include <string>
#include <initializer_list>
#include <unordered_map>
#include <vector>
#include "map/map.h"
#include "render/decal.h"
#include "render/gl_api.h"
#include "render/mdl.h"
#include "render/puff.h"
#include "render/skybox.h"
#include "render/viewmodel_math.h"
#include "render/world_cull.h"
#include "render/world_raster.h"

namespace gw {

// One skinned model to draw: model-space mesh, placed with axis (columns = model x, y, z in world) + pos.
struct MeshItem {
    const mdl::MeshBuffer* mesh = nullptr;
    const std::vector<mdl::Texture>* tex = nullptr;
    float axis[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};   // axis[c] = world direction of model axis c
    float pos[3] = {0, 0, 0};
    float light[3] = {1, 1, 1};
    float alpha = 1.f;
    bool lambert = false;                                  // true: viewmodel-style directional shade (casings)
    float radius = 0.f;                                    // > 0: bounding radius around pos; the item is frustum / occlusion culled with it (0 = always drawn)
};

struct FrameStats {
    int drawCalls = 0, mapTris = 0, meshVerts = 0;
    int mapTrisTotal = 0, leavesDrawn = 0, leavesTotal = 0, leavesFrustum = 0;   // world culling
    int itemsCulled = 0, decalsCulled = 0, puffsCulled = 0;                       // dynamic objects dropped before drawing
};

class GpuWorld {
public:
    // Needs the GL context current (call right after SDL created its GL renderer). On failure *why says why and the
    // engine keeps the CPU rasteriser.
    bool init(char* why, size_t whyLen);
    bool ready() const { return ready_; }
    void shutdown();

    // Data sources; uploaded lazily on the next render (inside the state save/restore), re-uploaded when they change.
    void setMap(const map::Map* m) { if (m != map_) { map_ = m; mapDirty_ = true; } }
    void setCulling(bool frustum, bool occlusion) { cullFrustum_ = frustum; cullOcclusion_ = occlusion; }   // default on / on
    void markMapDirty() { mapDirty_ = true; }   // the Map object was reloaded in place (same address): upload it again
    void setSky(const wr::Skybox* s) { sky_ = s; skyDirty_ = true; }
    void setDecalTextures(const decal::Textures* d) { decalTex_ = d; decalDirty_ = true; }
    // One dynamic point light (muzzle flash): Quake-style linear falloff to `radius`, lights the map and the skinned models. radius <= 0 = off.
    void setDlight(const float pos[3], float radius, const float rgb[3]) { for (int i = 0; i < 3; ++i) { dlPos_[i] = pos[i]; dlCol_[i] = rgb[i]; } dlRadius_ = radius; }
    void setPuffSprites(const puff::Sprites* p) { puffSpr_ = p; puffDirty_ = true; }

    void setOutputOrigin(int x, int y) { outX_ = x; outY_ = y; }   // where the picture lands inside the framebuffer (pillar / letter box); default 0,0
    // Renders the world at iw x ih and scales it onto the currently bound framebuffer at outW x outH.
    FrameStats render(const wr::Camera& cam, int outW, int outH, int iw, int ih,
                      const std::vector<decal::Instance>* decals, const std::vector<puff::Instance>* puffs,
                      const std::vector<MeshItem>& items);
    // First-person gun: screen-space triangles (already placed, clipped and lit by vm::project) with their own depth buffer,
    // blended over whatever SDL has drawn so far. w x h = SDL output size. false = not available, use the CPU rasteriser.
    bool drawViewModel(const std::vector<vm::STri>& tris, const std::vector<mdl::Texture>& tex, int w, int h, const float tint[3]);
private:
    struct Prog { gl::GLuint id = 0; std::unordered_map<std::string, gl::GLint> loc; gl::GLint u(const char* n); };
    Prog gun_, gunPost_;
    gl::GLuint gunVao_ = 0, gunVbo_ = 0, gunFbo_ = 0, gunColor_ = 0, gunDepth_ = 0; int gunW_ = 0, gunH_ = 0;
    int outX_ = 0, outY_ = 0;
    float dlPos_[3] = {0, 0, 0}, dlCol_[3] = {1, 1, 1}, dlRadius_ = 0.f;
    // Real-time sun: one directional light with a shadow map (map + player models cast, both receive). Active on maps without a
    // baked lightmap (or with CS16_SUN=1); CS16_SUN=0 turns it off. CS16_SHADOW_SIZE (2048) and CS16_SHADOW_RANGE (1600 units around the view) tune it.
    Prog shadowWorld_, shadowMesh_;
    gl::GLuint shFbo_ = 0, shTex_ = 0; int shSize_ = 0; bool shadowOk_ = true;
    struct ShadowRun { int tex; uint32_t first, count; bool masked; }; std::vector<ShadowRun> shRuns_;   // solid map triangles, per texture, in vertex-buffer order
    struct Shadow { bool on = false; float lvp[16] = {}; float texel = 0, normalOff = 0, bias = 0, minLight = 0.5f; } sh_;
    bool ensureShadow();
    void shadowPass(const wr::Camera& cam, const float f[3], const std::vector<MeshItem>& items);
    bool build(Prog& p, const char* vs, const char* fs, std::initializer_list<const char*> attribs);
    void uploadMap();
    void uploadAtlas();
    void uploadSky();
    void uploadDecals();
    void uploadPuffs();
    void ensureTarget(int iw, int ih);
    gl::GLuint meshTexture(const mdl::Texture& t);
    gl::GLuint meshTextureCached(const mdl::Texture& t);

    bool ready_ = false, es_ = false;
    gl::GLint maxTex_ = 2048;
    Prog world_, sky_p_, decal_, puff_, mesh_, post_;
    gl::GLuint vaoWorld_ = 0, vboWorld_ = 0, vaoStream_ = 0, vboStream_ = 0, vaoMesh_ = 0, vboMesh_ = 0, vaoEmpty_ = 0;
    gl::GLuint fbo_ = 0, colorTex_ = 0, depthRb_ = 0; int fbW_ = 0, fbH_ = 0;
    // map
    const map::Map* map_ = nullptr; bool mapDirty_ = false;
    std::vector<gl::GLuint> mapTex_; int mapTris_ = 0;
    wc::WorldCull cull_; bool cullFrustum_ = true, cullOcclusion_ = true;
    gl::GLuint eboWorld_ = 0; bool idx16_ = true; std::vector<uint32_t> idx32_; std::vector<uint16_t> idx16buf_;
    struct MeshLoc { gl::GLint origin = -1, light = -1, alpha = -1, lambert = -1, axis = -1, flags = -1; } ml_;   // per-item uniforms, resolved once
    struct TexMemo { const void* p; int w, h; gl::GLuint g; }; std::vector<TexMemo> frameTex_;     // mesh textures resolved this frame
    gl::GLuint atlas_ = 0; int atlasW_ = 0, atlasH_ = 0; float atlasGamma_ = -1, atlasBright_ = -1; bool hasLm_ = false;
    struct Block { int x, y; }; std::vector<Block> lmBlock_;    // per original triangle index
    std::vector<uint32_t> order_;                           // sorted position -> original triangle index (from the culler's build)
    float far_ = 8192.f;
    // sky
    const wr::Skybox* sky_ = nullptr; bool skyDirty_ = false; gl::GLuint skyTex_ = 0;
    // decals / puffs
    const decal::Textures* decalTex_ = nullptr; bool decalDirty_ = false; gl::GLuint decalGl_[decal::kSlots] = {};
    const puff::Sprites* puffSpr_ = nullptr; bool puffDirty_ = false; std::vector<gl::GLuint> puffGl_[puff::kVariants];
    // skinned-model textures, keyed by content identity
    struct TexKey { const void* p; int w, h; uint32_t hash; bool operator==(const TexKey& o) const { return p == o.p && w == o.w && h == o.h && hash == o.hash; } };
    struct TexKeyHash { size_t operator()(const TexKey& k) const { return std::hash<const void*>()(k.p) ^ (size_t(k.hash) << 1); } };
    std::unordered_map<TexKey, gl::GLuint, TexKeyHash> meshTex_;
    std::vector<float> scratch_;
};

} // namespace gw
