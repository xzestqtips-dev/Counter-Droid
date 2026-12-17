#include "render/retro_tex.h"
#include "platform/gamefs.h"
#include "render/mdl.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace mdl {

namespace {
typedef std::vector<uint8_t> Buf;

#pragma pack(push, 4)

struct Hdr {
    int id, version;
    char name[64];
    int length;
    float eye[3], bmin[3], bmax[3], cmin[3], cmax[3];
    int flags;
    int numbones, boneindex, numbc, bcindex, numhb, hbindex, numseq, seqindex, numseqgroups,
        seqgroupindex;
    int numtex, texindex, texdataindex, numskinref, numskinfam, skinindex, numbodyparts,
        bodypartindex;
    int numattach, attachindex, soundtable, soundindex, soundgroups, soundgroupindex, numtrans,
        transindex;
};

struct BoneD {
    char name[32];
    int parent, flags, ctrl[6];
    float value[6], scale[6];
};

struct SeqD {
    char label[32];
    float fps;
    int flags, activity, actweight, numevents, eventindex, numframes, numpivots, pivotindex,
        motiontype, motionbone;
    float linear[3];
    int autopos, autoang;
    float bbmin[3], bbmax[3];
    int numblends, animindex, blendtype[2];
    float blendstart[2], blendend[2];
    int blendparent, seqgroup, entry, exit_, nodeflags, nextseq;
};

struct BoneCtrlD {
    int bone, type;
    float start, end;
    int rest, index;
};

struct HitBoxD {
    int bone, group;
    float bbmin[3], bbmax[3];
};

struct EventD {
    int frame, event, type;
    char options[64];
};

struct BodyPartD {
    char name[64];
    int nummodels, base, modelindex;
};

struct ModelD {
    char name[64];
    int type;
    float radius;
    int nummesh, meshindex, numverts, vertinfoindex, vertindex, numnorms, norminfoindex, normindex,
        numgroups, groupindex;
};

struct MeshD {
    int numtris, triindex, skinref, numnorms, normindex;
};

struct TexD {
    char name[64];
    int flags, width, height, index;
};

struct AttachD {
    char name[32];
    int type, bone;
    float org[3];
    float vec[9];
};

#pragma pack(pop)
static_assert(sizeof(Hdr) == 244, "studiohdr size");
static_assert(sizeof(BoneD) == 112, "bone size");
static_assert(sizeof(SeqD) == 176, "seqdesc size");
static_assert(sizeof(EventD) == 76, "event size");
static_assert(sizeof(BoneCtrlD) == 24, "bone controller size");
static_assert(sizeof(HitBoxD) == 32, "hitbox size");
static_assert(sizeof(BodyPartD) == 76, "bodypart size");
static_assert(sizeof(ModelD) == 112, "model size");
static_assert(sizeof(MeshD) == 20, "mesh size");
static_assert(sizeof(TexD) == 80, "texture size");
static_assert(sizeof(AttachD) == 88, "attachment size");

template <class T> bool rd(const Buf &b, long long off, T &out) {
    if (off < 0 || (size_t)off + sizeof(T) > b.size()) {
        return false;
    }
    std::memcpy(&out, b.data() + off, sizeof(T));
    return true;
}

bool inRange(const Buf &b, long long off, long long count, size_t elem) {
    if (off < 0 || count < 0) {
        return false;
    }
    return (unsigned long long)off + (unsigned long long)count * elem <= b.size();
}

std::string cstr(const char *s, size_t n) {
    size_t l = 0;
    while (l < n && s[l]) {
        ++l;
    }
    return std::string(s, l);
}

int16_t rdI16(const Buf &b, size_t off) {
    int16_t v;
    std::memcpy(&v, b.data() + off, 2);
    return v;
}

float decodeChannel(const Buf &b, size_t animBase, unsigned off, int frame, float s, float scale) {
    size_t p = animBase + off;
    int k = frame;
    for (int guard = 0; guard < 8192; ++guard) {
        if (p + 2 > b.size()) {
            return 0.f;
        }
        int valid = b[p], total = b[p + 1];
        if (total == 0) {
            return 0.f;
        }
        if (total > k) {
            auto val = [&](int idx) -> float {
                size_t q = p + (size_t)idx * 2;
                return q + 2 <= b.size() ? (float)rdI16(b, q) : 0.f;
            };
            float a1, a2;
            if (valid > k) {
                a1 = val(k + 1);
                a2 = valid > k + 1 ? val(k + 2) : (total > k + 1 ? a1 : val(valid + 2));
            } else {
                a1 = val(valid);
                a2 = total > k + 1 ? a1 : val(valid + 2);
            }
            return (a1 + s * (a2 - a1)) * scale;
        }
        k -= total;
        p += (size_t)(valid + 1) * 2;
    }
    return 0.f;
}

std::array<float, 4> angleQuat(const float a[3]) {
    float sr = std::sin(a[0] * .5f), cr = std::cos(a[0] * .5f);
    float sp = std::sin(a[1] * .5f), cp = std::cos(a[1] * .5f);
    float sy = std::sin(a[2] * .5f), cy = std::cos(a[2] * .5f);
    return {sr * cp * cy - cr * sp * sy,
            cr * sp * cy + sr * cp * sy,
            cr * cp * sy - sr * sp * cy,
            cr * cp * cy + sr * sp * sy};
}

std::array<float, 4> slerp(const std::array<float, 4> &p, std::array<float, 4> q, float t) {
    float dot = p[0] * q[0] + p[1] * q[1] + p[2] * q[2] + p[3] * q[3];
    if (dot < 0) {
        for (float &v : q) {
            v = -v;
        }
        dot = -dot;
    }
    float a, b;
    if (1.f - dot > 1e-4f) {
        float om = std::acos(std::min(dot, 1.f)), so = std::sin(om);
        a = std::sin((1.f - t) * om) / so;
        b = std::sin(t * om) / so;
    } else {
        a = 1.f - t;
        b = t;
    }
    std::array<float, 4> r;
    for (int i = 0; i < 4; ++i) {
        r[i] = a * p[i] + b * q[i];
    }
    float l = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3]);
    if (l > 0) {
        for (float &v : r) {
            v /= l;
        }
    }
    return r;
}

Mat34 quatMat(const std::array<float, 4> &q, const float pos[3]) {
    float x = q[0], y = q[1], z = q[2], w = q[3];
    Mat34 m;
    m.m[0][0] = 1 - 2 * y * y - 2 * z * z;
    m.m[1][0] = 2 * x * y + 2 * w * z;
    m.m[2][0] = 2 * x * z - 2 * w * y;
    m.m[0][1] = 2 * x * y - 2 * w * z;
    m.m[1][1] = 1 - 2 * x * x - 2 * z * z;
    m.m[2][1] = 2 * y * z + 2 * w * x;
    m.m[0][2] = 2 * x * z + 2 * w * y;
    m.m[1][2] = 2 * y * z - 2 * w * x;
    m.m[2][2] = 1 - 2 * x * x - 2 * y * y;
    for (int i = 0; i < 3; ++i) {
        m.m[i][3] = pos[i];
    }
    return m;
}

Mat34 mul(const Mat34 &a, const Mat34 &b) {
    Mat34 r;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j];
        }
        r.m[i][3] =
            a.m[i][0] * b.m[0][3] + a.m[i][1] * b.m[1][3] + a.m[i][2] * b.m[2][3] + a.m[i][3];
    }
    return r;
}

Mat34 identity() {
    Mat34 m{};
    m.m[0][0] = m.m[1][1] = m.m[2][2] = 1.f;
    return m;
}

void xformPoint(const Mat34 &m, const float *v, float *o) {
    for (int i = 0; i < 3; ++i) {
        o[i] = m.m[i][0] * v[0] + m.m[i][1] * v[1] + m.m[i][2] * v[2] + m.m[i][3];
    }
}

void xformDir(const Mat34 &m, const float *v, float *o) {
    for (int i = 0; i < 3; ++i) {
        o[i] = m.m[i][0] * v[0] + m.m[i][1] * v[1] + m.m[i][2] * v[2];
    }
}

void applyAdj(const Bone &b, const std::vector<float> &adj, float pos[3], float ang[3]) {
    if (adj.empty()) {
        return;
    }
    for (int k = 0; k < 3; ++k) {
        if (b.ctrl[k] >= 0 && b.ctrl[k] < (int)adj.size()) {
            pos[k] += adj[b.ctrl[k]];
        }
        if (b.ctrl[k + 3] >= 0 && b.ctrl[k + 3] < (int)adj.size()) {
            ang[k] += adj[b.ctrl[k + 3]];
        }
    }
}

bool fail(std::string *err, const char *msg) {
    if (err) {
        *err = msg;
    }
    return false;
}
} // namespace

FileReader defaultFileReader() {
    return [](const std::string &path, std::vector<uint8_t> &out) {
        size_t n = 0;
        void *d = gfs::load(path.c_str(), &n);
        if (!d) {
            return false;
        }
        out.assign((uint8_t *)d, (uint8_t *)d + n);
        SDL_free(d);
        return true;
    };
}

bool Model::load(const std::string &path, std::string *err, const FileReader &rdr) {
    FileReader reader = rdr ? rdr : defaultFileReader();
    Buf data;
    if (!reader(path, data)) {
        return fail(err, "cannot read file");
    }
    return loadFromMemory(std::move(data), path, err, reader);
}

// Masked ("{") textures store transparent pixels as a palette colour (usually pure blue). Bilinear
// filtering and mipmaps blend that colour into the edge of the cut-out, which shows up as a blue
// fringe on custom skins. Give every transparent pixel the colour of its nearest opaque neighbours
// (alpha stays 0, so the cut-out itself does not change).
static void bleedMasked(std::vector<uint8_t> &px, int w, int h) {
    std::vector<uint8_t> have((size_t)w * h);
    bool anyOpaque = false, anyClear = false;
    for (size_t i = 0; i < have.size(); ++i) {
        have[i] = px[i * 4 + 3] != 0;
        (have[i] ? anyOpaque : anyClear) = true;
    }
    if (!anyOpaque || !anyClear) {
        return;
    }
    for (int pass = 0; pass < 6; ++pass) {
        std::vector<uint8_t> out = px, nhave = have;
        bool any = false;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                if (have[(size_t)y * w + x]) {
                    continue;
                }
                int r = 0, g = 0, bl = 0, n = 0;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int xx = x + dx, yy = y + dy;
                        if (xx < 0 || yy < 0 || xx >= w || yy >= h || !have[(size_t)yy * w + xx]) {
                            continue;
                        }
                        const uint8_t *c = &px[((size_t)yy * w + xx) * 4];
                        r += c[0];
                        g += c[1];
                        bl += c[2];
                        ++n;
                    }
                }
                if (!n) {
                    continue;
                }
                uint8_t *o = &out[((size_t)y * w + x) * 4];
                o[0] = uint8_t(r / n);
                o[1] = uint8_t(g / n);
                o[2] = uint8_t(bl / n);
                nhave[(size_t)y * w + x] = 1;
                any = true;
            }
        }
        px.swap(out);
        have.swap(nhave);
        if (!any) {
            break;
        }
    }
}

bool Model::parseTextures(const Buf &b, std::string *err) {
    Hdr h;
    if (!rd(b, 0, h)) {
        return fail(err, "texture file too small");
    }
    if (h.numtex < 0 || h.numtex > 1024 || !inRange(b, h.texindex, h.numtex, sizeof(TexD))) {
        return fail(err, "bad texture table");
    }
    textures_.clear();
    for (int i = 0; i < h.numtex; ++i) {
        TexD t;
        rd(b, h.texindex + (long long)i * sizeof(TexD), t);
        const bool sizeOk = t.width > 0 && t.height > 0 && t.width <= 4096 && t.height <= 4096;
        if (!sizeOk || !inRange(b, t.index, (long long)t.width * t.height + 768, 1)) {
            // One broken texture must not drop the whole model (and every other texture with
            // it): keep the slot so the skin references stay valid, with a flat grey stand-in.
            Texture bad;
            bad.name = cstr(t.name, 64);
            bad.width = bad.height = 1;
            bad.flags = 0;
            bad.rgba = {128, 128, 128, 255};
            textures_.push_back(std::move(bad));
            continue;
        }
        size_t px = (size_t)t.width * t.height;
        Texture o;
        o.name = cstr(t.name, 64);
        o.width = t.width;
        o.height = t.height;
        o.flags = t.flags;
        o.rgba.resize(px * 4);
        const uint8_t *idx = b.data() + t.index;
        const uint8_t *pal = idx + px;
        for (size_t k = 0; k < px; ++k) {
            const uint8_t *c = pal + idx[k] * 3;
            o.rgba[k * 4] = c[0];
            o.rgba[k * 4 + 1] = c[1];
            o.rgba[k * 4 + 2] = c[2];
            o.rgba[k * 4 + 3] = ((t.flags & NF_MASKED) && idx[k] == 255) ? 0 : 255;
        }
        if (t.flags & NF_MASKED) {
            bleedMasked(o.rgba, o.width, o.height);
        }
        retro::applyNoResize(o.rgba);
        textures_.push_back(std::move(o));
    }
    numSkinRef_ = std::max(h.numskinref, 0);
    numSkinFamilies_ = std::max(h.numskinfam, 0);
    skins_.clear();
    long long n = (long long)numSkinRef_ * numSkinFamilies_;
    if (n > 0 && inRange(b, h.skinindex, n, 2)) {
        skins_.resize(n);
        std::memcpy(skins_.data(), b.data() + h.skinindex, n * 2);
    } else {
        numSkinRef_ = numSkinFamilies_ = 0;
    }
    return true;
}

bool Model::loadFromMemory(std::vector<uint8_t> data,
                           const std::string &basePath,
                           std::string *err,
                           const FileReader &rdr) {
    FileReader reader = rdr ? rdr : defaultFileReader();
    *this = Model();
    Hdr h;
    if (!rd(data, 0, h)) {
        return fail(err, "file too small");
    }
    if (h.id != 0x54534449) {
        return fail(err,
                    h.id == 0x51534449 ? "sequence-group file (IDSQ), load the main model"
                                       : "not an IDST studio model");
    }
    if (h.version != 10) {
        return fail(err, "unsupported MDL version (need 10)");
    }
    name_ = cstr(h.name, 64);
    std::memcpy(eye_, h.eye, 12);
    std::memcpy(bbmin_, h.bmin, 12);
    std::memcpy(bbmax_, h.bmax, 12);

    std::string base = basePath;
    if (base.size() > 4 && (base.compare(base.size() - 4, 4, ".mdl") == 0 ||
                            base.compare(base.size() - 4, 4, ".MDL") == 0)) {
        base.resize(base.size() - 4);
    }

    if (h.numbones < 0 || h.numbones > 512 ||
        !inRange(data, h.boneindex, h.numbones, sizeof(BoneD))) {
        return fail(err, "bad bone table");
    }
    for (int i = 0; i < h.numbones; ++i) {
        BoneD d;
        rd(data, h.boneindex + (long long)i * sizeof(BoneD), d);
        Bone b;
        b.name = cstr(d.name, 32);
        b.parent = d.parent;
        if (d.parent >= i) {
            return fail(err, "bone parent order invalid");
        }
        for (int j = 0; j < 6; ++j) {
            b.ctrl[j] = d.ctrl[j];
        }
        for (int j = 0; j < 3; ++j) {
            b.pos[j] = d.value[j];
            b.rot[j] = d.value[j + 3];
            b.scalePos[j] = d.scale[j];
            b.scaleRot[j] = d.scale[j + 3];
        }
        bones_.push_back(std::move(b));
    }

    if (h.numtex > 0) {
        if (!parseTextures(data, err)) {
            return false;
        }
    } else {
        // Custom skins ship the texture file as modelT.mdl, modelt.mdl, modelT.MDL ...; the
        // filesystem here is case sensitive, so try the usual spellings.
        Buf tb;
        bool haveTex = false;
        for (const char *suffix : {"T.mdl", "t.mdl", "T.MDL", "t.MDL"}) {
            if ((haveTex = reader(base + suffix, tb))) {
                break;
            }
        }
        if (haveTex && !parseTextures(tb, err)) {
            return false;
        }
    }

    if (h.numattach > 0 && h.numattach < 256 &&
        inRange(data, h.attachindex, h.numattach, sizeof(AttachD))) {
        for (int i = 0; i < h.numattach; ++i) {
            AttachD a;
            rd(data, h.attachindex + (long long)i * sizeof(AttachD), a);
            Attachment o;
            o.name = cstr(a.name, 32);
            o.bone = a.bone;
            std::memcpy(o.origin, a.org, 12);
            attach_.push_back(o);
        }
    }

    if (h.numbc > 0 && h.numbc <= 64 && inRange(data, h.bcindex, h.numbc, sizeof(BoneCtrlD))) {
        for (int i = 0; i < h.numbc; ++i) {
            BoneCtrlD c;
            rd(data, h.bcindex + (long long)i * sizeof(BoneCtrlD), c);
            BoneController o;
            o.bone = c.bone;
            o.type = c.type;
            o.start = c.start;
            o.end = c.end;
            o.rest = c.rest;
            o.index = c.index;
            ctrls_.push_back(o);
        }
    }

    if (h.numhb > 0 && h.numhb <= 1024 && inRange(data, h.hbindex, h.numhb, sizeof(HitBoxD))) {
        for (int i = 0; i < h.numhb; ++i) {
            HitBoxD d;
            rd(data, h.hbindex + (long long)i * sizeof(HitBoxD), d);
            if (d.bone < 0 || d.bone >= (int)bones_.size()) {
                continue;
            }
            HitBox o;
            o.bone = d.bone;
            o.group = d.group;
            for (int k = 0; k < 3; ++k) {
                o.mins[k] = std::min(d.bbmin[k], d.bbmax[k]);
                o.maxs[k] = std::max(d.bbmin[k], d.bbmax[k]);
            }
            hitboxes_.push_back(o);
        }
    }

    animBufs_.resize(1);
    int maxGroup = 0;
    if (h.numseq < 0 || h.numseq > 4096 || !inRange(data, h.seqindex, h.numseq, sizeof(SeqD))) {
        return fail(err, "bad sequence table");
    }
    for (int i = 0; i < h.numseq; ++i) {
        SeqD d;
        rd(data, h.seqindex + (long long)i * sizeof(SeqD), d);
        Sequence s;
        s.name = cstr(d.label, 32);
        s.fps = d.fps;
        s.flags = d.flags;
        s.activity = d.activity;
        s.actWeight = d.actweight;
        s.numFrames = std::max(d.numframes, 1);
        s.numBlends = std::max(d.numblends, 1);
        s.animIndex = d.animindex;
        s.group = std::max(d.seqgroup, 0);
        std::memcpy(s.linearMove, d.linear, 12);
        s.motionType = d.motiontype;
        s.motionBone = d.motionbone;
        if (d.numevents > 0 && d.numevents < 1024 &&
            inRange(data, d.eventindex, d.numevents, sizeof(EventD))) {
            for (int e = 0; e < d.numevents; ++e) {
                EventD ev;
                rd(data, d.eventindex + (long long)e * sizeof(EventD), ev);
                s.events.push_back({ev.frame, ev.event, ev.type, cstr(ev.options, 64)});
            }
        }
        if (s.group >= 100) {
            return fail(err, "sequence group index out of range");
        }
        maxGroup = std::max(maxGroup, s.group);
        seqs_.push_back(std::move(s));
    }
    animBufs_[0] = std::move(data);
    for (int g = 1; g <= maxGroup; ++g) {
        char suffix[16];
        std::snprintf(suffix, sizeof suffix, "%02d.mdl", g);
        Buf gb;
        if (g < 100 && reader(base + suffix, gb)) {
            animBufs_.push_back(std::move(gb));
        } else {
            animBufs_.push_back(Buf());
        }
    }

    const Buf &mainBuf = animBufs_[0];

    if (h.numbodyparts < 0 || h.numbodyparts > 64 ||
        !inRange(mainBuf, h.bodypartindex, h.numbodyparts, sizeof(BodyPartD))) {
        return fail(err, "bad bodypart table");
    }
    for (int bi = 0; bi < h.numbodyparts; ++bi) {
        BodyPartD bp;
        rd(mainBuf, h.bodypartindex + (long long)bi * sizeof(BodyPartD), bp);
        BodyPart out;
        out.name = cstr(bp.name, 64);
        out.base = std::max(bp.base, 1);
        if (bp.nummodels < 0 || bp.nummodels > 256 ||
            !inRange(mainBuf, bp.modelindex, bp.nummodels, sizeof(ModelD))) {
            return fail(err, "bad submodel table");
        }
        for (int mi = 0; mi < bp.nummodels; ++mi) {
            ModelD md;
            rd(mainBuf, bp.modelindex + (long long)mi * sizeof(ModelD), md);
            SubModel sm;
            sm.name = cstr(md.name, 64);
            if (md.numverts < 0 || md.numnorms < 0 || md.nummesh < 0 ||
                !inRange(mainBuf, md.vertindex, md.numverts, 12) ||
                !inRange(mainBuf, md.vertinfoindex, md.numverts, 1) ||
                !inRange(mainBuf, md.normindex, md.numnorms, 12) ||
                !inRange(mainBuf, md.norminfoindex, md.numnorms, 1) ||
                !inRange(mainBuf, md.meshindex, md.nummesh, sizeof(MeshD))) {
                return fail(err, "submodel data out of range");
            }
            sm.verts.resize(md.numverts);
            sm.vertBone.resize(md.numverts);
            if (md.numverts) {
                std::memcpy(sm.verts.data(), mainBuf.data() + md.vertindex, md.numverts * 12);
                std::memcpy(sm.vertBone.data(), mainBuf.data() + md.vertinfoindex, md.numverts);
            }
            sm.norms.resize(md.numnorms);
            sm.normBone.resize(md.numnorms);
            if (md.numnorms) {
                std::memcpy(sm.norms.data(), mainBuf.data() + md.normindex, md.numnorms * 12);
                std::memcpy(sm.normBone.data(), mainBuf.data() + md.norminfoindex, md.numnorms);
            }
            for (int k = 0; k < md.numverts; ++k) {
                if (sm.vertBone[k] >= bones_.size()) {
                    return fail(err, "vertex bone index invalid");
                }
            }
            for (int k = 0; k < md.numnorms; ++k) {
                if (sm.normBone[k] >= bones_.size()) {
                    return fail(err, "normal bone index invalid");
                }
            }
            for (int k = 0; k < md.nummesh; ++k) {
                MeshD me;
                rd(mainBuf, md.meshindex + (long long)k * sizeof(MeshD), me);
                SubModel::Mesh mesh;
                mesh.skinRef = me.skinref;
                long long p = me.triindex;
                for (int guard = 0; guard < 1000000; ++guard) {
                    int16_t n;
                    if (!rd(mainBuf, p, n)) {
                        return fail(err, "triangle commands truncated");
                    }
                    p += 2;
                    if (n == 0) {
                        break;
                    }
                    bool fan = n < 0;
                    int cnt = fan ? -n : n;
                    if (!inRange(mainBuf, p, (long long)cnt * 4, 2)) {
                        return fail(err, "triangle commands truncated");
                    }
                    std::vector<TriVert> v(cnt);
                    for (int c = 0; c < cnt; ++c) {
                        int16_t q[4];
                        rd(mainBuf, p + (long long)c * 8, q);
                        if (q[0] < 0 || q[0] >= md.numverts || q[1] < 0 || q[1] >= md.numnorms) {
                            return fail(err, "triangle index out of range");
                        }
                        v[c] = {(uint16_t)q[0], (uint16_t)q[1], q[2], q[3]};
                    }
                    p += (long long)cnt * 8;
                    for (int c = 0; c + 2 < cnt; ++c) {
                        if (fan) {
                            mesh.tris.push_back(v[0]);
                            mesh.tris.push_back(v[c + 1]);
                            mesh.tris.push_back(v[c + 2]);
                        } else if (c & 1) {
                            mesh.tris.push_back(v[c + 1]);
                            mesh.tris.push_back(v[c]);
                            mesh.tris.push_back(v[c + 2]);
                        } else {
                            mesh.tris.push_back(v[c]);
                            mesh.tris.push_back(v[c + 1]);
                            mesh.tris.push_back(v[c + 2]);
                        }
                    }
                }
                sm.meshes.push_back(std::move(mesh));
            }
            out.models.push_back(std::move(sm));
        }
        bodyParts_.push_back(std::move(out));
    }
    return true;
}

int Model::shareAnimations(const Model &d) {
    if (!seqs_.empty() || &d == this || d.animSrc_) {
        return 0;
    }
    animSrc_ = &d;
    seqs_ = d.seqs_;
    boneMap_.assign(bones_.size(), -1);
    int n = 0;
    for (size_t i = 0; i < bones_.size(); ++i) {
        for (size_t j = 0; j < d.bones_.size(); ++j) {
            if (bones_[i].name == d.bones_[j].name) {
                boneMap_[i] = (int)j;
                ++n;
                break;
            }
        }
    }
    return n;
}

int Model::findSequence(const std::string &n) const {
    for (size_t i = 0; i < seqs_.size(); ++i) {
        if (seqs_[i].name == n) {
            return (int)i;
        }
    }
    return -1;
}

int Model::findAttachment(const std::string &n) const {
    for (size_t i = 0; i < attach_.size(); ++i) {
        if (attach_[i].name == n) {
            return (int)i;
        }
    }
    return -1;
}

void Model::sampleBlend(int seq,
                        int blend,
                        int frame,
                        float s,
                        std::vector<std::array<float, 4>> &q,
                        std::vector<std::array<float, 3>> &p,
                        const std::vector<float> &adj) const {
    const size_t nb = bones_.size();
    q.resize(nb);
    p.resize(nb);
    const Sequence &sq = seqs_[seq];
    const Model &A = animSrc_ ? *animSrc_ : *this;
    const Buf *buf = sq.group < (int)A.animBufs_.size() ? &A.animBufs_[sq.group] : nullptr;
    for (size_t j = 0; j < nb; ++j) {
        const Bone &b = bones_[j];
        float pos[3] = {b.pos[0], b.pos[1], b.pos[2]}, ang[3] = {b.rot[0], b.rot[1], b.rot[2]};
        const int aj = animSrc_ ? boneMap_[j] : (int)j;
        long long animBase = (long long)sq.animIndex +
                             ((long long)blend * (long long)A.bones_.size() + (long long)aj) * 12;
        uint16_t off[6];
        if (aj >= 0 && buf && inRange(*buf, animBase, 12, 1)) {
            const Bone &ab = A.bones_[aj];
            std::memcpy(off, buf->data() + animBase, 12);
            for (int k = 0; k < 3; ++k) {
                if (off[k]) {
                    pos[k] +=
                        decodeChannel(*buf, (size_t)animBase, off[k], frame, s, ab.scalePos[k]);
                }
                if (off[k + 3]) {
                    ang[k] +=
                        decodeChannel(*buf, (size_t)animBase, off[k + 3], frame, s, ab.scaleRot[k]);
                }
            }
        }
        applyAdj(b, adj, pos, ang);
        q[j] = angleQuat(ang);
        p[j] = {pos[0], pos[1], pos[2]};
    }
}

void Model::sampleLocal(int seq,
                        float frame,
                        float blend,
                        std::vector<std::array<float, 4>> &q0,
                        std::vector<std::array<float, 3>> &p0,
                        const std::vector<float> &adj) const {
    const size_t nb = bones_.size();
    std::vector<std::array<float, 4>> q1;
    std::vector<std::array<float, 3>> p1;
    if (seq < 0 || seq >= (int)seqs_.size()) {
        q0.resize(nb);
        p0.resize(nb);
        for (size_t j = 0; j < nb; ++j) {
            float pos[3] = {bones_[j].pos[0], bones_[j].pos[1], bones_[j].pos[2]},
                  ang[3] = {bones_[j].rot[0], bones_[j].rot[1], bones_[j].rot[2]};
            applyAdj(bones_[j], adj, pos, ang);
            q0[j] = angleQuat(ang);
            p0[j] = {pos[0], pos[1], pos[2]};
        }
        return;
    }
    const Sequence &sq = seqs_[seq];
    int fi = (int)std::floor(std::max(frame, 0.f));
    float s = std::max(frame, 0.f) - fi;
    if (fi >= sq.numFrames - 1) {
        fi = sq.numFrames - 1;
        s = 0.f;
    }
    float bf = std::min(std::max(blend, 0.f), 1.f) * (sq.numBlends - 1);
    int b0 = (int)std::floor(bf), b1 = std::min(b0 + 1, sq.numBlends - 1);
    float bs = bf - b0;
    sampleBlend(seq, b0, fi, s, q0, p0, adj);
    if (b1 != b0 && bs > 0.f) {
        sampleBlend(seq, b1, fi, s, q1, p1, adj);
        for (size_t j = 0; j < nb; ++j) {
            q0[j] = slerp(q0[j], q1[j], bs);
            for (int k = 0; k < 3; ++k) {
                p0[j][k] += (p1[j][k] - p0[j][k]) * bs;
            }
        }
    }

    if (sq.motionType & (MF_X | MF_Y | MF_Z)) {
        const int mb = sq.motionBone;
        if (mb >= 0 && mb < (int)nb) {
            const int pin[3] = {MF_X, MF_Y, MF_Z};
            for (int k = 0; k < 3; ++k) {
                if (sq.motionType & pin[k]) {
                    p0[mb][k] = 0.f;
                }
            }
        }
    }
}

void Model::rootMotion(int seq, float fromFrame, float toFrame, float out[3]) const {
    out[0] = out[1] = out[2] = 0.f;
    if (seq < 0 || seq >= (int)seqs_.size()) {
        return;
    }
    const Sequence &sq = seqs_[seq];
    if (sq.numFrames < 2) {
        return;
    }
    const int lin[3] = {MF_LX, MF_LY, MF_LZ};
    const float d = (std::min(std::max(toFrame, 0.f), float(sq.numFrames - 1)) -
                     std::min(std::max(fromFrame, 0.f), float(sq.numFrames - 1))) /
                    float(sq.numFrames - 1);
    for (int k = 0; k < 3; ++k) {
        if (sq.motionType & lin[k]) {
            out[k] = d * sq.linearMove[k];
        }
    }
}

void Model::compose(const std::vector<std::array<float, 4>> &q,
                    const std::vector<std::array<float, 3>> &p,
                    std::vector<Mat34> &out) const {
    const size_t nb = bones_.size();
    out.assign(nb, identity());
    for (size_t j = 0; j < nb; ++j) {
        Mat34 local = quatMat(q[j], p[j].data());
        int par = bones_[j].parent;
        out[j] = (par >= 0 && par < (int)j) ? mul(out[par], local) : local;
    }
}

void Model::controllerAdj(const uint8_t *ctrl, std::vector<float> &adj) const {
    adj.clear();
    if (!ctrl || ctrls_.empty()) {
        return;
    }
    adj.assign(ctrls_.size(), 0.f);
    for (size_t j = 0; j < ctrls_.size(); ++j) {
        const BoneController &c = ctrls_[j];
        float value;
        if (c.index >= 0 && c.index <= 3) {
            const float raw = ctrl[c.index];
            if (c.type & CT_LOOP) {
                value = float(int(raw * (360.f / 256.f))) + c.start;
            } else {
                float v = std::min(std::max(raw / 255.f, 0.f), 1.f);
                value = (1.f - v) * c.start + v * c.end;
            }
        } else {
            float v = std::min(std::max(float(ctrl[4]) / 64.f, 0.f), 1.f);
            value = (1.f - v) * c.start + v * c.end;
        }
        switch (c.type & 0x7FFF) {
        case CT_XR:
        case CT_YR:
        case CT_ZR:
            adj[j] = value * 0.0174532925f;
            break;
        default:
            adj[j] = value;
            break;
        }
    }
}

void Model::controllerRest(uint8_t out[kNumControllers]) const {
    for (int i = 0; i < kNumControllers; ++i) {
        out[i] = 0;
    }
    for (const BoneController &c : ctrls_) {
        if (c.index >= 0 && c.index < kNumControllers) {
            out[c.index] = (uint8_t)std::min(std::max(c.rest, 0), 255);
        }
    }
}

void Model::pose(
    int seq, float frame, std::vector<Mat34> &out, float blend, const uint8_t *ctrl) const {
    std::vector<std::array<float, 4>> q;
    std::vector<std::array<float, 3>> p;
    std::vector<float> adj;
    controllerAdj(ctrl, adj);
    sampleLocal(seq, frame, blend, q, p, adj);
    compose(q, p, out);
}

void Model::poseMix(int seqA,
                    float frameA,
                    float blendA,
                    int seqB,
                    float frameB,
                    float blendB,
                    float t,
                    std::vector<Mat34> &out,
                    const uint8_t *ctrl) const {
    std::vector<std::array<float, 4>> qa, qb;
    std::vector<std::array<float, 3>> pa, pb;
    std::vector<float> adj;
    controllerAdj(ctrl, adj);
    sampleLocal(seqA, frameA, blendA, qa, pa, adj);
    sampleLocal(seqB, frameB, blendB, qb, pb, adj);
    t = std::min(std::max(t, 0.f), 1.f);
    for (size_t j = 0; j < qa.size(); ++j) {
        qa[j] = slerp(qa[j], qb[j], t);
        for (int k = 0; k < 3; ++k) {
            pa[j][k] += (pb[j][k] - pa[j][k]) * t;
        }
    }
    compose(qa, pa, out);
}

bool Model::advance(int seq, float &frame, float dt) const {
    if (seq < 0 || seq >= (int)seqs_.size()) {
        return false;
    }
    const Sequence &s = seqs_[seq];
    frame += dt * s.fps;
    float last = (float)(s.numFrames - 1);
    if (frame <= last) {
        return false;
    }
    if (s.looping() && last > 0) {
        frame = std::fmod(frame, last + 1.f);
        return true;
    }
    frame = last;
    return true;
}

void Model::buildMesh(int body, int skin, const std::vector<Mat34> &bones, MeshBuffer &out) const {
    out.clear();
    if (bones.size() < bones_.size()) {
        return;
    }
    std::vector<std::array<float, 3>> wv, wn;
    for (const BodyPart &bp : bodyParts_) {
        if (bp.models.empty()) {
            continue;
        }
        int mi = (body / bp.base) % (int)bp.models.size();
        if (mi < 0) {
            mi = 0;
        }
        const SubModel &sm = bp.models[mi];
        wv.resize(sm.verts.size());
        wn.resize(sm.norms.size());
        for (size_t i = 0; i < sm.verts.size(); ++i) {
            xformPoint(bones[sm.vertBone[i]], sm.verts[i].data(), wv[i].data());
        }
        for (size_t i = 0; i < sm.norms.size(); ++i) {
            xformDir(bones[sm.normBone[i]], sm.norms[i].data(), wn[i].data());
        }
        for (const SubModel::Mesh &mesh : sm.meshes) {
            int tex = mesh.skinRef;
            if (numSkinRef_ > 0 && mesh.skinRef >= 0 && mesh.skinRef < numSkinRef_) {
                int fam = (skin >= 0 && skin < numSkinFamilies_) ? skin : 0;
                tex = skins_[(size_t)fam * numSkinRef_ + mesh.skinRef];
            }
            float tw = 1.f, th = 1.f;
            int flags = 0;
            if (tex >= 0 && tex < (int)textures_.size()) {
                tw = (float)textures_[tex].width;
                th = (float)textures_[tex].height;
                flags = textures_[tex].flags;
            }
            DrawBatch batch;
            batch.texture = tex;
            batch.flags = flags;
            batch.first = (uint32_t)out.verts.size();
            for (const TriVert &tv : mesh.tris) {
                DrawVertex dv;
                dv.x = wv[tv.vert][0];
                dv.y = wv[tv.vert][1];
                dv.z = wv[tv.vert][2];
                dv.nx = wn[tv.norm][0];
                dv.ny = wn[tv.norm][1];
                dv.nz = wn[tv.norm][2];
                dv.u = tv.s / tw;
                dv.v = tv.t / th;
                out.verts.push_back(dv);
            }
            batch.count = (uint32_t)out.verts.size() - batch.first;
            if (batch.count) {
                out.batches.push_back(batch);
            }
        }
    }
}

void Model::attachmentPos(int a, const std::vector<Mat34> &bones, float out[3]) const {
    out[0] = out[1] = out[2] = 0.f;
    if (a < 0 || a >= (int)attach_.size() || attach_[a].bone < 0 ||
        attach_[a].bone >= (int)bones.size()) {
        return;
    }
    xformPoint(bones[attach_[a].bone], attach_[a].origin, out);
}

void Model::poseGait(int seq,
                     float frame,
                     float blend,
                     int gait,
                     float gaitFrame,
                     std::vector<Mat34> &out,
                     const uint8_t *ctrl) const {
    std::vector<std::array<float, 4>> q, gq;
    std::vector<std::array<float, 3>> p, gp;
    std::vector<float> adj;
    controllerAdj(ctrl, adj);
    sampleLocal(seq, frame, blend, q, p, adj);
    sampleLocal(gait, gaitFrame, 0.f, gq, gp, adj);

    std::vector<char> upper(bones_.size(), 0);
    for (size_t i = 0; i < bones_.size(); ++i) {
        const int par = bones_[i].parent;
        upper[i] = bones_[i].name == "Bip01 Spine" || (par >= 0 && par < (int)i && upper[par]);
    }
    for (size_t i = 0; i < bones_.size() && i < q.size() && i < gq.size(); ++i) {
        if (!upper[i]) {
            q[i] = gq[i];
            p[i] = gp[i];
        }
    }
    compose(q, p, out);
}

std::vector<SoundEvent> Model::soundEvents(int seq, float fromFrame, float toFrame) const {
    std::vector<SoundEvent> out;
    if (seq < 0 || seq >= (int)seqs_.size()) {
        return out;
    }
    for (const SeqEvent &e : seqs_[seq].events) {
        if (e.event != 1004 && e.event != 5004) {
            continue;
        }
        if (e.frame <= fromFrame || e.frame > toFrame) {
            continue;
        }
        SoundEvent o;
        o.frame = e.frame;
        o.event = e.event;
        size_t i = 0;
        while (i < e.options.size() && e.options[i] == ' ') {
            ++i;
        }
        size_t j = i;
        while (j < e.options.size() && e.options[j] != ' ') {
            ++j;
        }
        o.name = e.options.substr(i, j - i);
        if (o.name.empty()) {
            continue;
        }
        if (j < e.options.size()) {
            const float v = (float)std::atof(e.options.c_str() + j);
            if (v > 0.f) {
                o.volume = std::min(v, 1.f);
            }
        }
        out.push_back(std::move(o));
    }
    return out;
}

std::vector<std::string> Model::soundTable() const {
    std::vector<std::string> out;
    for (size_t i = 0; i < seqs_.size(); ++i) {
        for (const SoundEvent &e : soundEvents((int)i, -1.f, 1e9f)) {
            if (std::find(out.begin(), out.end(), e.name) == out.end()) {
                out.push_back(e.name);
            }
        }
    }
    return out;
}

bool Model::traceHitboxes(const std::vector<Mat34> &bones,
                          const float s[3],
                          const float e[3],
                          float &tOut,
                          int *group,
                          int *box,
                          float headPad,
                          float bodyPad,
                          bool headFirst) const {
    bool hit = false;
    float best = 2.f;
    bool headHit = false;
    float headBest = 2.f;
    int headIdx = -1;
    for (size_t i = 0; i < hitboxes_.size(); ++i) {
        const HitBox &hb = hitboxes_[i];
        if (hb.bone < 0 || hb.bone >= (int)bones.size()) {
            continue;
        }
        if (hb.group == 8) {
            continue;
        }
        const Mat34 &M = bones[hb.bone];
        float ls[3], le[3];
        for (int r = 0; r < 3; ++r) {
            ls[r] = le[r] = 0.f;
            for (int k = 0; k < 3; ++k) {
                ls[r] += M.m[k][r] * (s[k] - M.m[k][3]);
                le[r] += M.m[k][r] * (e[k] - M.m[k][3]);
            }
        }
        float tin = 0.f, tout = 1.f;
        bool ok = true;
        const float pad = hb.group == 1 ? headPad : bodyPad;
        for (int a = 0; a < 3 && ok; ++a) {
            const float d = le[a] - ls[a];
            if (std::fabs(d) < 1e-9f) {
                if (ls[a] < hb.mins[a] - pad || ls[a] > hb.maxs[a] + pad) {
                    ok = false;
                }
                continue;
            }
            float t1 = (hb.mins[a] - pad - ls[a]) / d, t2 = (hb.maxs[a] + pad - ls[a]) / d;
            if (t1 > t2) {
                std::swap(t1, t2);
            }
            tin = std::max(tin, t1);
            tout = std::min(tout, t2);
            if (tin > tout) {
                ok = false;
            }
        }
        if (ok && hb.group == 1 && tin < headBest) {
            headBest = tin;
            headHit = true;
            headIdx = (int)i;
        }
        if (ok && tin < best) {
            best = tin;
            hit = true;
            if (group) {
                *group = hb.group;
            }
            if (box) {
                *box = (int)i;
            }
        }
    }
    // Nearest box wins. headFirst only breaks near-ties (head box entered within ~1.5 units of the
    // nearest hit, e.g. the padded head overlapping the neck/shoulder box); it used to override a
    // nearer chest/shoulder hit anywhere along the ray, which turned body shots into headshots.
    const float dx = e[0] - s[0], dy = e[1] - s[1], dz = e[2] - s[2];
    const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
    const float slack = len > 1e-4f ? 1.5f / len : 0.f;
    if (hit && headFirst && headHit && headBest <= best + slack) {
        best = headBest;
        if (group) {
            *group = 1;
        }
        if (box) {
            *box = headIdx;
        }
    }
    if (hit) {
        tOut = best;
    }
    return hit;
}

int Model::poseMerged(const Model &carrier,
                      const std::vector<Mat34> &cb,
                      std::vector<Mat34> &out) const {
    std::vector<Mat34> own;
    pose(seqs_.empty() ? -1 : 0, 0.f, own);
    out = own;
    auto same = [](const std::string &a, const std::string &b) {
        if (a.size() != b.size()) {
            return false;
        }
        for (size_t k = 0; k < a.size(); ++k) {
            if ((a[k] | 32) != (b[k] | 32)) {
                return false;
            }
        }
        return true;
    };
    int matched = 0;
    for (size_t i = 0; i < bones_.size(); ++i) {
        size_t j = 0;
        while (j < carrier.bones_.size() && j < cb.size() &&
               !same(bones_[i].name, carrier.bones_[j].name)) {
            ++j;
        }
        if (j < carrier.bones_.size() && j < cb.size()) {
            out[i] = cb[j];
            ++matched;
            continue;
        }
        const int p = bones_[i].parent;
        if (p < 0) {
            continue;
        }

        float L[3][4];
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 4; ++c) {
                L[r][c] = 0;
                for (int k = 0; k < 3; ++k) {
                    L[r][c] += own[p].m[k][r] * (own[i].m[k][c] - (c == 3 ? own[p].m[k][3] : 0.f));
                }
            }
        }
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 4; ++c) {
                out[i].m[r][c] = c == 3 ? out[p].m[r][3] : 0.f;
                for (int k = 0; k < 3; ++k) {
                    out[i].m[r][c] += out[p].m[r][k] * L[k][c];
                }
            }
        }
    }
    return matched;
}

} // namespace mdl
