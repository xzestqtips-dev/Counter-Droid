#pragma once
// GoldSrc studio model (.mdl, version 10) loader: skeleton, animation sampling, skinned mesh building.
// CPU only (no renderer dependency). Companion files are loaded automatically:
//   <name>T.mdl  -> textures (when the main file has none)
//   <name>NN.mdl -> external animation groups (NN = 01, 02, ...)
// Bone controllers (bone offsets driven by 0..255 values: head turn, mouth, ...), hitboxes (per-bone boxes with a hit group,
// ray tests) and the sound events of the sequences (the "sound table": every wav the model plays) are supported.
// Root motion: a sequence's motion flags (STUDIO_X/Y/Z pin its motion bone in pose(); STUDIO_LX/LY/LZ do not slide it); rootMotion() gives the
// per-frame movement the game should apply to the entity.
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace mdl {

struct Mat34 { float m[3][4]; };                    // rotation (3x3) + translation (column 3)

enum TexFlags { NF_FLATSHADE = 0x01, NF_CHROME = 0x02, NF_FULLBRIGHT = 0x04, NF_NOMIPS = 0x08,
                NF_ALPHA = 0x10, NF_ADDITIVE = 0x20, NF_MASKED = 0x40 };

enum MotionFlags { MF_X = 0x01, MF_Y = 0x02, MF_Z = 0x04, MF_LX = 0x40, MF_LY = 0x80, MF_LZ = 0x100 };

struct Texture {
    std::string name;
    int width = 0, height = 0, flags = 0;
    std::vector<uint8_t> rgba;                      // width*height*4, palette already applied (masked -> alpha 0)
};

struct Bone {
    std::string name;
    int parent = -1;
    float pos[3] = {}, rot[3] = {};                 // default pose (used when a channel has no animation)
    float scalePos[3] = {}, scaleRot[3] = {};
    int ctrl[6] = {-1, -1, -1, -1, -1, -1};         // bone controller driving x, y, z, xr, yr, zr (index into Model::controllers(), -1 = none)
};

struct SeqEvent { int frame = 0, event = 0, type = 0; std::string options; };

struct Sequence {
    std::string name;
    float fps = 0;
    int flags = 0;                                  // bit 0 = looping
    int activity = 0, actWeight = 0;
    int numFrames = 0, numBlends = 1;
    int animIndex = 0, group = 0;
    float linearMove[3] = {};
    int motionType = 0, motionBone = 0;             // STUDIO_X.. flags (see MotionFlags) and the bone they act on
    std::vector<SeqEvent> events;
    bool looping() const { return (flags & 1) != 0; }
    float duration() const { return fps > 0 ? numFrames / fps : 0.f; }
};

struct Attachment { std::string name; int bone = 0; float origin[3] = {}; };

// mstudiobonecontroller_t. A controller moves/rotates one bone from a 0..255 value. index 0..3 = the four blend controllers, 4 = mouth.
enum ControllerType { CT_X = 0x1, CT_Y = 0x2, CT_Z = 0x4, CT_XR = 0x8, CT_YR = 0x10, CT_ZR = 0x20, CT_LOOP = 0x8000 };
struct BoneController { int bone = 0, type = 0, index = 0; float start = 0, end = 0; int rest = 0; };
constexpr int kNumControllers = 5;                  // 4 blend controllers + mouth

// mstudiobbox_t: a box in bone space. group = CS hit group (1 head, 2 chest, 3 stomach, 4 left arm, 5 right arm, 6 left leg, 7 right leg).
struct HitBox { int bone = 0, group = 0; float mins[3] = {}, maxs[3] = {}; };

// A sound played by a sequence event (AE_SV_PLAYSOUND 1004 / AE_CL_PLAYSOUND 5004): options = "<wav> [volume]".
struct SoundEvent { int frame = 0, event = 0; std::string name; float volume = 1.f; };

struct TriVert { uint16_t vert, norm; int16_t s, t; };      // s,t are texel coordinates

struct SubModel {
    struct Mesh { int skinRef = 0; std::vector<TriVert> tris; };   // tris: triangle list (3 per triangle)
    std::string name;
    std::vector<std::array<float, 3>> verts, norms;
    std::vector<uint8_t> vertBone, normBone;
    std::vector<Mesh> meshes;
};

struct BodyPart { std::string name; int base = 1; std::vector<SubModel> models; };

struct DrawVertex { float x, y, z, nx, ny, nz, u, v; };
struct DrawBatch { int texture = 0, flags = 0; uint32_t first = 0, count = 0; };
struct MeshBuffer {                                  // non-indexed triangle list
    std::vector<DrawVertex> verts;
    std::vector<DrawBatch> batches;
    void clear() { verts.clear(); batches.clear(); }
};

using FileReader = std::function<bool(const std::string& path, std::vector<uint8_t>& out)>;
FileReader defaultFileReader();                     // SDL_LoadFile (works for APK assets on Android)

class Model {
public:
    bool load(const std::string& path, std::string* err = nullptr, const FileReader& rd = FileReader());
    bool loadFromMemory(std::vector<uint8_t> data, const std::string& basePath, std::string* err = nullptr,
                        const FileReader& rd = FileReader());

    const std::string& name() const { return name_; }
    const std::vector<Bone>& bones() const { return bones_; }
    const std::vector<Sequence>& sequences() const { return seqs_; }
    const std::vector<Texture>& textures() const { return textures_; }
    const std::vector<BodyPart>& bodyParts() const { return bodyParts_; }
    const std::vector<Attachment>& attachments() const { return attach_; }
    const std::vector<BoneController>& controllers() const { return ctrls_; }
    const std::vector<HitBox>& hitboxes() const { return hitboxes_; }
    // Controller values (0..255, index 0..3 blend, 4 mouth) that put every controller at its authored rest value.
    void controllerRest(uint8_t out[kNumControllers]) const;
    // Sound events of a sequence with frame in (fromFrame, toFrame] (same window rule as ViewModel's studio events).
    std::vector<SoundEvent> soundEvents(int seq, float fromFrame, float toFrame) const;
    // The model's sound table: every distinct wav its sequences can play (for precaching), in order of first use.
    std::vector<std::string> soundTable() const;
    // Ray against the hitboxes of a posed skeleton. s / e are in model space (the same space as the bone matrices).
    // On a hit: t = fraction along s->e of the nearest box entry, group / box = hit group and hitbox index of that box.
    // headPad / bodyPad grow every box of the head (group 1) / of the rest by that many units on each side (bone space). headFirst: if the ray
    // touches a head box at all, the head wins even when the torso / arm boxes overlapping it are entered first (a head in front of the
    // shoulders no longer counts as a chest hit).
    bool traceHitboxes(const std::vector<Mat34>& bones, const float s[3], const float e[3], float& t,
                       int* group = nullptr, int* box = nullptr, float headPad = 0.f, float bodyPad = 0.f, bool headFirst = false) const;
    const float* eyePosition() const { return eye_; }
    const float* boundsMin() const { return bbmin_; }
    const float* boundsMax() const { return bbmax_; }
    // Use another model's animations (the donor must outlive this model and stay at the same address). Only for a model
    // with no sequences of its own (see tools/strip_player_anims.py): the donor's sequence table is adopted and every
    // bone takes the animation of the donor bone with the same name, so skeletons may differ (extra bones keep their
    // rest pose). Returns the number of bones that follow the donor.
    int shareAnimations(const Model& donor);
    // Entity movement (model space: x fwd, y left, z up) a sequence authors between two frames (STUDIO_LX/LY/LZ: linearMove spread over the
    // sequence). Zero for sequences without those flags. Apply it to the entity yourself; pose() pins the motion bone (X/Y/Z) and never slides it along linearMove.
    void rootMotion(int seq, float fromFrame, float toFrame, float out[3]) const;
    int findSequence(const std::string& name) const;       // -1 if missing
    int findAttachment(const std::string& name) const;     // -1 if missing

    // Skeleton in model space. frame is fractional (0..numFrames-1); blend in [0,1] picks between blend sets
    // for multi-blend sequences. out must hold bones().size() matrices.
    // ctrl (optional, kNumControllers bytes) drives the bone controllers like the engine does; nullptr = controllers are not
    // applied and the pose is the compiled one. Start from controllerRest() and change single values (e.g. head turn).
    void pose(int seq, float frame, std::vector<Mat34>& out, float blend = 0.f, const uint8_t* ctrl = nullptr) const;
    // Crossfade two animations per bone (slerp rotation, lerp position). t=0 -> A, t=1 -> B.
    void poseMix(int seqA, float frameA, float blendA, int seqB, float frameB, float blendB, float t,
                 std::vector<Mat34>& out, const uint8_t* ctrl = nullptr) const;
    // GoldSrc player gait: bones before "Bip01 Spine" (pelvis and legs) come from the gait sequence, the rest from seq.
    void poseGait(int seq, float frame, float blend, int gait, float gaitFrame, std::vector<Mat34>& out,
                  const uint8_t* ctrl = nullptr) const;
    // GoldSrc StudioMergeBones, for p_ weapon models: a bone with the same name as a bone of the carrier takes the
    // carrier's matrix; other bones keep their own offset from their parent. Returns the number of matched bones.
    int poseMerged(const Model& carrier, const std::vector<Mat34>& carrierBones, std::vector<Mat34>& out) const;
    // Advance a frame counter by dt seconds (wraps when looping, clamps otherwise). Returns true if it wrapped/ended.
    bool advance(int seq, float& frame, float dt) const;
    // Skin the model with the given bone matrices. body = HL "body" value, skin = skin family.
    void buildMesh(int body, int skin, const std::vector<Mat34>& bones, MeshBuffer& out) const;
    void attachmentPos(int attachment, const std::vector<Mat34>& bones, float out[3]) const;

private:
    typedef std::vector<uint8_t> Buf;
    bool parseTextures(const Buf& b, std::string* err);
    void controllerAdj(const uint8_t* ctrl, std::vector<float>& adj) const;      // per-controller offset (units / radians), empty = none
    void sampleLocal(int seq, float frame, float blend, std::vector<std::array<float, 4>>& q,
                     std::vector<std::array<float, 3>>& p, const std::vector<float>& adj) const;
    void compose(const std::vector<std::array<float, 4>>& q, const std::vector<std::array<float, 3>>& p,
                 std::vector<Mat34>& out) const;
    void sampleBlend(int seq, int blend, int frame, float s, std::vector<std::array<float, 4>>& q,
                     std::vector<std::array<float, 3>>& p, const std::vector<float>& adj) const;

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
    std::vector<Buf> animBufs_;                      // [0] = main file, [n] = seqgroup n file
    const Model* animSrc_ = nullptr;                 // donor of shared animations, if any
    std::vector<int> boneMap_;                       // own bone -> donor bone with the same name (-1: none)
};

} // namespace mdl
