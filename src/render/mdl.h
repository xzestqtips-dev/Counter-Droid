#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace mdl {

struct Mat34 {
    float m[3][4];
};

enum TexFlags {
    NF_FLATSHADE = 0x01,
    NF_CHROME = 0x02,
    NF_FULLBRIGHT = 0x04,
    NF_NOMIPS = 0x08,
    NF_ALPHA = 0x10,
    NF_ADDITIVE = 0x20,
    NF_MASKED = 0x40
};

enum MotionFlags {
    MF_X = 0x01,
    MF_Y = 0x02,
    MF_Z = 0x04,
    MF_LX = 0x40,
    MF_LY = 0x80,
    MF_LZ = 0x100
};

struct Texture {
    std::string name;
    int width = 0, height = 0, flags = 0;
    std::vector<uint8_t> rgba;
};

struct Bone {
    std::string name;
    int parent = -1;
    float pos[3] = {}, rot[3] = {};
    float scalePos[3] = {}, scaleRot[3] = {};
    int ctrl[6] = {-1, -1, -1, -1, -1, -1};
};

struct SeqEvent {
    int frame = 0, event = 0, type = 0;
    std::string options;
};

struct Sequence {
    std::string name;
    float fps = 0;
    int flags = 0;
    int activity = 0, actWeight = 0;
    int numFrames = 0, numBlends = 1;
    int animIndex = 0, group = 0;
    float linearMove[3] = {};
    int motionType = 0, motionBone = 0;
    std::vector<SeqEvent> events;

    bool looping() const {
        return (flags & 1) != 0;
    }

    float duration() const {
        return fps > 0 ? numFrames / fps : 0.f;
    }
};

struct Attachment {
    std::string name;
    int bone = 0;
    float origin[3] = {};
};

enum ControllerType {
    CT_X = 0x1,
    CT_Y = 0x2,
    CT_Z = 0x4,
    CT_XR = 0x8,
    CT_YR = 0x10,
    CT_ZR = 0x20,
    CT_LOOP = 0x8000
};

struct BoneController {
    int bone = 0, type = 0, index = 0;
    float start = 0, end = 0;
    int rest = 0;
};

constexpr int kNumControllers = 5;

struct HitBox {
    int bone = 0, group = 0;
    float mins[3] = {}, maxs[3] = {};
};

struct SoundEvent {
    int frame = 0, event = 0;
    std::string name;
    float volume = 1.f;
};

struct TriVert {
    uint16_t vert, norm;
    int16_t s, t;
};

struct SubModel {
    struct Mesh {
        int skinRef = 0;
        std::vector<TriVert> tris;
    };

    std::string name;
    std::vector<std::array<float, 3>> verts, norms;
    std::vector<uint8_t> vertBone, normBone;
    std::vector<Mesh> meshes;
};

struct BodyPart {
    std::string name;
    int base = 1;
    std::vector<SubModel> models;
};

struct DrawVertex {
    float x, y, z, nx, ny, nz, u, v;
};

struct DrawBatch {
    int texture = 0, flags = 0;
    uint32_t first = 0, count = 0;
};

struct MeshBuffer {
    std::vector<DrawVertex> verts;
    std::vector<DrawBatch> batches;

    void clear() {
        verts.clear();
        batches.clear();
    }
};

using FileReader = std::function<bool(const std::string &path, std::vector<uint8_t> &out)>;
FileReader defaultFileReader();

class Model {
public:
    bool
    load(const std::string &path, std::string *err = nullptr, const FileReader &rd = FileReader());
    bool loadFromMemory(std::vector<uint8_t> data,
                        const std::string &basePath,
                        std::string *err = nullptr,
                        const FileReader &rd = FileReader());

    const std::string &name() const {
        return name_;
    }

    const std::vector<Bone> &bones() const {
        return bones_;
    }

    const std::vector<Sequence> &sequences() const {
        return seqs_;
    }

    const std::vector<Texture> &textures() const {
        return textures_;
    }

    const std::vector<BodyPart> &bodyParts() const {
        return bodyParts_;
    }

    const std::vector<Attachment> &attachments() const {
        return attach_;
    }

    const std::vector<BoneController> &controllers() const {
        return ctrls_;
    }

    const std::vector<HitBox> &hitboxes() const {
        return hitboxes_;
    }

    void controllerRest(uint8_t out[kNumControllers]) const;

    std::vector<SoundEvent> soundEvents(int seq, float fromFrame, float toFrame) const;

    std::vector<std::string> soundTable() const;

    bool traceHitboxes(const std::vector<Mat34> &bones,
                       const float s[3],
                       const float e[3],
                       float &t,
                       int *group = nullptr,
                       int *box = nullptr,
                       float headPad = 0.f,
                       float bodyPad = 0.f,
                       bool headFirst = false) const;

    const float *eyePosition() const {
        return eye_;
    }

    const float *boundsMin() const {
        return bbmin_;
    }

    const float *boundsMax() const {
        return bbmax_;
    }

    int shareAnimations(const Model &donor);

    void rootMotion(int seq, float fromFrame, float toFrame, float out[3]) const;
    int findSequence(const std::string &name) const;
    int findAttachment(const std::string &name) const;

    void pose(int seq,
              float frame,
              std::vector<Mat34> &out,
              float blend = 0.f,
              const uint8_t *ctrl = nullptr) const;

    void poseMix(int seqA,
                 float frameA,
                 float blendA,
                 int seqB,
                 float frameB,
                 float blendB,
                 float t,
                 std::vector<Mat34> &out,
                 const uint8_t *ctrl = nullptr) const;

    void poseGait(int seq,
                  float frame,
                  float blend,
                  int gait,
                  float gaitFrame,
                  std::vector<Mat34> &out,
                  const uint8_t *ctrl = nullptr) const;

    int poseMerged(const Model &carrier,
                   const std::vector<Mat34> &carrierBones,
                   std::vector<Mat34> &out) const;

    bool advance(int seq, float &frame, float dt) const;

    void buildMesh(int body, int skin, const std::vector<Mat34> &bones, MeshBuffer &out) const;
    void attachmentPos(int attachment, const std::vector<Mat34> &bones, float out[3]) const;

private:
    typedef std::vector<uint8_t> Buf;
    bool parseTextures(const Buf &b, std::string *err);
    void controllerAdj(const uint8_t *ctrl, std::vector<float> &adj) const;
    void sampleLocal(int seq,
                     float frame,
                     float blend,
                     std::vector<std::array<float, 4>> &q,
                     std::vector<std::array<float, 3>> &p,
                     const std::vector<float> &adj) const;
    void compose(const std::vector<std::array<float, 4>> &q,
                 const std::vector<std::array<float, 3>> &p,
                 std::vector<Mat34> &out) const;
    void sampleBlend(int seq,
                     int blend,
                     int frame,
                     float s,
                     std::vector<std::array<float, 4>> &q,
                     std::vector<std::array<float, 3>> &p,
                     const std::vector<float> &adj) const;

    std::string name_;
    std::vector<Bone> bones_;
    std::vector<Sequence> seqs_;
    std::vector<Texture> textures_;
    std::vector<int16_t> skins_;
    int numSkinRef_ = 0, numSkinFamilies_ = 0;
    std::vector<BodyPart> bodyParts_;
    std::vector<Attachment> attach_;
    std::vector<BoneController> ctrls_;
    std::vector<HitBox> hitboxes_;
    float eye_[3] = {}, bbmin_[3] = {}, bbmax_[3] = {};
    std::vector<Buf> animBufs_;
    const Model *animSrc_ = nullptr;
    std::vector<int> boneMap_;
};

} // namespace mdl
