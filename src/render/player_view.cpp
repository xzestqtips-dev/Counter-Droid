#include "render/player_view.h"
#include <algorithm>
#include <cmath>
#include "render/viewmodel_math.h"

namespace pv {
namespace {
struct P { float x, y, iz, uz, vz; };
float edge(const P& a, const P& b, float x, float y) { return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x); }
void tri(wr::Framebuffer& fb, const P* p, const mdl::Texture& t, const float* light) {
    const float area = edge(p[0], p[1], p[2].x, p[2].y);
    if (std::fabs(area) < 1e-4f) return;
    const int x0 = std::max(0, int(std::floor(std::min({p[0].x, p[1].x, p[2].x})))), x1 = std::min(fb.w - 1, int(std::ceil(std::max({p[0].x, p[1].x, p[2].x}))));
    const int y0 = std::max(0, int(std::floor(std::min({p[0].y, p[1].y, p[2].y})))), y1 = std::min(fb.h - 1, int(std::ceil(std::max({p[0].y, p[1].y, p[2].y}))));
    for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
        const float a = edge(p[1], p[2], x + .5f, y + .5f) / area, b = edge(p[2], p[0], x + .5f, y + .5f) / area, c = 1.f - a - b;
        if (a < 0 || b < 0 || c < 0) continue;
        const size_t i = size_t(y) * fb.w + x;
        const float iz = a * p[0].iz + b * p[1].iz + c * p[2].iz;
        if (iz <= fb.invz[i]) continue;
        float u = (a * p[0].uz + b * p[1].uz + c * p[2].uz) / iz, v = (a * p[0].vz + b * p[1].vz + c * p[2].vz) / iz;
        const int tx = std::clamp(int(u * t.width), 0, t.width - 1), ty = std::clamp(int(v * t.height), 0, t.height - 1);
        const uint8_t* s = &t.rgba[(size_t(ty) * t.width + tx) * 4];
        if (s[3] < 128) continue;
        uint32_t out = 0xFF000000u;
        for (int k = 0; k < 3; ++k) out |= uint32_t(std::min(255, int(s[k] * light[k]))) << (8 * k);
        fb.px[i] = out; fb.invz[i] = iz;
    }
}
// CS player animation set per weapon (the sequence name suffix)
const char* animExt(const std::string& w) {
    static const char* const table[][2] = {
        {"p228","onehanded"}, {"glock18","onehanded"}, {"usp","onehanded"}, {"fiveseven","onehanded"}, {"deagle","onehanded"},
        {"mac10","onehanded"}, {"tmp","onehanded"}, {"elite","dualpistols"}, {"scout","rifle"}, {"awp","rifle"}, {"sg550","rifle"},
        {"m4a1","rifle"}, {"aug","carbine"}, {"famas","carbine"}, {"ump45","carbine"}, {"p90","carbine"}, {"mp5","mp5"},
        {"g3sg1","mp5"}, {"sg552","mp5"}, {"ak47","ak47"}, {"galil","ak47"}, {"m3","shotgun"}, {"xm1014","m249"}, {"m249","m249"},
        {"knife","knife"}, {"hegrenade","grenade"}, {"flashbang","grenade"}, {"smokegrenade","grenade"}};
    for (const auto& e : table) if (w == e[0]) return e[1];
    return "rifle";
}
// Frame to show at `t` seconds: looping sequences wrap, one-shots hold their last frame.
float frameAt(const mdl::Sequence& q, float t) {
    if (q.numFrames <= 1) return 0.f;
    const float f = t * q.fps;
    return q.looping() ? std::fmod(f, float(q.numFrames - 1)) : std::min(f, float(q.numFrames - 1));
}
}

void PlayerView::play(Actor& a, Action act) { a.action = act; a.time = 0; }

PlayerView::WeaponSlot* PlayerView::slotFor(const std::string& name) {
    auto it = slots_.find(name);
    if (it == slots_.end()) {
        WeaponSlot s; s.ext = animExt(name);
        s.ok = s.m.load(modelDir_ + "p_" + name + ".mdl", nullptr, rd_);
        it = slots_.emplace(name, std::move(s)).first;
    }
    return it->second.ok ? &it->second : nullptr;
}

void PlayerView::drive(Actor& a, bool alive, bool hurt, float dt) {
    a.time += dt;
    Action want = Action::Idle;
    if (forced_) want = forcedAction_;
    else if (!alive) want = Action::Death;
    else if (hurt) want = Action::Flinch;
    else if (a.action == Action::Flinch) {                 // let a flinch play out
        const mdl::Model& md = models_[a.model >= 0 && a.model < kModels ? a.model : 0];
        const int s = md.findSequence("gut_flinch");
        if (s >= 0 && a.time < md.sequences()[s].duration()) want = Action::Flinch;
    }
    if (want != a.action || (want == Action::Flinch && hurt && !forced_)) {
        play(a, want);
        if (want == Action::Death) a.variant = (a.variant + 1) % 3;   // death1..3
        if (want == Action::Flinch) a.variant ^= 1;                    // gut / head
    }
}

bool PlayerView::setWeapon(const std::string& name) {
    if (name == weaponName_) return hasWeapon_;
    weaponName_ = name; ext_ = animExt(name);
    weapon_ = mdl::Model();
    hasWeapon_ = weapon_.load(modelDir_ + "p_" + name + ".mdl", nullptr, rd_);
    return hasWeapon_;
}

int PlayerView::load(const std::string& dir, const mdl::FileReader& rd) {
    static const char* const names[kModels] = {"terror", "leet", "arctic", "guerilla", "urban", "gsg9", "sas", "gign"};
    {   // parent folder of the player dir, resolved here: APK assets do not understand "models/player/../p_x.mdl"
        std::string d = dir; while (!d.empty() && (d.back() == '/' || d.back() == '\\')) d.pop_back();
        const size_t cut = d.find_last_of("/\\");
        modelDir_ = cut == std::string::npos ? std::string() : d.substr(0, cut + 1);
    }
    rd_ = rd; weaponName_.clear();
    int n = 0;
    for (int i = 0; i < kModels; ++i) {
        const std::string nm = names[i];
        ok_[i] = models_[i].load(dir + nm + "/" + nm + ".mdl", nullptr, rd);
        n += ok_[i];
    }
    // One shared animation set: the first model that still has sequences donates them to the stripped ones
    // (tools/strip_player_anims.py). Models that kept their own sequences are left alone.
    const mdl::Model* donor = nullptr;
    for (int i = 0; i < kModels && !donor; ++i) if (ok_[i] && !models_[i].sequences().empty()) donor = &models_[i];
    for (int i = 0; donor && i < kModels; ++i) if (ok_[i] && models_[i].sequences().empty()) models_[i].shareAnimations(*donor);
    return n;
}

int PlayerView::render(const map::Map* m, const std::vector<Actor>& actors, const wr::Camera& cam, wr::Framebuffer& fb) {
    const float k = 0.01745329252f;
    const float cp = std::cos(cam.pitch * k), sp = std::sin(cam.pitch * k), cy = std::cos(cam.yaw * k), sy = std::sin(cam.yaw * k),
                cr = std::cos(cam.roll * k), sr = std::sin(cam.roll * k);
    const float f[3] = {cp * cy, cp * sy, -sp};
    const float r[3] = {-sr * sp * cy + cr * sy, -sr * sp * sy - cr * cy, -sr * cp};
    const float u[3] = {cr * sp * cy + sr * sy, cr * sp * sy - sr * cy, cr * cp};
    auto dot = [](const float* a, const float* b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; };
    const float F = fb.w * 0.5f / std::tan(cam.fov * 0.5f * k);
    int drawn = 0;
    used_ = 0;
    for (const Actor& a : actors) {
        if (a.model < 0 || a.model >= kModels || !ok_[a.model]) continue;
        const float d[3] = {a.pos[0] - cam.eye[0], a.pos[1] - cam.eye[1], a.pos[2] - cam.eye[2]};
        const float z = dot(f, d);
        if (z < -48.f || std::fabs(dot(r, d)) > z * fb.w * 0.5f / F + 64.f) continue;   // outside the view
        Skinned* skp = nullptr;
        if (!prepare(a, skp)) continue;
        Skinned& sk = *skp; const mdl::Model& md = models_[a.model];
        float light[3] = {1, 1, 1};
        if (m && wr::lightAtPoint(*m, a.pos, light)) for (float& c : light) c = std::clamp(c, 0.25f, 1.2f);
        const float ac = std::cos(a.yaw * k), as = std::sin(a.yaw * k);
        const float full[3] = {1.f, 1.f, 1.f};
        auto draw = [&](const mdl::Model& mm, const mdl::MeshBuffer& mesh) {
        for (const mdl::DrawBatch& b : mesh.batches) {
            if (b.texture < 0 || b.texture >= int(mm.textures().size())) continue;
            for (uint32_t i = b.first; i + 2 < b.first + b.count; i += 3) {
                P p[3]; bool clip = false;
                const bool chrome = (b.flags & mdl::NF_CHROME) != 0;
                for (int j = 0; j < 3; ++j) {
                    const mdl::DrawVertex& v = mesh.verts[i + j];
                    const float w[3] = {d[0] + v.x * ac - v.y * as, d[1] + v.x * as + v.y * ac, d[2] + v.z};
                    const float vz = dot(f, w);
                    if (vz < 4.f) { clip = true; break; }
                    float tu = v.u, tv = v.v;
                    if (chrome) {   // GoldSrc StudioChrome: environment-map coords from the view-space normal ((n . right + 1) / 2, (n . up + 1) / 2)
                        const float nw[3] = {v.nx * ac - v.ny * as, v.nx * as + v.ny * ac, v.nz};
                        tu = (dot(r, nw) + 1.f) * 0.5f; tv = (dot(u, nw) + 1.f) * 0.5f;
                    }
                    p[j] = {fb.w * 0.5f + dot(r, w) * F / vz, fb.h * 0.5f - dot(u, w) * F / vz, 1.f / vz, tu / vz, tv / vz};
                }
                if (!clip) tri(fb, p, mm.textures()[b.texture], (b.flags & mdl::NF_FULLBRIGHT) ? full : light);
            }
        }
        };
        draw(md, sk.body);
        if (sk.gunModel) draw(*sk.gunModel, sk.gun);
        ++drawn;
    }
    return drawn;
}

// Sequences + frames an actor shows right now, looked up on `md` (any model that has the player animation set).
bool PlayerView::pickSeqs(const mdl::Model& md, const Actor& a, const std::string& ext, int& up, int& legs, bool& full, float& fu, float& fl) const {
    up = -1; legs = -1; full = false;   // full = one sequence for the whole body, else upper body + gait legs
    auto aim = [&](const char* pre) { int s = md.findSequence(pre + ext); return s < 0 ? md.findSequence("ref_aim_" + ext) : s; };   // knife / grenades have no reload
    switch (a.action) {
    case Action::Idle:      up = aim("ref_aim_");      legs = md.findSequence("idle1"); break;
    case Action::Walk:      up = aim("ref_aim_");      legs = md.findSequence("walk"); break;
    case Action::Run:       up = aim("ref_aim_");      legs = md.findSequence("run"); break;
    case Action::Crouch:    up = aim("crouch_aim_");   legs = md.findSequence("crouch_idle"); break;
    case Action::CrouchRun: up = aim("crouch_aim_");   legs = md.findSequence("crouchrun"); break;
    case Action::Shoot:     up = aim("ref_shoot_");    legs = md.findSequence("idle1"); break;
    case Action::Reload:    up = aim("ref_reload_");   legs = md.findSequence("idle1"); break;
    case Action::Flinch:    up = md.findSequence((a.variant & 1) ? "head_flinch" : "gut_flinch"); legs = md.findSequence("idle1"); break;
    case Action::Jump:      up = md.findSequence("jump"); full = true; break;
    case Action::Death:     up = md.findSequence(std::string("death") + char('1' + (a.variant % 3 + 3) % 3)); full = true; break;
    case Action::CrouchDeath: up = md.findSequence("crouch_die"); full = true; break;
    default: break;
    }
    if (up < 0 || (!full && legs < 0)) return false;
    fu = frameAt(md.sequences()[up], a.time); fl = full ? 0.f : frameAt(md.sequences()[legs], a.time);
    return true;
}

// Skeleton of `ref` (the hitbox model) in the pose the actor is drawn in this frame, for bullet hit tests.
bool PlayerView::poseReference(const mdl::Model& ref, const Actor& a, std::vector<mdl::Mat34>& out) const {
    std::string ext = ext_;
    if (!a.weapon.empty()) ext = animExt(a.weapon);
    int up, legs; bool full; float fu, fl;
    if (!pickSeqs(ref, a, ext, up, legs, full, fu, fl)) return false;
    if (full) ref.pose(up, fu, out); else ref.poseGait(up, fu, 0.5f, legs, fl, out);
    return true;
}

bool PlayerView::prepare(const Actor& a, Skinned*& out) {
    const mdl::Model& md = models_[a.model];
    const mdl::Model* gun = nullptr; std::string ext = ext_;   // the actor's own weapon (bots) or the shared one
    if (!a.weapon.empty()) { if (WeaponSlot* ws = slotFor(a.weapon)) { gun = &ws->m; ext = ws->ext; } }
    else if (hasWeapon_) gun = &weapon_;
    int up, legs; bool full; float fu, fl;
    if (!pickSeqs(md, a, ext, up, legs, full, fu, fl)) return false;
    for (size_t i = 0; i < used_; ++i) {        // same pose already skinned this frame?
        const Skinned& c = cache_[i];
        if (c.model == a.model && c.up == up && c.legs == legs && c.fu == fu && c.fl == fl && c.gunModel == gun) { out = &cache_[i]; return true; }
    }
    if (used_ == cache_.size()) cache_.emplace_back();
    Skinned& sk = cache_[used_++];
    sk.model = a.model; sk.up = up; sk.legs = legs; sk.fu = fu; sk.fl = fl; sk.gunModel = gun;
    if (full) md.pose(up, fu, bones_); else md.poseGait(up, fu, 0.5f, legs, fl, bones_);
    md.buildMesh(0, 0, bones_, sk.body);
    sk.gun.clear();
    if (gun) { const int n = gun->poseMerged(md, bones_, held_); if (a.weapon.empty()) matched_ = n; if (n) gun->buildMesh(0, 0, held_, sk.gun); }
    out = &sk;
    return true;
}

int PlayerView::collect(const map::Map* m, const std::vector<Actor>& actors, const wr::Camera& cam, float aspect, std::vector<gw::MeshItem>& out) {
    const float k = 0.01745329252f;
    float f[3], r[3], u[3]; vm::angleVectors(cam.pitch, cam.yaw, cam.roll, f, r, u);
    auto dot = [](const float* a, const float* b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; };
    const float tanH = std::tan(cam.fov * 0.5f * k), tanV = tanH / (aspect > 0.f ? aspect : 1.f);
    int drawn = 0;
    used_ = 0;
    for (const Actor& a : actors) {
        if (a.model < 0 || a.model >= kModels || !ok_[a.model]) continue;
        const float d[3] = {a.pos[0] - cam.eye[0], a.pos[1] - cam.eye[1], a.pos[2] - cam.eye[2]};
        const float z = dot(f, d);
        if (z < -48.f || std::fabs(dot(r, d)) > z * tanH + 64.f || std::fabs(dot(u, d)) > z * tanV + 80.f) continue;   // outside the view
        Skinned* sk = nullptr;
        if (!prepare(a, sk)) continue;
        gw::MeshItem it;
        if (m && wr::lightAtPoint(*m, a.pos, it.light)) for (float& c : it.light) c = std::clamp(c, 0.25f, 1.2f);
        const float ac = std::cos(a.yaw * k), as = std::sin(a.yaw * k);
        it.axis[0][0] = ac; it.axis[0][1] = as; it.axis[0][2] = 0;
        it.axis[1][0] = -as; it.axis[1][1] = ac; it.axis[1][2] = 0;
        it.axis[2][0] = 0; it.axis[2][1] = 0; it.axis[2][2] = 1;
        for (int i = 0; i < 3; ++i) it.pos[i] = a.pos[i];
        it.radius = 96.f;                                   // covers feet-origin and centre-origin actors (standing player is 72 tall)
        it.mesh = &sk->body; it.tex = &models_[a.model].textures(); out.push_back(it);
        if (!sk->gun.verts.empty() && sk->gunModel) { it.mesh = &sk->gun; it.tex = &sk->gunModel->textures(); out.push_back(it); }
        ++drawn;
    }
    return drawn;
}
} // namespace pv
