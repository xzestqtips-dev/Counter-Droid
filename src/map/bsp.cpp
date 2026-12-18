// GoldSrc BSP v30 loader: geometry, textures (embedded or WAD3), spawns, ladders, water and the compiled lightmaps.
#include "map/bsp.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

namespace map {
namespace {

using Bytes = std::vector<uint8_t>;
using Ent = std::map<std::string, std::string>;

template <class T> T get(const Bytes& b, size_t at) {
    T v{};
    if (at <= b.size() && sizeof(T) <= b.size() - at) {
        std::memcpy(&v, b.data() + at, sizeof(T));
    }
    return v;
}

std::string lower(std::string s) {
    for (char& c : s) {
        c = char(std::tolower((unsigned char)c));
    }
    return s;
}

std::string name16(const Bytes& b, size_t at) {
    std::string s;
    for (size_t i = at; i < at + 16 && i < b.size() && b[i]; ++i) {
        s += char(b[i]);
    }
    return s;
}

// miptex: name[16], w, h, 4 mip offsets, indices, u16 colour count, palette
bool miptex(const Bytes& b, size_t at, Texture& t) {
    const uint32_t w = get<uint32_t>(b, at + 16), h = get<uint32_t>(b, at + 20), o0 = get<uint32_t>(b, at + 24),
                   o3 = get<uint32_t>(b, at + 36);
    if (!o0 || !w || !h || w > 4096 || h > 4096) {
        return false;
    }
    const size_t pix = at + o0, pal = at + o3 + size_t(w / 8) * (h / 8) + 2;
    if (pix + size_t(w) * h > b.size() || pal + 768 > b.size()) {
        return false;
    }
    const bool cut = t.name[0] == '{';
    t.w = int(w);
    t.h = int(h);
    t.masked = cut;
    t.rgba.resize(size_t(w) * h * 4);
    for (size_t i = 0; i < size_t(w) * h; ++i) {
        const uint8_t c = b[pix + i];
        std::memcpy(&t.rgba[i * 4], &b[pal + size_t(c) * 3], 3);
        t.rgba[i * 4 + 3] = cut && c == 255 ? 0 : 255;
    }
    return true;
}

bool fromWad(const Bytes& wad, Texture& t) {
    if (wad.size() < 12 || std::memcmp(wad.data(), "WAD3", 4) != 0) {
        return false;
    }
    const uint32_t n = get<uint32_t>(wad, 4), dirofs = get<uint32_t>(wad, 8);
    const std::string want = lower(t.name);
    for (uint32_t i = 0; i < n && dirofs + size_t(i + 1) * 32 <= wad.size(); ++i) {
        const size_t e = dirofs + size_t(i) * 32;
        if (lower(name16(wad, e + 16)) == want) {
            return miptex(wad, get<uint32_t>(wad, e), t);
        }
    }
    return false;
}

std::vector<Ent> entities(const std::string& s) {
    std::vector<Ent> out;
    Ent cur;
    std::string key;
    bool haveKey = false;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '{') {
            cur.clear();
            haveKey = false;
        } else if (s[i] == '}') {
            out.push_back(cur);
        } else if (s[i] == '"') {
            const size_t end = s.find('"', i + 1);
            if (end == std::string::npos) {
                break;
            }
            const std::string v = s.substr(i + 1, end - i - 1);
            if (haveKey) {
                cur[key] = v;
            } else {
                key = v;
            }
            haveKey = !haveKey;
            i = end;
        }
    }
    return out;
}

} // namespace

bool loadBsp(const Bytes& f, const std::string& dir, const FileReader& rd, BspMap& out, std::string* err) {
    auto fail = [&](const char* m) {
        if (err) {
            *err = m;
        }
        return false;
    };
    if (f.size() < 124 || get<int32_t>(f, 0) != 30) {
        return fail("not a GoldSrc BSP (version 30)");
    }
    size_t ofs[15], len[15];
    for (int i = 0; i < 15; ++i) {
        ofs[i] = get<uint32_t>(f, 4 + i * 8);
        len[i] = get<uint32_t>(f, 8 + i * 8);
        if (ofs[i] > f.size() || len[i] > f.size() - ofs[i]) {
            return fail("BSP is truncated");
        }
    }
    const std::vector<Ent> ents = entities(std::string(f.begin() + long(ofs[0]), f.begin() + long(ofs[0] + len[0])));
    auto val = [](const Ent& e, const char* k) {
        const auto it = e.find(k);
        return it == e.end() ? std::string() : it->second;
    };

    // WADs named by worldspawn, looked for beside the map and one folder up
    std::vector<Bytes> wads;
    if (!ents.empty() && rd) {
        std::string list = val(ents[0], "wad") + ";";
        std::string cur;
        // the folder above maps/, spelled without "..": Android APK assets cannot resolve it
        std::string up = dir.substr(0, dir.empty() ? 0 : dir.size() - 1);
        up.erase(up.find_last_of('/') + 1);
        for (char c : list) {
            if (c != ';') {
                cur += c == '\\' ? '/' : c;
                continue;
            }
            const std::string base = cur.substr(cur.find_last_of('/') + 1);
            cur.clear();
            Bytes w;
            if (!base.empty() && (rd(dir + base, w) || rd(up + base, w) || rd(dir + lower(base), w) ||
                                  rd(up + lower(base), w))) {
                wads.push_back(std::move(w));
            }
        }
    }

    Texture none;
    none.name = "(none)";
    none.w = none.h = 2;
    none.rgba = {200, 200, 200, 255, 120, 120, 120, 255, 120, 120, 120, 255, 200, 200, 200, 255};
    const uint32_t ntex = len[2] >= 4 ? get<uint32_t>(f, ofs[2]) : 0;
    if (ntex > 4096) {
        return fail("BSP texture table is broken");
    }
    std::vector<int> sizeW(ntex, 16), sizeH(ntex, 16);
    out.textures.push_back(none);
    for (uint32_t i = 0; i < ntex; ++i) {
        const int32_t o = get<int32_t>(f, ofs[2] + 4 + i * 4);
        Texture t = none;
        if (o >= 0) {
            const size_t at = ofs[2] + size_t(o);
            t.name = name16(f, at);
            if (t.name.empty()) {
                t.name = "(none)";
            }
            sizeW[i] = std::max(1, int(get<uint32_t>(f, at + 16)));
            sizeH[i] = std::max(1, int(get<uint32_t>(f, at + 20)));
            bool ok = miptex(f, at, t);
            for (size_t w = 0; !ok && w < wads.size(); ++w) {
                ok = fromWad(wads[w], t);
            }
            if (!ok) {
                ++out.missing;
            }
        }
        out.textures.push_back(std::move(t));
    }

    struct Src { // lighting of the face a triangle came from
        float s[4], t[4];
        int smin, tmin, w, h;
        size_t at;
        bool lit;
    };
    std::vector<Src> src;

    const size_t nmodels = len[14] / 64, nfaces = len[7] / 20;
    auto model = [&](size_t m, const float* off, bool solid) {
        const size_t mo = ofs[14] + m * 64;
        const int first = get<int32_t>(f, mo + 56), count = get<int32_t>(f, mo + 60);
        for (int i = first; i >= 0 && i < first + count && size_t(i) < nfaces; ++i) {
            const size_t fo = ofs[7] + size_t(i) * 20;
            const uint16_t plane = get<uint16_t>(f, fo), back = get<uint16_t>(f, fo + 2), ne = get<uint16_t>(f, fo + 8),
                           ti = get<uint16_t>(f, fo + 10);
            const int firstEdge = get<int32_t>(f, fo + 4), lightofs = get<int32_t>(f, fo + 16);
            const size_t tx = ofs[6] + size_t(ti) * 40;
            const uint32_t mip = get<uint32_t>(f, tx + 32);
            if (ne < 3 || mip >= ntex || firstEdge < 0) {
                continue;
            }
            const std::string tn = lower(out.textures[mip + 1].name);
            if (tn == "sky" || tn == "aaatrigger" || tn == "clip" || tn == "origin" || tn == "null") {
                continue;
            }
            std::vector<float> v(size_t(ne) * 3);
            for (int k = 0; k < ne; ++k) {
                const int se = get<int32_t>(f, ofs[13] + size_t(firstEdge + k) * 4);
                const uint16_t vi = get<uint16_t>(f, ofs[12] + size_t(std::abs(se)) * 4 + (se < 0 ? 2 : 0));
                for (int a = 0; a < 3; ++a) {
                    v[size_t(k) * 3 + size_t(a)] = get<float>(f, ofs[3] + size_t(vi) * 12 + size_t(a) * 4);
                }
            }
            Src s{};
            for (int a = 0; a < 4; ++a) {
                s.s[a] = get<float>(f, tx + size_t(a) * 4);
                s.t[a] = get<float>(f, tx + 16 + size_t(a) * 4);
            }
            float lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f};
            for (int k = 0; k < ne; ++k) {
                const float* p = &v[size_t(k) * 3];
                const float c[2] = {p[0] * s.s[0] + p[1] * s.s[1] + p[2] * s.s[2] + s.s[3],
                                    p[0] * s.t[0] + p[1] * s.t[1] + p[2] * s.t[2] + s.t[3]};
                for (int a = 0; a < 2; ++a) {
                    lo[a] = std::min(lo[a], c[a]);
                    hi[a] = std::max(hi[a], c[a]);
                }
            }
            s.smin = int(std::floor(lo[0] / 16.f));
            s.tmin = int(std::floor(lo[1] / 16.f));
            s.w = int(std::ceil(hi[0] / 16.f)) - s.smin + 1;
            s.h = int(std::ceil(hi[1] / 16.f)) - s.tmin + 1;
            s.lit = lightofs >= 0 && s.w > 0 && s.h > 0 && s.w < 256 && s.h < 256 &&
                    size_t(lightofs) + size_t(s.w) * size_t(s.h) * 3 <= len[8];
            s.at = s.lit ? ofs[8] + size_t(lightofs) : 0;

            float pn[3];
            for (int a = 0; a < 3; ++a) {
                pn[a] = get<float>(f, ofs[1] + size_t(plane) * 20 + size_t(a) * 4) * (back ? -1.f : 1.f);
            }
            for (int k = 1; k + 1 < ne; ++k) {
                Tri t;
                t.tex = int(mip) + 1;
                t.solid = solid && tn[0] != '!';
                const int ix[3] = {0, k + 1, k};
                for (int c = 0; c < 3; ++c) {
                    const float* p = &v[size_t(ix[c]) * 3];
                    for (int a = 0; a < 3; ++a) {
                        t.p[c][a] = p[a] + off[a];
                    }
                    t.uv[c][0] = (p[0] * s.s[0] + p[1] * s.s[1] + p[2] * s.s[2] + s.s[3]) / float(sizeW[mip]);
                    t.uv[c][1] = (p[0] * s.t[0] + p[1] * s.t[1] + p[2] * s.t[2] + s.t[3]) / float(sizeH[mip]);
                }
                float e1[3], e2[3];
                for (int a = 0; a < 3; ++a) {
                    e1[a] = t.p[1][a] - t.p[0][a];
                    e2[a] = t.p[2][a] - t.p[0][a];
                }
                float n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
                const float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                if (l < 1e-6f) {
                    continue;
                }
                if (n[0] * pn[0] + n[1] * pn[1] + n[2] * pn[2] < 0) { // keep the winding facing the plane normal
                    std::swap(t.p[1], t.p[2]);
                    std::swap(t.uv[1], t.uv[2]);
                }
                for (int a = 0; a < 3; ++a) {
                    t.n[a] = pn[a];
                }
                Src rel = s; // lighting is looked up in model space, so keep the entity offset in the plane constant
                rel.s[3] -= off[0] * s.s[0] + off[1] * s.s[1] + off[2] * s.s[2];
                rel.t[3] -= off[0] * s.t[0] + off[1] * s.t[1] + off[2] * s.t[2];
                out.tris.push_back(t);
                src.push_back(rel);
            }
        }
    };

    const float zero[3] = {0, 0, 0};
    if (nmodels) {
        model(0, zero, true);
    }
    for (const Ent& e : ents) {
        const std::string cls = val(e, "classname"), mdl = val(e, "model");
        float o[3] = {};
        std::sscanf(val(e, "origin").c_str(), "%f %f %f", &o[0], &o[1], &o[2]);
        if (cls == "info_player_start" || cls == "info_player_deathmatch") {
            float pitch = 0, yaw = 0;
            if (std::sscanf(val(e, "angles").c_str(), "%f %f", &pitch, &yaw) < 2) {
                std::sscanf(val(e, "angle").c_str(), "%f", &yaw);
            }
            out.spawns.push_back(Spawn{{o[0], o[1], o[2] - 34.f}, yaw, cls == "info_player_start"});
        }
        if (cls == "info_bomb_target") {
            out.bombSites.push_back({{o[0] - 200.f, o[1] - 200.f, o[2] - 64.f},
                                     {o[0] + 200.f, o[1] + 200.f, o[2] + 96.f}});
        }
        if (mdl.size() < 2 || mdl[0] != '*') {
            continue;
        }
        const size_t m = size_t(std::atoi(mdl.c_str() + 1));
        if (m >= nmodels) {
            continue;
        }
        Map::Volume box{};
        for (int a = 0; a < 3; ++a) {
            box.mn[a] = get<float>(f, ofs[14] + m * 64 + size_t(a) * 4) + o[a];
            box.mx[a] = get<float>(f, ofs[14] + m * 64 + 12 + size_t(a) * 4) + o[a];
        }
        if (cls == "func_bomb_target") {
            out.bombSites.push_back(box);
        } else if (cls == "func_ladder") {
            out.ladders.push_back(box);
        } else if (cls == "func_water") {
            out.water.push_back(box);
            model(m, o, false);
        } else if (cls == "func_illusionary") {
            model(m, o, false);
        } else if (cls == "func_breakable" || cls == "func_button" || cls == "func_buyzone" ||
                   cls == "trigger_multiple" || cls == "trigger_once") {
            Map::BrushEnt be;
            be.box = box;
            be.name = val(e, "targetname");
            be.target = val(e, "target");
            be.flags = std::atoi(val(e, "spawnflags").c_str());
            be.team = std::atoi(val(e, "team").c_str());
            if (cls == "func_breakable") {
                be.kind = Map::BrushEnt::Breakable;
                be.health = val(e, "health").empty() ? 1 : std::atoi(val(e, "health").c_str());
            } else if (cls == "func_button") {
                be.kind = Map::BrushEnt::Button;
            } else {
                be.kind = cls == "func_buyzone" ? Map::BrushEnt::BuyZone : Map::BrushEnt::Trigger;
            }
            if (be.kind == Map::BrushEnt::Breakable || be.kind == Map::BrushEnt::Button) {
                be.triFirst = int(out.tris.size());
                model(m, o, true);
                be.triCount = int(out.tris.size()) - be.triFirst;
            }
            out.brush.push_back(be);
        } else if (cls == "func_wall" || cls.compare(0, 9, "func_door") == 0) {
            model(m, o, true);
        }
    }
    // clipnode tree of the world model, for exact player-hull collision (includes clip brushes)
    if (nmodels && len[1] >= 20 && len[9] >= 8) {
        const size_t np = len[1] / 20, nn = len[9] / 8;
        out.clip.planes.resize(np * 4);
        for (size_t i = 0; i < np; ++i) {
            for (int a = 0; a < 4; ++a) {
                out.clip.planes[i * 4 + size_t(a)] = get<float>(f, ofs[1] + i * 20 + size_t(a) * 4);
            }
        }
        out.clip.nodes.resize(nn * 3);
        for (size_t i = 0; i < nn; ++i) {
            out.clip.nodes[i * 3] = get<int32_t>(f, ofs[9] + i * 8);
            out.clip.nodes[i * 3 + 1] = get<int16_t>(f, ofs[9] + i * 8 + 4);
            out.clip.nodes[i * 3 + 2] = get<int16_t>(f, ofs[9] + i * 8 + 6);
        }
        const int h1 = get<int32_t>(f, ofs[14] + 36 + 4), h3 = get<int32_t>(f, ofs[14] + 36 + 12);
        if (h1 >= 0 && h3 >= 0 && size_t(h1) < nn && size_t(h3) < nn) {
            out.clip.head[0] = h1;
            out.clip.head[1] = h3;
        } else {
            out.clip = ClipHulls();
        }
    }
    if (out.tris.empty()) {
        return fail("map has no triangles");
    }

    // resample the compiled 16-unit lightmaps into the engine's per-triangle luxels
    const uint32_t luxels = buildLightFrames(out.tris, out.frames);
    if (!len[8]) {
        return true;
    }
    out.light.assign(size_t(luxels) * 3, 128);
    for (size_t i = 0; i < out.tris.size(); ++i) {
        const TriLM& fr = out.frames[i];
        const Src& s = src[i];
        for (int j = 0; j < fr.h; ++j) {
            for (int x = 0; x < fr.w; ++x) {
                float p[3];
                for (int a = 0; a < 3; ++a) {
                    p[a] = fr.o[a] + fr.s[a] * (fr.smin + x * fr.lux) + fr.t[a] * (fr.tmin + j * fr.lux);
                }
                float rgb[3] = {60, 60, 60};
                if (s.lit) {
                    float u = (p[0] * s.s[0] + p[1] * s.s[1] + p[2] * s.s[2] + s.s[3]) / 16.f - float(s.smin);
                    float w = (p[0] * s.t[0] + p[1] * s.t[1] + p[2] * s.t[2] + s.t[3]) / 16.f - float(s.tmin);
                    u = std::min(std::max(u, 0.f), float(s.w - 1));
                    w = std::min(std::max(w, 0.f), float(s.h - 1));
                    const int u0 = int(u), w0 = int(w), u1 = std::min(u0 + 1, s.w - 1), w1 = std::min(w0 + 1, s.h - 1);
                    const float fu = u - u0, fw = w - w0;
                    for (int c = 0; c < 3; ++c) {
                        auto px = [&](int a, int b) { return float(f[s.at + size_t(b * s.w + a) * 3 + size_t(c)]); };
                        rgb[c] = (px(u0, w0) * (1 - fu) + px(u1, w0) * fu) * (1 - fw) +
                                 (px(u0, w1) * (1 - fu) + px(u1, w1) * fu) * fw;
                    }
                }
                for (int side = 0; side < 2; ++side) {
                    const size_t at = (size_t(fr.off) + size_t(side * fr.w * fr.h + j * fr.w + x)) * 3;
                    for (int c = 0; c < 3; ++c) { // gentle brightening, close to GoldSrc's gamma
                        out.light[at + size_t(c)] = uint8_t(255.f * std::pow(rgb[c] / 255.f, 0.8f) + 0.5f);
                    }
                }
            }
        }
    }
    return true;
}

} // namespace map
