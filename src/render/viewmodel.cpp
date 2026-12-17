#include "render/viewmodel.h"
#include "render/gpu_world.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include "game/brass.h"

static const char* modelFile(cs::Id id) {
    using I = cs::Id;
    switch (id) {
    case I::P228: return "p228";
    case I::Glock18: return "glock18";
    case I::Scout: return "scout";
    case I::XM1014: return "xm1014";
    case I::MAC10: return "mac10";
    case I::AUG: return "aug";
    case I::Elite: return "elite";
    case I::FiveSeven: return "fiveseven";
    case I::UMP45: return "ump45";
    case I::SG550: return "sg550";
    case I::Galil: return "galil";
    case I::Famas: return "famas";
    case I::USP: return "usp";
    case I::AWP: return "awp";
    case I::MP5N: return "mp5";
    case I::M249: return "m249";
    case I::M3: return "m3";
    case I::M4A1: return "m4a1";
    case I::TMP: return "tmp";
    case I::G3SG1: return "g3sg1";
    case I::Deagle: return "deagle";
    case I::SG552: return "sg552";
    case I::AK47: return "ak47";
    case I::P90: return "p90";
    case I::Knife: return "knife";
    case I::HEGrenade: return "hegrenade";
    case I::Flashbang: return "flashbang";
    case I::Smoke: return "smokegrenade";
    default: return nullptr;
    }
}

static bool isPistol(cs::Id id) {
    using I = cs::Id;
    return id == I::P228 || id == I::Glock18 || id == I::Elite || id == I::FiveSeven ||
           id == I::USP || id == I::Deagle;
}

void ViewModel::init(SDL_Renderer* r, const std::string& modelDir) {
    r_ = r;
    dir_ = modelDir;
    std::string sd = modelDir;
    if (sd.size() >= 7 && sd.compare(sd.size() - 7, 7, "models/") == 0) {
        sd.resize(sd.size() - 7);
    }
    loadSprites(sd + "sprites/");
}

void ViewModel::loadSprites(const std::string& dir) {

    for (int i = 0; i < 4; ++i) {
        SpriteTex& st = sprites_[i];
        for (SDL_Texture* t : st.tex) {
            if (t) {
                SDL_DestroyTexture(t);
            }
        }
        st.tex.clear();
        st.spr = spr::Sprite();
        std::string err;
        if (!st.spr.load(dir + "muzzleflash" + std::to_string(i + 1) + ".spr", &err)) {
            SDL_Log("viewmodel: muzzleflash%d: %s", i + 1, err.c_str());
            continue;
        }
        for (const spr::Frame& f : st.spr.frames) {
            SDL_Texture* tx = nullptr;
            SDL_Surface* sf = SDL_CreateSurfaceFrom(f.w, f.h, SDL_PIXELFORMAT_RGBA32,
                                                    (void*)f.rgba.data(), f.w * 4);
            if (sf) {
                tx = SDL_CreateTextureFromSurface(r_, sf);
                SDL_DestroySurface(sf);
            }
            if (tx) {
                SDL_SetTextureScaleMode(tx, SDL_SCALEMODE_LINEAR);
                SDL_SetTextureBlendMode(tx, st.spr.texFormat == spr::ADDITIVE
                                                ? SDL_BLENDMODE_ADD
                                                : SDL_BLENDMODE_BLEND);
            }
            st.tex.push_back(tx);
        }
    }
}

void ViewModel::unload() {
    cache_.clear();
    cur_ = nullptr;
    id_ = cs::Id::None;
    seq_ = -1;
    for (SpriteTex& st : sprites_) {
        for (SDL_Texture* t : st.tex) {
            if (t) {
                SDL_DestroyTexture(t);
            }
        }
        st.tex.clear();
    }
    layer_.release();
    flash_ = Flash();
    flashLight_ = 0.f;
}

void ViewModel::showC4() {
    if (c4_) {
        return;
    }
    auto it = cache_.find(-1);
    if (it == cache_.end()) {
        auto e = std::make_unique<Entry>();
        std::string err;
        e->ok = e->model.load(dir_ + "v_c4.mdl", &err);
        if (!e->ok) {
            SDL_Log("viewmodel: v_c4: %s", err.c_str());
        }
        it = cache_.emplace(-1, std::move(e)).first;
    }
    c4_ = true;
    id_ = cs::Id::None;
    cur_ = it->second->ok ? it->second.get() : nullptr;
    seq_ = -1;
    evFrame_ = -1.f;
    flash_ = Flash();
    ejectQueue_.clear();
    idle_ = false;
    play({"pressbutton", "draw", "idle1"});
}

ViewModel::Entry* ViewModel::entryFor(cs::Id id) {
    auto it = cache_.find(int(id));
    if (it != cache_.end()) {
        return it->second.get();
    }
    auto e = std::make_unique<Entry>();
    if (const char* f = modelFile(id)) {
        std::string path = dir_ + "v_" + f + ".mdl", err;
        if (e->model.load(path, &err)) {
            e->ok = true;
            e->unsil = e->model.findSequence("idle_unsil") >= 0;
        } else {
            SDL_Log("viewmodel: %s: %s", path.c_str(), err.c_str());
        }
    }
    Entry* p = e.get();
    cache_[int(id)] = std::move(e);
    return p;
}

bool ViewModel::play(std::initializer_list<std::string> names) {
    if (!cur_ || !cur_->ok) {
        return false;
    }
    for (const std::string& n : names) {
        int s = cur_->find(n);
        if (s >= 0) {
            seq_ = s;
            frame_ = 0;
            evFrame_ = -1.f;
            seqName_ = n;
            return true;
        }
    }
    return false;
}

void ViewModel::playIdle() {
    idle_ = true;
    play({"idle1" + sfx(), "idle" + sfx(), "idle1", "idle"});
}

void ViewModel::playDraw() {
    idle_ = false;
    sinceDraw_ = 0;
    shotgunTail_ = false;
    if (!play({"draw" + sfx(), "deploy", "draw"})) {
        playIdle();
    }
}

void ViewModel::setWeapon(cs::Id id) {
    c4_ = false;
    id_ = id;
    cur_ = id == cs::Id::None ? nullptr : entryFor(id);
    if (cur_ && !cur_->ok) {
        cur_ = nullptr;
    }
    seq_ = -1;
    evFrame_ = -1.f;
    flash_ = Flash();
    ejectQueue_.clear();
    if (cur_) {
        playDraw();
    }
}

void ViewModel::playFire(int clip) {
    if (!cur_) {
        return;
    }
    idle_ = false;
    shotgunTail_ = false;
    if (id_ == cs::Id::Knife) {
        leftNext_ = !leftNext_;
        if (!play({leftNext_ ? "midslash1" : "midslash2", "slash1"})) {
            playIdle();
        }
        return;
    }
    if (id_ == cs::Id::HEGrenade || id_ == cs::Id::Flashbang || id_ == cs::Id::Smoke) {
        if (!play({"pullpin"})) {
            playIdle();
        }
        return;
    }
    const std::string suf = sfx();
    const bool wantUnsil = !suf.empty();
    const bool elite = id_ == cs::Id::Elite;
    const char* side = elite ? (leftNext_ ? "left" : "right") : nullptr;
    if (elite) {
        leftNext_ = !leftNext_;
    }
    std::vector<int> normal, last;
    const auto& seqs = cur_->model.sequences();
    for (int i = 0; i < (int)seqs.size(); ++i) {
        const std::string& n = seqs[i].name;
        if (n.compare(0, 5, "shoot") != 0) {
            continue;
        }
        bool isUnsil = n.size() > 6 && n.compare(n.size() - 6, 6, "_unsil") == 0;
        if (cur_->unsil && isUnsil != wantUnsil) {
            continue;
        }
        if (side && n.find(side) == std::string::npos) {
            continue;
        }
        (n.find("last") != std::string::npos || n.find("empty") != std::string::npos ? last
                                                                                     : normal)
            .push_back(i);
    }
    std::vector<int>& pick = (clip <= 0 && !last.empty()) ? last : normal;
    if (pick.empty()) {
        pick = normal.empty() ? last : normal;
    }
    if (pick.empty()) {
        playIdle();
        return;
    }
    seq_ = pick[rnd() % pick.size()];
    frame_ = 0;
    evFrame_ = -1.f;
    seqName_ = seqs[seq_].name;
}

void ViewModel::feed(const cs::Events& ev, const cs::Arsenal& a) {
    silenced_ = a.silenced();
    if (!cur_) {
        return;
    }
    const bool shotgun = id_ == cs::Id::M3 || id_ == cs::Id::XM1014;
    if (ev.animDeploy && sinceDraw_ > 0.15f) {
        playDraw();
    }
    if (ev.animReload) {
        idle_ = false;
        if (shotgun) {
            shotgunTail_ = true;
            play({"start_reload"});
        } else {
            shotgunTail_ = false;
            if (!play({"reload" + sfx(), "reload"})) {
                playIdle();
            }
        }
    }
    for (cs::Sfx s : ev.sfx) {
        if (shotgun && s == cs::Sfx::ShellInsert) {
            idle_ = false;
            play({"insert"});
        }
    }
    if (ev.animFire) {
        playFire(a.clip());
    }
    if (ev.animThrow) {
        idle_ = false;
        if (!play({"throw"})) {
            playIdle();
        }
    }
    if (ev.animStab) {
        idle_ = false;
        if (!play({"stab_miss", "stab"})) {
            playIdle();
        }
    }
    if (ev.animSilencer) {
        idle_ = false;
        if (!play({silenced_ ? "add_silencer" : "detach_silencer"})) {
            playIdle();
        }
    }
    if (ev.animIdle && shotgun && shotgunTail_) {
        shotgunTail_ = false;
        idle_ = false;
        play({"after_reload"});
    }
}

void ViewModel::spawnFlash(int attach, int type) {
    const int index = (type % 10) % 4;
    if (sprites_[index].tex.empty()) {
        return;
    }
    float scale = (type / 10) * 0.1f;
    if (scale == 0.f) {
        scale = 0.5f;
    }
    flash_.life = 0.01f;
    flash_.shown = false;
    flash_.attach = attach;
    flash_.index = index;
    flash_.scale = scale;
    flash_.frame = int(rnd() % unsigned(sprites_[index].tex.size()));
    flash_.roll = index == 0 ? float(rnd() % 21) : float(rnd() % 360);
    flashLight_ = isPistol(id_) ? kPistolFlashStrength : 1.f;
}

void ViewModel::fireEvents(float from, float to) {
    for (const mdl::SeqEvent& e : cur_->model.sequences()[seq_].events) {
        if (e.frame <= from || e.frame > to) {
            continue;
        }
        if (e.event == 1004 || e.event == 5004) {
            queueSound(e.options);
        }
        const bool muzzle =
            e.event == 5001 || e.event == 5011 || e.event == 5021 || e.event == 5031;
        if (muzzle) {
            spawnFlash((e.event - 5001) / 10, std::atoi(e.options.c_str()));
            if (id_ != cs::Id::AWP && id_ != cs::Id::Scout) {
                queueEject((e.event - 5001) / 10);
            }
        } else if (e.event == 5004 && (id_ == cs::Id::AWP || id_ == cs::Id::Scout) &&
                   (e.options.find("boltup") != std::string::npos ||
                    e.options.find("scout_bolt") != std::string::npos)) {
            queueEject(0);
        }
    }
}

void ViewModel::queueSound(const std::string& options) {
    size_t i = 0;
    while (i < options.size() && options[i] == ' ') {
        ++i;
    }
    size_t j = i;
    while (j < options.size() && options[j] != ' ') {
        ++j;
    }
    if (j == i || sounds_.size() >= 16) {
        return;
    }
    Snd s;
    s.name = options.substr(i, j - i);
    if (j < options.size()) {
        const float v = (float)std::atof(options.c_str() + j);
        if (v > 0.f) {
            s.volume = std::min(v, 1.f);
        }
    }
    sounds_.push_back(std::move(s));
}

void ViewModel::queueEject(int muzzleAttach) {
    if (!cur_ || brass::shellFor(id_) == brass::Shell::None) {
        return;
    }
    const int n = (int)cur_->model.attachments().size();
    const int att = (n >= 4 && muzzleAttach < 2) ? 2 + muzzleAttach : 1;
    if (att < n && ejectQueue_.size() < 4) {
        ejectQueue_.push_back(att);
    }
}

bool ViewModel::takeEject(const float eye[3], float pitch, float yaw, const cs::Vec3& punch,
                          float out[3]) {
    if (ejectQueue_.empty()) {
        return false;
    }
    const int att = ejectQueue_.front();
    ejectQueue_.erase(ejectQueue_.begin());
    if (!cur_ || seq_ < 0) {
        return false;
    }
    cur_->model.pose(seq_, frame_, bones_);
    float p[3];
    cur_->model.attachmentPos(att, bones_, p);
    const vm::Placement pl = vm::placement(id_, pitch, yaw, punch, !leftHand);
    float c[3];
    for (int i = 0; i < 3; ++i) {
        c[i] = pl.R[i][0] * p[0] + pl.R[i][1] * p[1] + pl.R[i][2] * p[2] + pl.t[i];
    }
    float f[3], r[3], u[3];
    vm::angleVectors(pitch + punch.x, yaw + punch.y, punch.z, f, r, u);
    for (int i = 0; i < 3; ++i) {
        out[i] = eye[i] + c[0] * f[i] - c[1] * r[i] + c[2] * u[i];
    }
    return true;
}

void ViewModel::update(float dt) {
    sinceDraw_ += dt;
    if (ownInspect()) {
        if (seqName_ != "inspect") {
            inspectT_ = -1.f;
        }
    } else if (id_ == cs::Id::Knife && cur_ && idle_ && kKnifeInspectAfter > 0.f) {
        if (inspectT_ >= 0.f) {
            inspectT_ += dt;
            if (inspectT_ >= kKnifeInspectLen) {
                inspectT_ = -1.f;
                idleT_ = 0.f;
            }
        } else if ((idleT_ += dt) >= kKnifeInspectAfter) {
            inspectT_ = 0.f;
            idleT_ = 0.f;
        }
    } else {
        inspectT_ = -1.f;
        idleT_ = 0.f;
    }
    if (flash_.shown) {
        flash_.life -= dt;
    }
    flashLight_ = flashLight_ > 0.f ? std::max(0.f, flashLight_ - dt / 0.1f) : 0.f;
    if (!cur_ || seq_ < 0) {
        return;
    }
    const float fireSpeed = isPistol(id_) ? kPistolFireAnimSpeed : kFireAnimSpeed;
    const float animDt = seqName_.compare(0, 5, "shoot") == 0 ? dt * fireSpeed : dt;
    const bool finished = cur_->model.advance(seq_, frame_, animDt);
    {
        const float last = float(cur_->model.sequences()[seq_].numFrames);
        const bool wrapped = frame_ < evFrame_;
        fireEvents(evFrame_, (finished || wrapped) ? last : frame_);
        evFrame_ = (finished || wrapped) ? -1.f : frame_;
    }
    if (finished) {
        if (shotgunTail_ && seqName_ == "insert") {
            frame_ = (float)cur_->model.sequences()[seq_].numFrames - 1;
            return;
        }
        playIdle();
    }
}

const std::string& ViewModel::currentSequence() const {
    return seqName_;
}

void ViewModel::draw(SDL_Renderer* r, int w, int h, float pitch, float yaw, const cs::Vec3& punch,
                     int fov, const float* light) {
    const float boost = kFlashGunLight * flashLight_;
    const float lr = std::min(1.f, (light ? light[0] : 1.f) + boost),
                lg = std::min(1.f, (light ? light[1] : 1.f) + boost * 0.9f),
                lb = std::min(1.f, (light ? light[2] : 1.f) + boost * 0.7f);
    if (!cur_ || seq_ < 0 || fov <= 40) {
        return;
    }
    cur_->model.pose(seq_, frame_, bones_);
    cur_->model.buildMesh(0, 0, bones_, mesh_);
    if (mesh_.verts.empty()) {
        return;
    }
    vm::View v;
    v.pitch = pitch;
    v.yaw = yaw;
    v.punch = punch;
    v.fov = (float)fov;
    v.w = int(float(w) / stretchX + .5f);
    v.h = h;
    vm::Placement pl = vm::placement(id_, pitch, yaw, punch, !leftHand);
    if (inspectT_ >= 0.f && !ownInspect()) {

        float P[3] = {0.f, 0.f, 0.f};
        {
            const float fp = vm::focal(v);
            double sum[3] = {0, 0, 0};
            int n = 0;
            for (const mdl::DrawVertex& d : mesh_.verts) {
                const float pp[3] = {d.x, d.y, d.z};
                float c[3];
                for (int r = 0; r < 3; ++r) {
                    c[r] = pl.R[r][0] * pp[0] + pl.R[r][1] * pp[1] + pl.R[r][2] * pp[2] + pl.t[r];
                }
                if (c[0] < 1.f) {
                    continue;
                }
                const float sx = v.w * 0.5f - c[1] * fp / c[0], sy = v.h * 0.5f - c[2] * fp / c[0];
                if (sx < 0.f || sx > float(v.w) || sy < 0.f || sy > float(v.h)) {
                    continue;
                }
                sum[0] += pp[0];
                sum[1] += pp[1];
                sum[2] += pp[2];
                ++n;
            }
            if (n) {
                for (int k = 0; k < 3; ++k) {
                    P[k] = float(sum[k] / n);
                }
            }
        }
        const float t = std::min(1.f, inspectT_ / kKnifeInspectLen),
                    ramp = std::min(1.f, std::min(t, 1.f - t) / 0.3f),
                    w = ramp * ramp * (3.f - 2.f * ramp);
        const float a = (24.f + 3.f * std::sin(t * 9.4f)) * w * 0.01745329252f,
                    b = (-30.f + 5.f * std::sin(t * 6.3f)) * w * 0.01745329252f;
        const float ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
        const float Q[3][3] = {{ca, -sa * cb, sa * sb}, {sa, ca * cb, -ca * sb}, {0.f, sb, cb}};
        float N[3][3];
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                N[i][j] = pl.R[i][0] * Q[0][j] + pl.R[i][1] * Q[1][j] + pl.R[i][2] * Q[2][j];
            }
        }
        for (int i = 0; i < 3; ++i) {
            float rp = 0.f, np = 0.f;
            for (int j = 0; j < 3; ++j) {
                rp += pl.R[i][j] * P[j];
                np += N[i][j] * P[j];
            }
            pl.t[i] += rp - np;
        }
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                pl.R[i][j] = N[i][j];
            }
        }
    }
    // Weapon lag, same algorithm as cs16-client V_CalcViewModelLag (Source CalcViewmodelLag):
    // a smoothed facing vector chases the real one at flSpeed = 5, faster once the gap exceeds
    // the cl_weaponlag threshold, and the gun is pushed opposite to the gap.
    {
        const uint64_t now = SDL_GetTicks();
        const float dt = lagInit_ ? std::clamp(float(now - lagTick_) * 0.001f, 0.f, 0.2f) : 0.f;
        lagTick_ = now;
        float f[3], rr[3], uu[3];
        vm::angleVectors(pitch, yaw, 0.f, f, rr, uu);
        if (!lagInit_ || !weaponLag) {
            for (int i = 0; i < 3; ++i) {
                lagFacing_[i] = f[i];
            }
            lagInit_ = true;
        } else if (dt > 0.f) {
            float d[3] = {f[0] - lagFacing_[0], f[1] - lagFacing_[1], f[2] - lagFacing_[2]};
            const float diff = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            float speed = kWeaponLagSpeed;
            if (kWeaponLagMax > 0.f && diff > kWeaponLagMax) {
                speed *= diff / kWeaponLagMax;
            }
            float len = 0.f;
            for (int i = 0; i < 3; ++i) {
                lagFacing_[i] += d[i] * (speed * dt);
                len += lagFacing_[i] * lagFacing_[i];
            }
            len = std::sqrt(len);
            if (len > 1e-6f) {
                for (int i = 0; i < 3; ++i) {
                    lagFacing_[i] /= len;
                }
            }
            // origin += -(diff) * speed, taken into view space (x fwd, y = -right, z up).
            const float o[3] = {-d[0] * speed, -d[1] * speed, -d[2] * speed};
            lagOff_[0] = o[0] * f[0] + o[1] * f[1] + o[2] * f[2];
            lagOff_[1] = -(o[0] * rr[0] + o[1] * rr[1] + o[2] * rr[2]);
            lagOff_[2] = o[0] * uu[0] + o[1] * uu[1] + o[2] * uu[2];
        }
        if (weaponLag) {
            pl.t[0] += lagOff_[0];
            pl.t[1] += lagOff_[1];
            pl.t[2] += lagOff_[2];
        }
    }
    vm::project(mesh_, pl, v, 0, tris_);
    for (vm::STri& t : tris_) {
        for (int k = 0; k < 3; ++k) {
            t.v[k].x *= stretchX;
        }
    }
    if (tris_.empty()) {
        return;
    }
    drawFlash(r, pl, v);

    const std::vector<mdl::Texture>& texs = cur_->model.textures();
    if (gpu_ && gpu_->ready()) {
        SDL_FlushRenderer(r);
        const float tint[3] = {lr, lg, lb};
        if (gpu_->drawViewModel(tris_, texs, w, h, tint)) {
            return;
        }
    }

    float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
    for (const vm::STri& t : tris_) {
        for (int k = 0; k < 3; ++k) {
            minx = std::min(minx, t.v[k].x);
            maxx = std::max(maxx, t.v[k].x);
            miny = std::min(miny, t.v[k].y);
            maxy = std::max(maxy, t.v[k].y);
        }
    }
    const int rx = std::max(0, int(std::floor(minx)) - 3),
              ry = std::max(0, int(std::floor(miny)) - 3);
    const int rx2 = std::min(w, int(std::ceil(maxx)) + 3),
              ry2 = std::min(h, int(std::ceil(maxy)) + 3);
    if (rx2 <= rx || ry2 <= ry) {
        return;
    }
    const float scale = h > kViewModelMaxLines ? float(kViewModelMaxLines) / float(h) : 1.f;
    zr::Target& tg = layer_.target();
    tg.begin(rx, ry, rx2 - rx, ry2 - ry, scale);
    tg.setTint(lr, lg, lb);
    for (int pass = 0; pass < 2; ++pass) {
        for (const vm::STri& t : tris_) {
            if (t.tex < 0 || t.tex >= (int)texs.size()) {
                continue;
            }
            const mdl::Texture& mt = texs[t.tex];
            const bool add = (mt.flags & mdl::NF_ADDITIVE) != 0;
            if (add != (pass == 1)) {
                continue;
            }
            zr::Tex zt;
            zt.rgba = mt.rgba.data();
            zt.w = mt.width;
            zt.h = mt.height;
            zt.additive = add;
            zr::Vert q[3];
            for (int k = 0; k < 3; ++k) {
                q[k] = {t.v[k].x, t.v[k].y, t.v[k].depth, t.v[k].u, t.v[k].v, t.v[k].shade};
            }
            tg.tri(q[0], q[1], q[2], zt);
        }
    }
    layer_.present(r);
}

void ViewModel::drawFlash(SDL_Renderer* r, const vm::Placement& pl, const vm::View& v) {
    if (flash_.life <= 0.f || !cur_) {
        return;
    }
    SpriteTex& st = sprites_[flash_.index];
    if (flash_.frame >= (int)st.tex.size() || !st.tex[flash_.frame]) {
        return;
    }
    const int att = flash_.attach;
    if (att < 0 || att >= (int)cur_->model.attachments().size()) {
        return;
    }
    flash_.shown = true;
    float p[3];
    cur_->model.attachmentPos(att, bones_, p);
    float c[3];
    for (int i = 0; i < 3; ++i) {
        c[i] = pl.R[i][0] * p[0] + pl.R[i][1] * p[1] + pl.R[i][2] * p[2] + pl.t[i];
    }
    if (c[0] < 1.f) {
        return;
    }
    const float k = vm::focal(v) / c[0];
    const spr::Frame& fr = st.spr.frames[flash_.frame];
    const float sc = flash_.scale, th = flash_.roll * 0.01745329252f, ct = std::cos(th),
                sn = std::sin(th);
    const float cx = v.w * 0.5f + (-c[1]) * k, cy = v.h * 0.5f - c[2] * k;
    const float xs[4] = {fr.ox * sc, (fr.ox + fr.w) * sc, (fr.ox + fr.w) * sc, fr.ox * sc};
    const float ys[4] = {fr.oy * sc, fr.oy * sc, (fr.oy - fr.h) * sc, (fr.oy - fr.h) * sc};
    const float us[4] = {0, 1, 1, 0}, vs[4] = {0, 0, 1, 1};
    SDL_Vertex vt[4];
    for (int i = 0; i < 4; ++i) {
        const float a = xs[i] * ct - ys[i] * sn, b = xs[i] * sn + ys[i] * ct;
        vt[i].position = {(cx + a * k) * stretchX, cy - b * k};
        vt[i].color = {1.f, 1.f, 1.f, 1.f};
        vt[i].tex_coord = {us[i], vs[i]};
    }
    const int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(r, st.tex[flash_.frame], vt, 4, idx, 6);
}
