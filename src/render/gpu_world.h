#pragma once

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

struct MeshItem {
    const mdl::MeshBuffer *mesh = nullptr;
    const std::vector<mdl::Texture> *tex = nullptr;
    float axis[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    float pos[3] = {0, 0, 0};
    float light[3] = {1, 1, 1};
    float alpha = 1.f;
    bool lambert = false;
    float radius = 0.f;
};

struct FrameStats {
    int drawCalls = 0, mapTris = 0, meshVerts = 0;
    int mapTrisTotal = 0, leavesDrawn = 0, leavesTotal = 0, leavesFrustum = 0;
    int itemsCulled = 0, decalsCulled = 0, puffsCulled = 0;
};

class GpuWorld {
public:
    bool init(char *why, size_t whyLen);

    bool ready() const {
        return ready_;
    }

    void shutdown();

    void setMap(const map::Map *m) {
        if (m != map_) {
            map_ = m;
            mapDirty_ = true;
        }
    }

    void setCulling(bool frustum, bool occlusion) {
        cullFrustum_ = frustum;
        cullOcclusion_ = occlusion;
    }

    void markMapDirty() {
        mapDirty_ = true;
    }

    void setSky(const wr::Skybox *s) {
        sky_ = s;
        skyDirty_ = true;
    }

    void setDecalTextures(const decal::Textures *d) {
        decalTex_ = d;
        decalDirty_ = true;
    }

    void setDlight(const float pos[3], float radius, const float rgb[3]) {
        for (int i = 0; i < 3; ++i) {
            dlPos_[i] = pos[i];
            dlCol_[i] = rgb[i];
        }
        dlRadius_ = radius;
    }

    void setPuffSprites(const puff::Sprites *p) {
        puffSpr_ = p;
        puffDirty_ = true;
    }

    void setOutputOrigin(int x, int y) {
        outX_ = x;
        outY_ = y;
    }

    FrameStats render(const wr::Camera &cam,
                      int outW,
                      int outH,
                      int iw,
                      int ih,
                      const std::vector<decal::Instance> *decals,
                      const std::vector<puff::Instance> *puffs,
                      const std::vector<MeshItem> &items);

    bool drawViewModel(const std::vector<vm::STri> &tris,
                       const std::vector<mdl::Texture> &tex,
                       int w,
                       int h,
                       const float tint[3]);

private:
    struct Prog {
        gl::GLuint id = 0;
        std::unordered_map<std::string, gl::GLint> loc;
        gl::GLint u(const char *n);
    };

    Prog gun_, gunPost_;
    gl::GLuint gunVao_ = 0, gunVbo_ = 0, gunFbo_ = 0, gunColor_ = 0, gunDepth_ = 0;
    int gunW_ = 0, gunH_ = 0;
    int outX_ = 0, outY_ = 0;
    float dlPos_[3] = {0, 0, 0}, dlCol_[3] = {1, 1, 1}, dlRadius_ = 0.f;

    Prog shadowWorld_, shadowMesh_;
    gl::GLuint shFbo_ = 0, shTex_ = 0;
    int shSize_ = 0;
    bool shadowOk_ = true;

    struct ShadowRun {
        int tex;
        uint32_t first, count;
        bool masked;
    };

    std::vector<ShadowRun> shRuns_;

    struct Shadow {
        bool on = false;
        float lvp[16] = {};
        float texel = 0, normalOff = 0, bias = 0, minLight = 0.5f;
    } sh_;

    bool ensureShadow();
    void shadowPass(const wr::Camera &cam, const float f[3], const std::vector<MeshItem> &items);
    bool
    build(Prog &p, const char *vs, const char *fs, std::initializer_list<const char *> attribs);
    void uploadMap();
    void uploadAtlas();
    void uploadSky();
    void uploadDecals();
    void uploadPuffs();
    void ensureTarget(int iw, int ih);
    gl::GLuint meshTexture(const mdl::Texture &t);
    gl::GLuint meshTextureCached(const mdl::Texture &t);

    bool ready_ = false, es_ = false;
    gl::GLint maxTex_ = 2048;
    Prog world_, sky_p_, decal_, puff_, mesh_, post_;
    gl::GLuint vaoWorld_ = 0, vboWorld_ = 0, vaoStream_ = 0, vboStream_ = 0, vaoMesh_ = 0,
               vboMesh_ = 0, vaoEmpty_ = 0;
    gl::GLuint fbo_ = 0, colorTex_ = 0, depthRb_ = 0;
    int fbW_ = 0, fbH_ = 0;

    const map::Map *map_ = nullptr;
    bool mapDirty_ = false;
    std::vector<gl::GLuint> mapTex_;
    int mapTris_ = 0;
    wc::WorldCull cull_;
    bool cullFrustum_ = true, cullOcclusion_ = true;
    gl::GLuint eboWorld_ = 0;
    bool idx16_ = true;
    std::vector<uint32_t> idx32_;
    std::vector<uint16_t> idx16buf_;

    struct MeshLoc {
        gl::GLint origin = -1, light = -1, alpha = -1, lambert = -1, axis = -1, flags = -1;
    } ml_;

    struct TexMemo {
        const void *p;
        int w, h;
        gl::GLuint g;
    };

    std::vector<TexMemo> frameTex_;
    gl::GLuint atlas_ = 0;
    int atlasW_ = 0, atlasH_ = 0;
    float atlasGamma_ = -1, atlasBright_ = -1;
    bool hasLm_ = false;

    struct Block {
        int x, y;
    };

    std::vector<Block> lmBlock_;
    std::vector<uint32_t> order_;
    float far_ = 8192.f;

    const wr::Skybox *sky_ = nullptr;
    bool skyDirty_ = false;
    gl::GLuint skyTex_ = 0;

    const decal::Textures *decalTex_ = nullptr;
    bool decalDirty_ = false;
    gl::GLuint decalGl_[decal::kSlots] = {};
    const puff::Sprites *puffSpr_ = nullptr;
    bool puffDirty_ = false;
    std::vector<gl::GLuint> puffGl_[puff::kVariants];

    struct TexKey {
        const void *p;
        int w, h;
        uint32_t hash;

        bool operator==(const TexKey &o) const {
            return p == o.p && w == o.w && h == o.h && hash == o.hash;
        }
    };

    struct TexKeyHash {
        size_t operator()(const TexKey &k) const {
            return std::hash<const void *>()(k.p) ^ (size_t(k.hash) << 1);
        }
    };

    std::unordered_map<TexKey, gl::GLuint, TexKeyHash> meshTex_;
    std::vector<float> scratch_;
};

} // namespace gw
