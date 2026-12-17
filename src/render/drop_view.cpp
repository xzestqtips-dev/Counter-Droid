#include "render/drop_view.h"
#include "render/viewmodel_math.h"
#include <algorithm>
#include <cmath>

namespace {
void lightFor(const map::Map *m, const float pos[3], float rgb[3]) {
    rgb[0] = rgb[1] = rgb[2] = 1.f;
    float p[3] = {pos[0], pos[1], pos[2] + 8.f};
    if (m && wr::lightAtPoint(*m, p, rgb)) {
        for (int i = 0; i < 3; ++i) {
            rgb[i] = std::clamp(rgb[i], 0.25f, 1.f);
        }
    } else {
        rgb[0] = rgb[1] = rgb[2] = 1.f;
    }
}
} // namespace

void DropView::init(SDL_Renderer *r, const std::string &dir) {
    unload();
    r_ = r;
    dir_ = dir;
}

void DropView::unload() {
    for (auto &kv : kinds_) {
        for (SDL_Texture *t : kv.second.tex) {
            if (t) {
                SDL_DestroyTexture(t);
            }
        }
    }
    kinds_.clear();
}

DropView::Kind &DropView::kind(cs::Id id) {
    Kind &k = kinds_[int(id)];
    if (k.tried) {
        return k;
    }
    k.tried = true;
    mdl::Model m;
    std::string err;
    const std::string path = dir_ + "w_" + cs::name(id) + ".mdl";
    if (!m.load(path, &err)) {
        SDL_Log("drop: cannot load %s (%s)", path.c_str(), err.c_str());
        return k;
    }
    std::vector<mdl::Mat34> bones;
    m.pose(m.sequences().empty() ? -1 : 0, 0.f, bones);
    m.buildMesh(0, 0, bones, k.mesh);
    if (k.mesh.verts.empty()) {
        return k;
    }
    float mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f};
    for (const mdl::DrawVertex &v : k.mesh.verts) {
        const float p[3] = {v.x, v.y, v.z};
        for (int i = 0; i < 3; ++i) {
            mn[i] = std::min(mn[i], p[i]);
            mx[i] = std::max(mx[i], p[i]);
        }
    }
    const float cx = (mn[0] + mx[0]) * 0.5f, cy = (mn[1] + mx[1]) * 0.5f;
    for (mdl::DrawVertex &v : k.mesh.verts) {
        v.x -= cx;
        v.y -= cy;
        v.z -= mn[2];
    }
    k.halfH = (mx[2] - mn[2]) * 0.5f;
    k.src = m.textures();
    k.ok = true;
    return k;
}

void DropView::makeTextures(Kind &k) {
    if (k.texDone || !r_) {
        return;
    }
    k.texDone = true;
    for (const mdl::Texture &t : k.src) {
        SDL_Texture *tx = nullptr;
        SDL_Surface *s = SDL_CreateSurfaceFrom(
            t.width, t.height, SDL_PIXELFORMAT_RGBA32, (void *)t.rgba.data(), t.width * 4);
        if (s) {
            tx = SDL_CreateTextureFromSurface(r_, s);
            SDL_DestroySurface(s);
        }
        if (tx) {
            SDL_SetTextureScaleMode(tx, SDL_SCALEMODE_NEAREST);
            SDL_SetTextureBlendMode(tx, SDL_BLENDMODE_BLEND);
        }
        k.tex.push_back(tx);
    }
}

void DropView::axes(const WeaponDrop &d, float ax[3][3]) {
    const float c = std::cos(d.yaw * 0.01745329252f), s = std::sin(d.yaw * 0.01745329252f);
    const float cp = std::cos(d.pitch * 0.01745329252f), sp = std::sin(d.pitch * 0.01745329252f);
    ax[0][0] = c * cp;
    ax[0][1] = s * cp;
    ax[0][2] = -sp;
    ax[1][0] = -s;
    ax[1][1] = c;
    ax[1][2] = 0;
    ax[2][0] = c * sp;
    ax[2][1] = s * sp;
    ax[2][2] = cp;
}

void DropView::origin(const WeaponDrop &d, const float ax[3][3], float o[3]) {
    if (d.thrown) {
        const float h = kind(d.id).halfH;
        for (int i = 0; i < 3; ++i) {
            o[i] = d.pos[i] - ax[2][i] * h;
        }
        return;
    }
    o[0] = d.pos[0];
    o[1] = d.pos[1];
    o[2] = d.pos[2] - drops::kHalfZ + 0.6f;
}

void DropView::collect(const map::Map *m,
                       const wr::Camera &cam,
                       const std::vector<WeaponDrop> &drops,
                       std::vector<gw::MeshItem> &out) {
    if (drops.empty()) {
        return;
    }
    float cf[3], cr[3], cu[3];
    vm::angleVectors(cam.pitch, cam.yaw, cam.roll, cf, cr, cu);
    for (const WeaponDrop &d : drops) {
        const float v[3] = {d.pos[0] - cam.eye[0], d.pos[1] - cam.eye[1], d.pos[2] - cam.eye[2]};
        if (cf[0] * v[0] + cf[1] * v[1] + cf[2] * v[2] < 2.f) {
            continue;
        }
        if (v[0] * v[0] + v[1] * v[1] + v[2] * v[2] > 3000.f * 3000.f) {
            continue;
        }
        Kind &k = kind(d.id);
        if (!k.ok) {
            continue;
        }
        gw::MeshItem it;
        float ax[3][3];
        axes(d, ax);
        for (int a = 0; a < 3; ++a) {
            for (int i = 0; i < 3; ++i) {
                it.axis[a][i] = ax[a][i];
            }
        }
        origin(d, ax, it.pos);
        lightFor(m, d.pos, it.light);
        it.alpha = 1.f;
        it.lambert = false;
        it.mesh = &k.mesh;
        it.tex = &k.src;
        it.radius = 40.f;
        out.push_back(it);
    }
}

void DropView::draw(SDL_Renderer *r,
                    int w,
                    int h,
                    const map::Map *m,
                    const wr::Camera &cam,
                    const std::vector<WeaponDrop> &drops,
                    const wr::Framebuffer *depth) {
    if (drops.empty()) {
        return;
    }
    float cf[3], cr[3], cu[3];
    vm::angleVectors(cam.pitch, cam.yaw, cam.roll, cf, cr, cu);
    const float rows[3][3] = {
        {cf[0], cf[1], cf[2]}, {-cr[0], -cr[1], -cr[2]}, {cu[0], cu[1], cu[2]}};
    auto dot = [](const float *a, const float *b) {
        return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    };
    const float F = (w * 0.5f) / std::tan(cam.fov * 0.5f * 0.01745329252f);

    struct Item {
        const WeaponDrop *d;
        float depth;
    };

    std::vector<Item> items;
    for (const WeaponDrop &d : drops) {
        Kind &k = kind(d.id);
        if (!k.ok) {
            continue;
        }
        const float v[3] = {d.pos[0] - cam.eye[0], d.pos[1] - cam.eye[1], d.pos[2] - cam.eye[2]};
        const float cx = dot(rows[0], v);
        if (cx < 2.f || cx > 3000.f) {
            continue;
        }
        if (depth && depth->w > 0) {
            const float sx = w * 0.5f + dot(rows[1], v) * -F / cx,
                        sy = h * 0.5f - dot(rows[2], v) * F / cx;
            const int ix = int(sx * depth->w / float(w)), iy = int(sy * depth->h / float(h));
            if (ix >= 0 && iy >= 0 && ix < depth->w && iy < depth->h) {
                const float iz = depth->invz[size_t(iy) * depth->w + ix];
                if (iz > 0.f && cx > 1.f && iz > 1.f / (cx - 1.f)) {
                    continue;
                }
            }
        }
        items.push_back({&d, cx});
    }
    std::sort(
        items.begin(), items.end(), [](const Item &a, const Item &b) { return a.depth > b.depth; });

    vm::View view;
    view.fov = cam.fov;
    view.w = w;
    view.h = h;
    std::vector<vm::STri> tris;
    std::vector<SDL_Vertex> run;
    for (const Item &it : items) {
        const WeaponDrop &d = *it.d;
        Kind &k = kind(d.id);
        makeTextures(k);
        float ax[3][3];
        axes(d, ax);
        float org[3];
        origin(d, ax, org);
        const float v[3] = {org[0] - cam.eye[0], org[1] - cam.eye[1], org[2] - cam.eye[2]};
        vm::Placement pl;
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                pl.R[i][j] = dot(rows[i], ax[j]);
            }
            pl.t[i] = dot(rows[i], v);
        }
        vm::project(k.mesh, pl, view, 0, tris);
        std::sort(tris.begin(), tris.end(), [](const vm::STri &a, const vm::STri &b) {
            return a.depth > b.depth;
        });
        float L[3];
        lightFor(m, d.pos, L);
        int runTex = -2;
        auto flush = [&]() {
            if (run.empty()) {
                return;
            }
            SDL_Texture *t =
                (runTex >= 0 && runTex < (int)k.tex.size()) ? k.tex[size_t(runTex)] : nullptr;
            SDL_RenderGeometry(r, t, run.data(), (int)run.size(), nullptr, 0);
            run.clear();
        };
        for (const vm::STri &t : tris) {
            if (t.tex != runTex) {
                flush();
                runTex = t.tex;
            }
            for (int q = 0; q < 3; ++q) {
                SDL_Vertex sv;
                sv.position = {t.v[q].x, t.v[q].y};
                sv.color = {std::min(1.f, t.v[q].shade * L[0]),
                            std::min(1.f, t.v[q].shade * L[1]),
                            std::min(1.f, t.v[q].shade * L[2]),
                            1.f};
                sv.tex_coord = {t.v[q].u, t.v[q].v};
                run.push_back(sv);
            }
        }
        flush();
    }
}
