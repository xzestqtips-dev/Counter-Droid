#include <algorithm>
#include <map>
#include <cctype>
#include "map/map.h"
#include "map/glb.h"
#include "map/bsp.h"
#include "stb_image.h"
#include "render/retro_tex.h"
#include <cmath>
#include <cstring>
#include <set>
#include <sstream>

namespace map {
namespace {
bool decode(const std::vector<uint8_t>& bytes, Texture& t) {
    int w = 0, h = 0, ch = 0;
    unsigned char* px = stbi_load_from_memory(bytes.data(), int(bytes.size()), &w, &h, &ch, 4);
    if (!px) {
        return false;
    }
    t.rgba.assign(px, px + size_t(w) * h * 4);
    stbi_image_free(px);
    retro::apply(t.rgba, w, h);
    t.w = w;
    t.h = h;
    for (size_t i = 3; i < t.rgba.size(); i += 4) {
        if (t.rgba[i] < 128) {
            t.masked = true;
            break;
        }
    }
    return true;
}
} // namespace

bool Map::load(const std::string& dir, const std::string& name, std::string* err,
               const FileReader& rd) {
    navData_.clear();
    *this = Map();
    name_ = name;
    std::set<std::string> nocollide, hide;
    std::map<std::string, char> surfCfg;
    std::vector<uint8_t> cfg;
    if (rd && rd(dir + name + ".cfg", cfg)) {
        std::istringstream in(std::string(cfg.begin(), cfg.end()));
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream ls(line);
            std::string k;
            ls >> k;
            if (k.empty() || k[0] == '#') {
                continue;
            }
            if (k == "scale") {
                ls >> scale_;
            } else if (k == "spawn_t" || k == "spawn_ct") {
                Spawn s{};
                s.ct = k == "spawn_ct";
                if (ls >> s.origin[0] >> s.origin[1] >> s.origin[2] >> s.yaw) {
                    spawns_.push_back(s);
                }
            } else if (k == "water" || k == "ladder") {
                float a[6];
                if (ls >> a[0] >> a[1] >> a[2] >> a[3] >> a[4] >> a[5]) {
                    Volume v;
                    for (int i = 0; i < 3; ++i) {
                        v.mn[i] = std::min(a[i], a[i + 3]);
                        v.mx[i] = std::max(a[i], a[i + 3]);
                    }
                    (k == "water" ? water_ : ladders_).push_back(v);
                }
            } else if (k == "bombsite") {
                float a[6];
                if (ls >> a[0] >> a[1] >> a[2] >> a[3] >> a[4] >> a[5]) {
                    bombSites_.push_back({{a[0], a[1], a[2]}, {a[3], a[4], a[5]}});
                }
            } else if (k == "nav") {
                if (ls >> navScale_ >> navOff_[0] >> navOff_[1] >> navOff_[2]) {
                    rd(dir + name + ".nav", navData_);
                }
            } else if (k == "sky") {
                int r, g, b;
                if (ls >> r >> g >> b) {
                    sky_[0] = uint8_t(r);
                    sky_[1] = uint8_t(g);
                    sky_[2] = uint8_t(b);
                }
            } else if (k == "sun") {
                float d[3];
                if (ls >> d[0] >> d[1] >> d[2]) {
                    const float l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                    if (l > 1e-4f) {
                        for (int i = 0; i < 3; ++i) {
                            sun_.dir[i] = d[i] / l;
                        }
                        sun_.declared = true;
                    }
                }
            } else if (k == "sun_angles") {
                float p, y;
                if (ls >> p >> y) {
                    const float r = 0.01745329252f, cp = std::cos(p * r);
                    sun_.dir[0] = -cp * std::cos(y * r);
                    sun_.dir[1] = -cp * std::sin(y * r);
                    sun_.dir[2] = -std::sin(p * r);
                    sun_.declared = true;
                }
            } else if (k == "sun_color" || k == "ambient") {
                float c[3];
                if (ls >> c[0] >> c[1] >> c[2]) {
                    float* o = k == "ambient" ? sun_.ambient : sun_.color;
                    for (int i = 0; i < 3; ++i) {
                        o[i] = std::min(2.f, std::max(0.f, c[i] / 255.f));
                    }
                }
            } else if (k == "nocollide") {
                std::string m;
                ls >> m;
                nocollide.insert(m);
            } else if (k == "hide") {
                std::string m;
                ls >> m;
                hide.insert(m);
            } else if (k == "surface") {
                std::string m, ty;
                ls >> m >> ty;

                static const struct {
                    const char* n;
                    char c;
                } kinds[] = {{"concrete", 'C'}, {"metal", 'M'}, {"dirt", 'D'},  {"vent", 'V'},
                             {"grate", 'G'},    {"tile", 'T'},  {"slosh", 'S'}, {"snow", 'N'}};

                char c = 0;
                for (const auto& kd : kinds) {
                    if (ty == kd.n) {
                        c = kd.c;
                    }
                }
                if (!c && ty.size() == 1) {
                    c = char(std::toupper((unsigned char)ty[0]));
                }
                if (c && !m.empty()) {
                    surfCfg[m] = c;
                }
            }
        }
    }
    if (!(scale_ > 0.f && scale_ < 1e5f)) {
        scale_ = 36.f;
    }

    std::vector<uint8_t> bspFile;
    if (rd && rd(dir + name + ".bsp", bspFile)) {
        BspMap b;
        if (!loadBsp(bspFile, dir, rd, b, err)) {
            return false;
        }
        scale_ = 1.f; // already in GoldSrc units
        tris_ = std::move(b.tris);
        clip_ = std::move(b.clip);
        brush_ = std::move(b.brush);
        brushSaved_.assign(brush_.size(), {});
        textures_ = std::move(b.textures);
        lm_ = std::move(b.frames);
        lmRgb_ = std::move(b.light);
        missing_ = b.missing;
        if (spawns_.empty()) {
            spawns_ = std::move(b.spawns); // spawn lines in the .cfg win
        }
        bombSites_.insert(bombSites_.end(), b.bombSites.begin(), b.bombSites.end());
        water_.insert(water_.end(), b.water.begin(), b.water.end());
        ladders_.insert(ladders_.end(), b.ladders.begin(), b.ladders.end());
        if (navData_.empty()) {
            rd(dir + name + ".nav", navData_);
        }
        for (int i = 0; i < 3; ++i) {
            mins_[i] = 1e30f;
            maxs_[i] = -1e30f;
        }
        for (const Tri& t : tris_) {
            for (int v = 0; v < 3; ++v) {
                for (int i = 0; i < 3; ++i) {
                    mins_[i] = std::fmin(mins_[i], t.p[v][i]);
                    maxs_[i] = std::fmax(maxs_[i], t.p[v][i]);
                }
            }
        }
        return true;
    }

    glb::Model g;
    std::string e;
    if (!g.load(dir + name + ".glb", &e, rd)) {
        if (err) {
            *err = e;
        }
        return false;
    }

    Texture fb;
    fb.name = "(none)";
    fb.w = fb.h = 2;
    fb.rgba = {200, 200, 200, 255, 120, 120, 120, 255, 120, 120, 120, 255, 200, 200, 200, 255};
    textures_.push_back(fb);
    std::vector<int> matTex(g.materials.size(), 0);
    for (size_t i = 0; i < g.materials.size(); ++i) {
        const glb::Material& m = g.materials[i];
        Texture t;
        t.name = m.name.empty() ? "material_" + std::to_string(i) : m.name;
        bool ok = false;
        int img = m.baseColorTexture >= 0 ? g.textureImage[size_t(m.baseColorTexture)] : -1;
        if (img >= 0) {
            const glb::Image& im = g.images[size_t(img)];
            if (!im.data.empty()) {
                ok = decode(im.data, t);
            } else if (!im.uri.empty()) {
                std::vector<uint8_t> b;
                if (rd && rd(dir + im.uri, b)) {
                    ok = decode(b, t);
                }
            }
        }
        if (!ok) {
            std::vector<uint8_t> b;
            if (rd && rd(dir + name + "/" + t.name + ".png", b)) {
                ok = decode(b, t);
            }
        }
        if (!ok) {
            ++missing_;
            t.w = t.h = 1;
            t.rgba = {uint8_t(m.baseColor[0] * 255), uint8_t(m.baseColor[1] * 255),
                      uint8_t(m.baseColor[2] * 255), 255};
        }
        {
            auto sc = surfCfg.find(t.name);
            if (sc != surfCfg.end()) {
                t.surf = sc->second;
            }
        }
        matTex[i] = int(textures_.size());
        textures_.push_back(std::move(t));
    }

    for (int i = 0; i < 3; ++i) {
        mins_[i] = 1e30f;
        maxs_[i] = -1e30f;
    }
    const float S = scale_;
    g.forEachPrimitive([&](const glb::Primitive& p, const float* m) {
        const std::string mname =
            p.material >= 0 ? textures_[size_t(matTex[size_t(p.material)])].name : "";
        if (hide.count(mname)) {
            return;
        }
        bool solid = !nocollide.count(mname);
        int tex = p.material >= 0 ? matTex[size_t(p.material)] : 0;
        for (size_t k = 0; k + 2 < p.idx.size(); k += 3) {
            Tri t;
            t.tex = tex;
            t.solid = solid;
            for (int v = 0; v < 3; ++v) {
                uint32_t vi = p.idx[k + size_t(v)];
                const float* x = &p.pos[vi * 3];
                float w[3];
                for (int r = 0; r < 3; ++r) {
                    w[r] = m[r] * x[0] + m[4 + r] * x[1] + m[8 + r] * x[2] + m[12 + r];
                }
                t.p[v][0] = w[0] * S;
                t.p[v][1] = -w[2] * S;
                t.p[v][2] = w[1] * S;
                t.uv[v][0] = p.uv.empty() ? 0.f : p.uv[vi * 2];
                t.uv[v][1] = p.uv.empty() ? 0.f : p.uv[vi * 2 + 1];
                for (int a = 0; a < 3; ++a) {
                    mins_[a] = std::fmin(mins_[a], t.p[v][a]);
                    maxs_[a] = std::fmax(maxs_[a], t.p[v][a]);
                }
            }
            float e1[3], e2[3];
            for (int a = 0; a < 3; ++a) {
                e1[a] = t.p[1][a] - t.p[0][a];
                e2[a] = t.p[2][a] - t.p[0][a];
            }
            float n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2],
                          e1[0] * e2[1] - e1[1] * e2[0]};
            float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            if (l < 1e-6f) {
                continue;
            }
            for (int a = 0; a < 3; ++a) {
                t.n[a] = n[a] / l;
            }
            tris_.push_back(t);
        }
    });
    if (tris_.empty()) {
        if (err) {
            *err = "map has no triangles";
        }
        return false;
    }

    const uint32_t luxels = buildLightFrames(tris_, lm_);
    std::vector<uint8_t> lb;
    if (rd && rd(dir + name + ".lm", lb)) {
        uint32_t hd[4] = {};
        const bool okHead = lb.size() >= 16 && std::memcmp(lb.data(), "CSLM", 4) == 0;
        if (okHead) {
            std::memcpy(hd, lb.data() + 4, 12);
        }
        if (okHead && hd[0] == 1 && hd[1] == tris_.size() && hd[2] == luxels &&
            lb.size() == 16 + size_t(luxels) * 3) {
            lmRgb_.assign(lb.begin() + 16, lb.end());
        } else {
            lmStale_ = true;
        }
    }
    return true;
}

} // namespace map

namespace map {

int Map::brushOfTri(int tri) const {
    for (size_t i = 0; i < brush_.size(); ++i) {
        const BrushEnt& b = brush_[i];
        if (b.triCount > 0 && tri >= b.triFirst && tri < b.triFirst + b.triCount) {
            return int(i);
        }
    }
    return -1;
}

void Map::hideBrush(int i) {
    if (i < 0 || size_t(i) >= brush_.size() || !brushSaved_[size_t(i)].empty()) {
        return;
    }
    const BrushEnt& b = brush_[size_t(i)];
    auto& save = brushSaved_[size_t(i)];
    for (int k = b.triFirst; k < b.triFirst + b.triCount && size_t(k) < tris_.size(); ++k) {
        Tri& t = tris_[size_t(k)];
        save.push_back(t);
        t.solid = false;
        for (int a = 0; a < 3; ++a) { // collapsed to a point: nothing left to draw
            t.p[1][a] = t.p[0][a];
            t.p[2][a] = t.p[0][a];
        }
    }
}

void Map::restoreBrush(int i) {
    if (i < 0 || size_t(i) >= brush_.size() || brushSaved_[size_t(i)].empty()) {
        return;
    }
    const BrushEnt& b = brush_[size_t(i)];
    auto& save = brushSaved_[size_t(i)];
    for (size_t k = 0; k < save.size(); ++k) {
        tris_[size_t(b.triFirst) + k] = save[k];
    }
    save.clear();
}

} // namespace map
