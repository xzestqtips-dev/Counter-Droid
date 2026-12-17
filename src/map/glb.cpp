#include "map/glb.h"
#include "map/json.h"
#include <cmath>
#include <cstring>

namespace glb {
namespace {

struct Ctx {
    json::Value j;
    std::vector<std::vector<uint8_t>> buffers;
    std::string err;

    bool fail(const std::string &m) {
        if (err.empty()) {
            err = m;
        }
        return false;
    }
};

uint32_t rd32(const uint8_t *p) {
    return p[0] | (p[1] << 8) | (p[2] << 16) | (uint32_t(p[3]) << 24);
}

int compSize(int ct) {
    switch (ct) {
    case 5120:
    case 5121:
        return 1;
    case 5122:
    case 5123:
        return 2;
    case 5125:
    case 5126:
        return 4;
    }
    return 0;
}

int typeCount(const std::string &t) {
    if (t == "SCALAR") {
        return 1;
    }
    if (t == "VEC2") {
        return 2;
    }
    if (t == "VEC3") {
        return 3;
    }
    if (t == "VEC4") {
        return 4;
    }
    if (t == "MAT4") {
        return 16;
    }
    return 0;
}

float readComp(const uint8_t *p, int ct, bool norm) {
    switch (ct) {
    case 5126: {
        float f;
        std::memcpy(&f, p, 4);
        return f;
    }
    case 5121:
        return norm ? p[0] / 255.f : p[0];
    case 5120: {
        int8_t v = int8_t(p[0]);
        return norm ? std::fmax(v / 127.f, -1.f) : v;
    }
    case 5123: {
        uint16_t v;
        std::memcpy(&v, p, 2);
        return norm ? v / 65535.f : v;
    }
    case 5122: {
        int16_t v;
        std::memcpy(&v, p, 2);
        return norm ? std::fmax(v / 32767.f, -1.f) : v;
    }
    case 5125: {
        uint32_t v;
        std::memcpy(&v, p, 4);
        return float(v);
    }
    }
    return 0;
}

bool readAccessor(
    Ctx &c, int ai, int want, std::vector<float> *floats, std::vector<uint32_t> *ints) {
    const json::Value *accs = c.j.get("accessors");
    const json::Value *a = accs ? accs->at(size_t(ai)) : nullptr;
    if (!a) {
        return c.fail("accessor index out of range");
    }
    if (a->get("sparse")) {
        return c.fail("sparse accessors not supported");
    }
    int ct = a->int_("componentType", 0), cs = compSize(ct), n = typeCount(a->str_("type"));
    long long count = (long long)a->num_("count", -1);
    if (!cs || !n || count < 0 || count > (1 << 26)) {
        return c.fail("bad accessor");
    }
    if (want && n != want) {
        return c.fail("accessor has wrong type");
    }
    bool norm = a->get("normalized") && a->get("normalized")->b;
    if (floats) {
        floats->assign(size_t(count) * n, 0.f);
    }
    if (ints) {
        ints->assign(size_t(count), 0);
    }
    int bvi = a->int_("bufferView", -1);
    if (bvi < 0) {
        return true;
    }
    const json::Value *bvs = c.j.get("bufferViews");
    const json::Value *bv = bvs ? bvs->at(size_t(bvi)) : nullptr;
    if (!bv) {
        return c.fail("bufferView index out of range");
    }
    int bi = bv->int_("buffer", -1);
    if (bi < 0 || size_t(bi) >= c.buffers.size()) {
        return c.fail("buffer index out of range");
    }
    const std::vector<uint8_t> &buf = c.buffers[size_t(bi)];
    long long bvOff = (long long)bv->num_("byteOffset", 0),
              bvLen = (long long)bv->num_("byteLength", -1);
    long long aOff = (long long)a->num_("byteOffset", 0);
    long long elem = (long long)cs * n, stride = (long long)bv->num_("byteStride", 0);
    if (stride == 0) {
        stride = elem;
    }
    if (bvOff < 0 || bvLen < 0 || aOff < 0 || stride < elem ||
        bvOff + bvLen > (long long)buf.size()) {
        return c.fail("bufferView out of bounds");
    }
    if (count > 0 && aOff + (count - 1) * stride + elem > bvLen) {
        return c.fail("accessor out of bounds");
    }
    const uint8_t *base = buf.data() + bvOff + aOff;
    for (long long i = 0; i < count; ++i) {
        const uint8_t *e = base + i * stride;
        if (ints) {
            if (ct != 5121 && ct != 5123 && ct != 5125) {
                return c.fail("bad index type");
            }
            (*ints)[size_t(i)] = uint32_t(readComp(e, ct, false));
        } else {
            for (int k = 0; k < n; ++k) {
                (*floats)[size_t(i) * n + k] = readComp(e + k * cs, ct, norm);
            }
        }
    }
    return true;
}

void mul4(const float *a, const float *b, float *o) {
    float r[16];
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            float s = 0;
            for (int k = 0; k < 4; ++k) {
                s += a[k * 4 + row] * b[col * 4 + k];
            }
            r[col * 4 + row] = s;
        }
    }
    std::memcpy(o, r, sizeof r);
}

void nodeMatrix(const json::Value &n, float *m) {
    static const float I[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    std::memcpy(m, I, sizeof I);
    if (const json::Value *mm = n.get("matrix")) {
        if (mm->size() == 16) {
            for (int i = 0; i < 16; ++i) {
                m[i] = float(mm->at(size_t(i))->number(I[i]));
            }
        }
        return;
    }
    float t[3] = {0, 0, 0}, q[4] = {0, 0, 0, 1}, s[3] = {1, 1, 1};
    if (const json::Value *v = n.get("translation")) {
        for (int i = 0; i < 3 && size_t(i) < v->size(); ++i) {
            t[i] = float(v->at(size_t(i))->number());
        }
    }
    if (const json::Value *v = n.get("rotation")) {
        for (int i = 0; i < 4 && size_t(i) < v->size(); ++i) {
            q[i] = float(v->at(size_t(i))->number());
        }
    }
    if (const json::Value *v = n.get("scale")) {
        for (int i = 0; i < 3 && size_t(i) < v->size(); ++i) {
            s[i] = float(v->at(size_t(i))->number(1));
        }
    }
    float x = q[0], y = q[1], z = q[2], w = q[3];
    float R[9] = {1 - 2 * (y * y + z * z),
                  2 * (x * y + z * w),
                  2 * (x * z - y * w),
                  2 * (x * y - z * w),
                  1 - 2 * (x * x + z * z),
                  2 * (y * z + x * w),
                  2 * (x * z + y * w),
                  2 * (y * z - x * w),
                  1 - 2 * (x * x + y * y)};
    for (int col = 0; col < 3; ++col) {
        for (int row = 0; row < 3; ++row) {
            m[col * 4 + row] = R[col * 3 + row] * s[col];
        }
    }
    m[12] = t[0];
    m[13] = t[1];
    m[14] = t[2];
}

std::string dirOf(const std::string &p) {
    size_t k = p.find_last_of("/\\");
    return k == std::string::npos ? "" : p.substr(0, k + 1);
}
} // namespace

bool Model::load(const std::string &path, std::string *err, const FileReader &rd) {
    std::vector<uint8_t> data;
    if (!rd || !rd(path, data)) {
        if (err) {
            *err = "cannot read " + path;
        }
        return false;
    }
    return loadFromMemory(data, path, err, rd);
}

bool Model::loadFromMemory(const std::vector<uint8_t> &d,
                           const std::string &basePath,
                           std::string *err,
                           const FileReader &rd) {
    *this = Model();
    Ctx c;
    auto done = [&](bool ok) {
        if (!ok && err) {
            *err = "glb: " + c.err;
        }
        return ok;
    };
    if (d.size() < 20 || std::memcmp(d.data(), "glTF", 4)) {
        return done(c.fail("not a .glb file"));
    }
    if (rd32(&d[4]) != 2) {
        return done(c.fail("unsupported glTF version"));
    }
    size_t total = rd32(&d[8]);
    if (total > d.size()) {
        total = d.size();
    }
    size_t off = 12;
    const uint8_t *jsonPtr = nullptr;
    size_t jsonLen = 0;
    bool haveBin = false;
    std::vector<uint8_t> bin;
    while (off + 8 <= total) {
        size_t len = rd32(&d[off]);
        uint32_t type = rd32(&d[off + 4]);
        if (len > total - off - 8) {
            return done(c.fail("chunk out of bounds"));
        }
        if (type == 0x4E4F534Au && !jsonPtr) {
            jsonPtr = &d[off + 8];
            jsonLen = len;
        } else if (type == 0x004E4942u && !haveBin) {
            bin.assign(d.begin() + long(off + 8), d.begin() + long(off + 8 + len));
            haveBin = true;
        }
        off += 8 + ((len + 3) & ~size_t(3));
    }
    if (!jsonPtr) {
        return done(c.fail("no JSON chunk"));
    }
    std::string je;
    if (!json::parse(reinterpret_cast<const char *>(jsonPtr), jsonLen, c.j, &je)) {
        return done(c.fail(je));
    }
    if (c.j.type != json::Value::Object) {
        return done(c.fail("JSON root is not an object"));
    }

    if (const json::Value *bufs = c.j.get("buffers")) {
        for (size_t i = 0; i < bufs->size(); ++i) {
            const json::Value &b = *bufs->at(i);
            std::string uri = b.str_("uri");
            std::vector<uint8_t> data;
            if (uri.empty()) {
                if (i != 0 || !haveBin) {
                    return done(c.fail("buffer without data"));
                }
                data = bin;
            } else if (uri.rfind("data:", 0) == 0) {
                return done(c.fail("data: URI buffers not supported"));
            } else if (!rd || !rd(dirOf(basePath) + uri, data)) {
                return done(c.fail("cannot read buffer " + uri));
            }
            if (data.size() < size_t(b.num_("byteLength", 0))) {
                return done(c.fail("buffer shorter than byteLength"));
            }
            c.buffers.push_back(std::move(data));
        }
    }

    if (const json::Value *imgs = c.j.get("images")) {
        for (size_t i = 0; i < imgs->size(); ++i) {
            const json::Value &im = *imgs->at(i);
            Image out;
            out.name = im.str_("name");
            out.uri = im.str_("uri");
            out.mime = im.str_("mimeType");
            int bvi = im.int_("bufferView", -1);
            if (bvi >= 0) {
                const json::Value *bv =
                    c.j.get("bufferViews") ? c.j.get("bufferViews")->at(size_t(bvi)) : nullptr;
                int bi = bv ? bv->int_("buffer", -1) : -1;
                if (!bv || bi < 0 || size_t(bi) >= c.buffers.size()) {
                    return done(c.fail("image bufferView out of range"));
                }
                long long o = (long long)bv->num_("byteOffset", 0),
                          l = (long long)bv->num_("byteLength", -1);
                if (o < 0 || l < 0 || o + l > (long long)c.buffers[size_t(bi)].size()) {
                    return done(c.fail("image out of bounds"));
                }
                out.data.assign(c.buffers[size_t(bi)].begin() + o,
                                c.buffers[size_t(bi)].begin() + o + l);
            }
            images.push_back(std::move(out));
        }
    }
    if (const json::Value *tx = c.j.get("textures")) {
        for (size_t i = 0; i < tx->size(); ++i) {
            int s = tx->at(i)->int_("source", -1);
            textureImage.push_back(s >= 0 && size_t(s) < images.size() ? s : -1);
        }
    }
    if (const json::Value *mats = c.j.get("materials")) {
        for (size_t i = 0; i < mats->size(); ++i) {
            const json::Value &m = *mats->at(i);
            Material out;
            out.name = m.str_("name");
            out.doubleSided = m.get("doubleSided") && m.get("doubleSided")->b;
            std::string am = m.str_("alphaMode");
            out.alphaMode = am == "MASK" ? 1 : am == "BLEND" ? 2 : 0;
            out.alphaCutoff = float(m.num_("alphaCutoff", 0.5));
            if (const json::Value *pbr = m.get("pbrMetallicRoughness")) {
                if (const json::Value *bc = pbr->get("baseColorFactor")) {
                    for (int k = 0; k < 4 && size_t(k) < bc->size(); ++k) {
                        out.baseColor[k] = float(bc->at(size_t(k))->number(1));
                    }
                }
                if (const json::Value *bt = pbr->get("baseColorTexture")) {
                    int t = bt->int_("index", -1);
                    out.baseColorTexture = t >= 0 && size_t(t) < textureImage.size() ? t : -1;
                }
            }
            materials.push_back(std::move(out));
        }
    }

    if (const json::Value *ms = c.j.get("meshes")) {
        for (size_t i = 0; i < ms->size(); ++i) {
            const json::Value &m = *ms->at(i);
            Mesh out;
            out.name = m.str_("name");
            const json::Value *prims = m.get("primitives");
            for (size_t p = 0; prims && p < prims->size(); ++p) {
                const json::Value &pj = *prims->at(p);
                int mode = pj.int_("mode", 4);
                if (mode < 4 || mode > 6) {
                    continue;
                }
                const json::Value *at = pj.get("attributes");
                if (!at || at->int_("POSITION", -1) < 0) {
                    return done(c.fail("primitive without POSITION"));
                }
                Primitive pr;
                pr.material = pj.int_("material", -1);
                if (pr.material >= int(materials.size())) {
                    pr.material = -1;
                }
                if (!readAccessor(c, at->int_("POSITION"), 3, &pr.pos, nullptr)) {
                    return done(false);
                }
                size_t nv = pr.pos.size() / 3;
                if (at->int_("NORMAL", -1) >= 0) {
                    if (!readAccessor(c, at->int_("NORMAL"), 3, &pr.normal, nullptr)) {
                        return done(false);
                    }
                    if (pr.normal.size() != nv * 3) {
                        return done(c.fail("NORMAL count mismatch"));
                    }
                }
                if (at->int_("TEXCOORD_0", -1) >= 0) {
                    if (!readAccessor(c, at->int_("TEXCOORD_0"), 2, &pr.uv, nullptr)) {
                        return done(false);
                    }
                    if (pr.uv.size() != nv * 2) {
                        return done(c.fail("TEXCOORD_0 count mismatch"));
                    }
                }
                std::vector<uint32_t> raw;
                if (pj.int_("indices", -1) >= 0) {
                    if (!readAccessor(c, pj.int_("indices"), 1, nullptr, &raw)) {
                        return done(false);
                    }
                } else {
                    raw.resize(nv);
                    for (size_t k = 0; k < nv; ++k) {
                        raw[k] = uint32_t(k);
                    }
                }
                for (uint32_t v : raw) {
                    if (v >= nv) {
                        return done(c.fail("index out of range"));
                    }
                }
                if (mode == 4) {
                    raw.resize(raw.size() / 3 * 3);
                    pr.idx = std::move(raw);
                } else {
                    for (size_t k = 2; k < raw.size(); ++k) {
                        if (mode == 5) {
                            bool odd = k & 1;
                            pr.idx.insert(pr.idx.end(),
                                          {raw[k - 2 + odd], raw[k - 1 - odd], raw[k]});
                        } else {
                            pr.idx.insert(pr.idx.end(), {raw[0], raw[k - 1], raw[k]});
                        }
                    }
                }
                out.prims.push_back(std::move(pr));
            }
            meshes.push_back(std::move(out));
        }
    }

    if (const json::Value *ns = c.j.get("nodes")) {
        for (size_t i = 0; i < ns->size(); ++i) {
            const json::Value &n = *ns->at(i);
            Node out;
            out.name = n.str_("name");
            out.mesh = n.int_("mesh", -1);
            if (out.mesh >= int(meshes.size())) {
                out.mesh = -1;
            }
            nodeMatrix(n, out.local);
            if (const json::Value *ch = n.get("children")) {
                for (size_t k = 0; k < ch->size(); ++k) {
                    int ci = ch->at(k)->integer();
                    if (ci >= 0 && size_t(ci) < ns->size()) {
                        out.children.push_back(ci);
                    }
                }
            }
            nodes.push_back(std::move(out));
        }
    }
    const json::Value *scenes = c.j.get("scenes");
    int si = c.j.int_("scene", 0);
    const json::Value *sc = scenes ? scenes->at(size_t(si < 0 ? 0 : si)) : nullptr;
    if (sc && sc->get("nodes")) {
        const json::Value *rn = sc->get("nodes");
        for (size_t k = 0; k < rn->size(); ++k) {
            int r = rn->at(k)->integer();
            if (r >= 0 && size_t(r) < nodes.size()) {
                roots.push_back(r);
            }
        }
    } else {
        std::vector<char> isChild(nodes.size(), 0);
        for (const Node &n : nodes) {
            for (int ch : n.children) {
                isChild[size_t(ch)] = 1;
            }
        }
        for (size_t k = 0; k < nodes.size(); ++k) {
            if (!isChild[k]) {
                roots.push_back(int(k));
            }
        }
    }
    return done(true);
}

void Model::forEachPrimitive(
    const std::function<void(const Primitive &, const float *)> &fn) const {
    struct Item {
        int node;
        float m[16];
        int depth;
    };

    std::vector<Item> stack;
    static const float I[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    for (int r : roots) {
        Item it;
        it.node = r;
        std::memcpy(it.m, I, sizeof I);
        it.depth = 0;
        stack.push_back(it);
    }
    while (!stack.empty()) {
        Item it = stack.back();
        stack.pop_back();
        if (it.depth > 64) {
            continue;
        }
        const Node &n = nodes[size_t(it.node)];
        float w[16];
        mul4(it.m, n.local, w);
        if (n.mesh >= 0) {
            for (const Primitive &p : meshes[size_t(n.mesh)].prims) {
                fn(p, w);
            }
        }
        for (int ch : n.children) {
            Item c;
            c.node = ch;
            std::memcpy(c.m, w, sizeof w);
            c.depth = it.depth + 1;
            stack.push_back(c);
        }
    }
}

} // namespace glb
