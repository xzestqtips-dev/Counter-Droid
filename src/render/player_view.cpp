#include "render/player_view.h"
#include <algorithm>
#include <cmath>
#include "render/viewmodel_math.h"

namespace pv {
namespace {
struct P {
    float x, y, iz, uz, vz;
};

float edge(const P& a, const P& b, float x, float y) {
    return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);
}

void tri(wr::Framebuffer& fb, const P* p, const mdl::Texture& t, const float* light) {
    const float area = edge(p[0], p[1], p[2].x, p[2].y);
    if (std::fabs(area) < 1e-4f) {
        return;
    }
    const int x0 = std::max(0, int(std::floor(std::min({p[0].x, p[1].x, p[2].x})))),
              x1 = std::min(fb.w - 1, int(std::ceil(std::max({p[0].x, p[1].x, p[2].x}))));
    const int y0 = std::max(0, int(std::floor(std::min({p[0].y, p[1].y, p[2].y})))),
              y1 = std::min(fb.h - 1, int(std::ceil(std::max({p[0].y, p[1].y, p[2].y}))));
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const float a = edge(p[1], p[2], x + .5f, y + .5f) / area,
                        b = edge(p[2], p[0], x + .5f, y + .5f) / area, c = 1.f - a - b;
            if (a < 0 || b < 0 || c < 0) {
                continue;
            }
            const size_t i = size_t(y) * fb.w + x;
            const float iz = a * p[0].iz + b * p[1].iz + c * p[2].iz;
            if (iz <= fb.invz[i]) {
                continue;
            }
            float u = (a * p[0].uz + b * p[1].uz + c * p[2].uz) / iz,
                  v = (a * p[0].vz + b * p[1].vz + c * p[2].vz) / iz;
            const int tx = std::clamp(int(u * t.width), 0, t.width - 1),
                      ty = std::clamp(int(v * t.height), 0, t.height - 1);
            const uint8_t* s = &t.rgba[(size_t(ty) * t.width + tx) * 4];
            if (s[3] < 128) {
                continue;
            }
            uint32_t out = 0xFF000000u;
            for (int k = 0; k < 3; ++k) {
                out |= uint32_t(std::min(255, int(s[k] * light[k]))) << (8 * k);
            }
            fb.px[i] = out;
            fb.invz[i] = iz;
        }
    }
}

bool floorBelow(const map::Map& m, const float p[3], float& outZ) {
    bool found = false;
    float best = -1e30f;
    for (const map::Tri& t : m.tris()) {
        if (!t.solid || t.n[2] < 0.3f) {
            continue;
        }
        if (p[0] < std::min({t.p[0][0], t.p[1][0], t.p[2][0]}) ||
            p[0] > std::max({t.p[0][0], t.p[1][0], t.p[2][0]})) {
            continue;
        }
        if (p[1] < std::min({t.p[0][1], t.p[1][1], t.p[2][1]}) ||
            p[1] > std::max({t.p[0][1], t.p[1][1], t.p[2][1]})) {
            continue;
        }
        const float z =
            t.p[0][2] - (t.n[0] * (p[0] - t.p[0][0]) + t.n[1] * (p[1] - t.p[0][1])) / t.n[2];
        if (z > p[2] + 8.f || z <= best) {
            continue;
        }
        const float ax = t.p[1][0] - t.p[0][0], ay = t.p[1][1] - t.p[0][1],
                    bx = t.p[2][0] - t.p[0][0], by = t.p[2][1] - t.p[0][1];
        const float det = ax * by - ay * bx;
        if (std::fabs(det) < 1e-6f) {
            continue;
        }
        const float dx = p[0] - t.p[0][0], dy = p[1] - t.p[0][1];
        const float u = (dx * by - dy * bx) / det, v = (ax * dy - ay * dx) / det;
        if (u < 0.f || v < 0.f || u + v > 1.f) {
            continue;
        }
        best = z;
        found = true;
    }
    outZ = best;
    return found;
}

const char* animExt(const std::string& w) {
    static const char* const table[][2] = {
        {"p228", "onehanded"},      {"glock18", "onehanded"}, {"usp", "onehanded"},
        {"fiveseven", "onehanded"}, {"deagle", "onehanded"},  {"mac10", "onehanded"},
        {"tmp", "onehanded"},       {"elite", "dualpistols"}, {"scout", "rifle"},
        {"awp", "rifle"},           {"sg550", "rifle"},       {"m4a1", "rifle"},
        {"aug", "carbine"},         {"famas", "carbine"},     {"ump45", "carbine"},
        {"p90", "carbine"},         {"mp5", "mp5"},           {"g3sg1", "mp5"},
        {"sg552", "mp5"},           {"ak47", "ak47"},         {"galil", "ak47"},
        {"m3", "shotgun"},          {"xm1014", "m249"},       {"m249", "m249"},
        {"knife", "knife"},         {"hegrenade", "grenade"}, {"flashbang", "grenade"},
        {"smokegrenade", "grenade"}};
    for (const auto& e : table) {
        if (w == e[0]) {
            return e[1];
        }
    }
    return "rifle";
}

float aimBlend(float pitch) {
    return std::clamp((90.f - pitch) / 180.f, 0.f, 1.f);
}

float frameAt(const mdl::Sequence& q, float t) {
    if (q.numFrames <= 1) {
        return 0.f;
    }
    const float f = t * q.fps;
    return q.looping() ? std::fmod(f, float(q.numFrames - 1)) : std::min(f, float(q.numFrames - 1));
}
} // namespace

void PlayerView::play(Actor& a, Action act) {
    a.action = act;
    a.time = 0;
}

PlayerView::WeaponSlot* PlayerView::slotFor(const std::string& name) {
    auto it = slots_.find(name);
    if (it == slots_.end()) {
        WeaponSlot s;
        s.ext = animExt(name);
        s.ok = s.m.load(modelDir_ + "p_" + name + ".mdl", nullptr, rd_);
        it = slots_.emplace(name, std::move(s)).first;
    }
    return it->second.ok ? &it->second : nullptr;
}

float PlayerView::flinchDuration(const Actor& a) const {
    const mdl::Model& md = models_[a.model >= 0 && a.model < kModels ? a.model : 0];
    const int s = md.findSequence((a.variant & 1) ? "head_flinch" : "gut_flinch");
    return s >= 0 ? md.sequences()[s].duration() : 0.35f;
}

void PlayerView::drive(Actor& a, bool alive, bool hurt, float dt) {
    a.time += dt;
    Action want = Action::Idle;
    if (forced_) {
        want = forcedAction_;
    } else if (!alive) {
        want = Action::Death;
    } else if (hurt) {
        want = Action::Flinch;
    } else if (a.action == Action::Flinch) {
        const mdl::Model& md = models_[a.model >= 0 && a.model < kModels ? a.model : 0];
        const int s = md.findSequence("gut_flinch");
        if (s >= 0 && a.time < md.sequences()[s].duration()) {
            want = Action::Flinch;
        }
    }
    if (want != a.action || (want == Action::Flinch && hurt && !forced_)) {
        play(a, want);
        if (want == Action::Death) {
            a.variant = (a.variant + 1) % 3;
        }
        if (want == Action::Flinch) {
            a.variant ^= 1;
        }
    }
}

bool PlayerView::setWeapon(const std::string& name) {
    if (name == weaponName_) {
        return hasWeapon_;
    }
    weaponName_ = name;
    ext_ = animExt(name);
    weapon_ = mdl::Model();
    hasWeapon_ = weapon_.load(modelDir_ + "p_" + name + ".mdl", nullptr, rd_);
    return hasWeapon_;
}

int PlayerView::load(const std::string& dir, const mdl::FileReader& rd) {
    static const char* const names[kModels] = {"terror", "leet", "arctic", "guerilla",
                                               "urban",  "gsg9", "sas",    "gign"};
    {
        std::string d = dir;
        while (!d.empty() && (d.back() == '/' || d.back() == '\\')) {
            d.pop_back();
        }
        const size_t cut = d.find_last_of("/\\");
        modelDir_ = cut == std::string::npos ? std::string() : d.substr(0, cut + 1);
    }
    rd_ = rd;
    weaponName_.clear();
    int n = 0;
    for (int i = 0; i < kModels; ++i) {
        const std::string nm = names[i];
        ok_[i] = models_[i].load(dir + nm + "/" + nm + ".mdl", nullptr, rd);
        n += ok_[i];
    }

    const mdl::Model* donor = nullptr;
    for (int i = 0; i < kModels && !donor; ++i) {
        if (ok_[i] && !models_[i].sequences().empty()) {
            donor = &models_[i];
        }
    }
    for (int i = 0; donor && i < kModels; ++i) {
        if (ok_[i] && models_[i].sequences().empty()) {
            models_[i].shareAnimations(*donor);
        }
    }
    return n;
}

int PlayerView::render(const map::Map* m, const std::vector<Actor>& actors, const wr::Camera& cam,
                       wr::Framebuffer& fb) {
    const float k = 0.01745329252f;
    const float cp = std::cos(cam.pitch * k), sp = std::sin(cam.pitch * k),
                cy = std::cos(cam.yaw * k), sy = std::sin(cam.yaw * k), cr = std::cos(cam.roll * k),
                sr = std::sin(cam.roll * k);
    const float f[3] = {cp * cy, cp * sy, -sp};
    const float r[3] = {-sr * sp * cy + cr * sy, -sr * sp * sy - cr * cy, -sr * cp};
    const float u[3] = {cr * sp * cy + sr * sy, cr * sp * sy - sr * cy, cr * cp};
    auto dot = [](const float* a, const float* b) {
        return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    };
    const float F = fb.w * 0.5f / std::tan(cam.fov * 0.5f * k);
    int drawn = 0;
    used_ = 0;
    for (const Actor& a : actors) {
        if (a.model < 0 || a.model >= kModels || !ok_[a.model]) {
            continue;
        }
        const float d[3] = {a.pos[0] - cam.eye[0], a.pos[1] - cam.eye[1], a.pos[2] - cam.eye[2]};
        const float z = dot(f, d);
        if (z < -48.f || std::fabs(dot(r, d)) > z * fb.w * 0.5f / F + 64.f) {
            continue;
        }
        Skinned* skp = nullptr;
        if (!prepare(a, skp)) {
            continue;
        }
        Skinned& sk = *skp;
        const mdl::Model& md = models_[a.model];
        float light[3] = {1, 1, 1};
        if (m && wr::lightAtPoint(*m, a.pos, light)) {
            for (float& c : light) {
                c = std::clamp(c, 0.25f, 1.2f);
            }
        }
        const float ac = std::cos(a.yaw * k), as = std::sin(a.yaw * k);
        const float full[3] = {1.f, 1.f, 1.f};
        auto draw = [&](const mdl::Model& mm, const mdl::MeshBuffer& mesh) {
            for (const mdl::DrawBatch& b : mesh.batches) {
                if (b.texture < 0 || b.texture >= int(mm.textures().size())) {
                    continue;
                }
                for (uint32_t i = b.first; i + 2 < b.first + b.count; i += 3) {
                    P p[3];
                    bool clip = false;
                    const bool chrome = (b.flags & mdl::NF_CHROME) != 0;
                    for (int j = 0; j < 3; ++j) {
                        const mdl::DrawVertex& v = mesh.verts[i + j];
                        const float w[3] = {d[0] + v.x * ac - v.y * as, d[1] + v.x * as + v.y * ac,
                                            d[2] + v.z};
                        const float vz = dot(f, w);
                        if (vz < 4.f) {
                            clip = true;
                            break;
                        }
                        float tu = v.u, tv = v.v;
                        if (chrome) {
                            const float nw[3] = {v.nx * ac - v.ny * as, v.nx * as + v.ny * ac,
                                                 v.nz};
                            tu = (dot(r, nw) + 1.f) * 0.5f;
                            tv = (dot(u, nw) + 1.f) * 0.5f;
                        }
                        p[j] = {fb.w * 0.5f + dot(r, w) * F / vz, fb.h * 0.5f - dot(u, w) * F / vz,
                                1.f / vz, tu / vz, tv / vz};
                    }
                    if (!clip) {
                        tri(fb, p, mm.textures()[b.texture],
                            (b.flags & mdl::NF_FULLBRIGHT) ? full : light);
                    }
                }
            }
        };
        draw(md, sk.body);
        if (sk.gunModel) {
            draw(*sk.gunModel, sk.gun);
        }
        ++drawn;
    }
    return drawn;
}

bool PlayerView::pickSeqs(const mdl::Model& md, const Actor& a, const std::string& ext, int& up,
                          int& legs, bool& full, float& fu, float& fl) const {
    up = -1;
    legs = -1;
    full = false;
    auto aim = [&](const char* pre) {
        int s = md.findSequence(pre + ext);
        return s < 0 ? md.findSequence("ref_aim_" + ext) : s;
    };
    switch (a.action) {
    case Action::Idle:
        up = aim("ref_aim_");
        legs = md.findSequence("idle1");
        break;
    case Action::Walk:
        up = aim("ref_aim_");
        legs = md.findSequence("walk");
        break;
    case Action::Run:
        up = aim("ref_aim_");
        legs = md.findSequence("run");
        break;
    case Action::Crouch:
        up = aim("crouch_aim_");
        legs = md.findSequence("crouch_idle");
        break;
    case Action::CrouchRun:
        up = aim("crouch_aim_");
        legs = md.findSequence("crouchrun");
        break;
    case Action::Shoot: {
        const bool d = a.ducking;
        const int s = md.findSequence(std::string(d ? "crouch_shoot_" : "ref_shoot_") + ext);
        up = s >= 0 ? s : aim(d ? "crouch_aim_" : "ref_aim_");
        legs = md.findSequence(d ? (a.move ? "crouchrun" : "crouch_idle")
                                 : (a.move == 2 ? "run" : a.move == 1 ? "walk" : "idle1"));
        break;
    }
    case Action::Reload:
        up = aim("ref_reload_");
        legs = md.findSequence("idle1");
        break;
    case Action::Flinch:
        up = md.findSequence((a.variant & 1) ? "head_flinch" : "gut_flinch");
        if (up < 0) {
            up = md.findSequence((a.variant & 1) ? "gut_flinch" : "head_flinch");
        }
        switch (a.gait) {
        case Action::Walk: legs = md.findSequence("walk"); break;
        case Action::Run: legs = md.findSequence("run"); break;
        case Action::Crouch: legs = md.findSequence("crouch_idle"); break;
        case Action::CrouchRun: legs = md.findSequence("crouchrun"); break;
        default: legs = md.findSequence("idle1"); break;
        }
        if (legs < 0) {
            legs = md.findSequence("idle1");
        }
        break;
    case Action::Jump:
        up = md.findSequence("jump");
        full = true;
        break;
    case Action::Death:
        up = md.findSequence(std::string("death") + char('1' + (a.variant % 3 + 3) % 3));
        full = true;
        break;
    case Action::CrouchDeath:
        up = md.findSequence("crouch_die");
        full = true;
        break;
    default: break;
    }
    if (up < 0 || (!full && legs < 0)) {
        return false;
    }
    fu = frameAt(md.sequences()[up], a.time);
    fl = full ? 0.f
              : frameAt(md.sequences()[legs], a.action == Action::Flinch ? a.gaitTime : a.time);
    return true;
}

bool PlayerView::poseReference(const mdl::Model& ref, const Actor& a,
                               std::vector<mdl::Mat34>& out) const {
    std::string ext = ext_;
    if (!a.weapon.empty()) {
        ext = animExt(a.weapon);
    }
    int up, legs;
    bool full;
    float fu, fl;
    if (!pickSeqs(ref, a, ext, up, legs, full, fu, fl)) {
        return false;
    }
    if (full) {
        ref.pose(up, fu, out);
    } else {
        ref.poseGait(up, fu, aimBlend(a.pitch), legs, fl, out);
    }
    return true;
}

bool PlayerView::prepare(const Actor& a, Skinned*& out) {
    const mdl::Model& md = models_[a.model];
    const mdl::Model* gun = nullptr;
    std::string ext = ext_;
    if (!a.weapon.empty()) {
        if (WeaponSlot* ws = slotFor(a.weapon)) {
            gun = &ws->m;
            ext = ws->ext;
        }
    } else if (hasWeapon_) {
        gun = &weapon_;
    }
    int up, legs;
    bool full;
    float fu, fl;
    if (!pickSeqs(md, a, ext, up, legs, full, fu, fl)) {
        return false;
    }
    const float blend = aimBlend(a.pitch);
    for (size_t i = 0; i < used_; ++i) {
        const Skinned& c = cache_[i];
        if (c.model == a.model && c.up == up && c.legs == legs && c.fu == fu && c.fl == fl &&
            c.blend == blend && c.gunModel == gun) {
            out = &cache_[i];
            return true;
        }
    }
    if (used_ == cache_.size()) {
        cache_.emplace_back();
    }
    Skinned& sk = cache_[used_++];
    sk.model = a.model;
    sk.up = up;
    sk.legs = legs;
    sk.fu = fu;
    sk.fl = fl;
    sk.blend = blend;
    sk.gunModel = gun;
    if (full) {
        md.pose(up, fu, bones_);
    } else {
        md.poseGait(up, fu, blend, legs, fl, bones_);
    }
    md.buildMesh(0, 0, bones_, sk.body);
    sk.gun.clear();
    if (gun) {
        const int n = gun->poseMerged(md, bones_, held_);
        if (a.weapon.empty()) {
            matched_ = n;
        }
        if (n) {
            gun->buildMesh(0, 0, held_, sk.gun);
        }
    }
    out = &sk;
    return true;
}

void PlayerView::buildShadow() {
    if (!shadowMesh_.verts.empty()) {
        return;
    }
    constexpr int kSeg = 20;
    auto V = [](float x, float y) {
        mdl::DrawVertex v{};
        v.x = x;
        v.y = y;
        v.z = 0.f;
        v.nz = 1.f;
        v.u = 0.5f;
        v.v = 0.5f;
        return v;
    };
    for (int i = 0; i < kSeg; ++i) {
        const float a0 = 6.2831853f * i / kSeg, a1 = 6.2831853f * (i + 1) / kSeg;
        shadowMesh_.verts.push_back(V(0.f, 0.f));
        shadowMesh_.verts.push_back(V(std::cos(a0), std::sin(a0)));
        shadowMesh_.verts.push_back(V(std::cos(a1), std::sin(a1)));
    }
    mdl::DrawBatch b;
    b.texture = 0;
    b.flags = 0;
    b.first = 0;
    b.count = uint32_t(shadowMesh_.verts.size());
    shadowMesh_.batches.push_back(b);
    mdl::Texture t;
    t.name = "shadow";
    t.width = 1;
    t.height = 1;
    t.flags = 0;
    t.rgba = {0, 0, 0, 255};
    shadowTex_.assign(1, t);
}

int PlayerView::collect(const map::Map* m, const std::vector<Actor>& actors, const wr::Camera& cam,
                        float aspect, std::vector<gw::MeshItem>& out) {
    const float k = 0.01745329252f;
    float f[3], r[3], u[3];
    vm::angleVectors(cam.pitch, cam.yaw, cam.roll, f, r, u);
    auto dot = [](const float* a, const float* b) {
        return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    };
    const float tanH = std::tan(cam.fov * 0.5f * k), tanV = tanH / (aspect > 0.f ? aspect : 1.f);
    int drawn = 0;
    used_ = 0;
    for (const Actor& a : actors) {
        if (a.model < 0 || a.model >= kModels || !ok_[a.model]) {
            continue;
        }
        const float d[3] = {a.pos[0] - cam.eye[0], a.pos[1] - cam.eye[1], a.pos[2] - cam.eye[2]};
        const float z = dot(f, d);
        if (z < -48.f || std::fabs(dot(r, d)) > z * tanH + 64.f ||
            std::fabs(dot(u, d)) > z * tanV + 80.f) {
            continue;
        }
        Skinned* sk = nullptr;
        if (!prepare(a, sk)) {
            continue;
        }
        gw::MeshItem it;
        if (m && wr::lightAtPoint(*m, a.pos, it.light)) {
            for (float& c : it.light) {
                c = std::clamp(c, 0.25f, 1.2f);
            }
        }
        const float ac = std::cos(a.yaw * k), as = std::sin(a.yaw * k);
        it.axis[0][0] = ac;
        it.axis[0][1] = as;
        it.axis[0][2] = 0;
        it.axis[1][0] = -as;
        it.axis[1][1] = ac;
        it.axis[1][2] = 0;
        it.axis[2][0] = 0;
        it.axis[2][1] = 0;
        it.axis[2][2] = 1;
        for (int i = 0; i < 3; ++i) {
            it.pos[i] = a.pos[i];
        }
        it.radius = 96.f;
        it.mesh = &sk->body;
        it.tex = &models_[a.model].textures();
        out.push_back(it);
        if (!sk->gun.verts.empty() && sk->gunModel) {
            it.mesh = &sk->gun;
            it.tex = &sk->gunModel->textures();
            out.push_back(it);
        }
        if (m) {
            float fz = 0.f;
            if (floorBelow(*m, a.pos, fz)) {
                buildShadow();
                const float h = std::max(0.f, a.pos[2] - fz);
                const float s = std::clamp(1.f - (h - 40.f) / 200.f, 0.4f, 1.f);
                gw::MeshItem sh;
                const float R = 15.f * s;
                sh.axis[0][0] = R;
                sh.axis[0][1] = 0;
                sh.axis[0][2] = 0;
                sh.axis[1][0] = 0;
                sh.axis[1][1] = R;
                sh.axis[1][2] = 0;
                sh.axis[2][0] = 0;
                sh.axis[2][1] = 0;
                sh.axis[2][2] = 1;
                sh.pos[0] = a.pos[0];
                sh.pos[1] = a.pos[1];
                sh.pos[2] = fz + 0.6f + 0.004f * std::max(0.f, z);
                sh.light[0] = sh.light[1] = sh.light[2] = 1.f;
                sh.alpha = 0.45f * s;
                sh.radius = R + 8.f;
                sh.mesh = &shadowMesh_;
                sh.tex = &shadowTex_;
                out.push_back(sh);
            }
        }
        ++drawn;
    }
    return drawn;
}
} // namespace pv
