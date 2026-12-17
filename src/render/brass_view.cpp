#include "render/brass_view.h"
#include "render/viewmodel_math.h"
#include <algorithm>
#include <cmath>

bool BrassView::loadKind(Kind &k, const std::string &path, float scale) {
    mdl::Model m;
    std::string err;
    if (!m.load(path, &err)) {
        return false;
    }
    std::vector<mdl::Mat34> bones;
    m.pose(m.sequences().empty() ? -1 : 0, 0.f, bones);
    m.buildMesh(0, 0, bones, k.mesh);
    if (k.mesh.verts.empty()) {
        return false;
    }
    float mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f};
    for (const mdl::DrawVertex &v : k.mesh.verts) {
        const float p[3] = {v.x, v.y, v.z};
        for (int i = 0; i < 3; ++i) {
            mn[i] = std::min(mn[i], p[i]);
            mx[i] = std::max(mx[i], p[i]);
        }
    }
    const float c[3] = {(mn[0] + mx[0]) * 0.5f, (mn[1] + mx[1]) * 0.5f, (mn[2] + mx[2]) * 0.5f};
    for (mdl::DrawVertex &v : k.mesh.verts) {
        v.x = (v.x - c[0]) * scale;
        v.y = (v.y - c[1]) * scale;
        v.z = (v.z - c[2]) * scale;
    }
    k.src = m.textures();
    for (const mdl::Texture &t : m.textures()) {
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
    k.ok = true;
    return true;
}

void BrassView::init(SDL_Renderer *r, const std::string &dir) {
    unload();
    r_ = r;

    struct F {
        const char *file;
        brass::Shell shell;
    };

    for (const F &f : {F{"pshell.mdl", brass::Shell::Pistol},
                       F{"rshell.mdl", brass::Shell::Rifle},
                       F{"rshell_big.mdl", brass::Shell::Big}}) {
        Kind &k = kinds_[int(f.shell) - 1];
        if (!loadKind(k, dir + f.file, 1.f)) {
            SDL_Log("brass: cannot load %s%s", dir.c_str(), f.file);
        }
    }
    Kind &sg = kinds_[int(brass::Shell::Shotgun) - 1];
    if (!loadKind(sg, dir + "shotgunshell.mdl", 1.f)) {
        if (loadKind(sg, dir + "rshell.mdl", brass::shellScale(brass::Shell::Shotgun))) {
            sg.tint[0] = 1.f;
            sg.tint[1] = 0.32f;
            sg.tint[2] = 0.28f;
        }
    }
}

void BrassView::unload() {
    for (Kind &k : kinds_) {
        for (SDL_Texture *t : k.tex) {
            if (t) {
                SDL_DestroyTexture(t);
            }
        }
        k = Kind();
    }
}

void BrassView::draw(SDL_Renderer *r,
                     int w,
                     int h,
                     const wr::Camera &cam,
                     const std::vector<brass::Casing> &casings,
                     const float *light,
                     const wr::Framebuffer *depth) {
    if (casings.empty()) {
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
        const brass::Casing *c;
        float depth;
    };

    std::vector<Item> items;
    for (const brass::Casing &c : casings) {
        if (c.type == brass::Shell::None || !kinds_[int(c.type) - 1].ok) {
            continue;
        }
        const float d[3] = {c.pos[0] - cam.eye[0], c.pos[1] - cam.eye[1], c.pos[2] - cam.eye[2]};
        const float cx = dot(rows[0], d);
        if (cx < 2.f) {
            continue;
        }
        if (depth && depth->w > 0) {
            const float sx = w * 0.5f + dot(rows[1], d) * -F / cx,
                        sy = h * 0.5f - dot(rows[2], d) * F / cx;
            const int ix = int(sx * depth->w / float(w)), iy = int(sy * depth->h / float(h));
            if (ix >= 0 && iy >= 0 && ix < depth->w && iy < depth->h) {
                const float iz = depth->invz[size_t(iy) * depth->w + ix];
                if (iz > 0.f && cx > 1.f && iz > 1.f / (cx - 1.f)) {
                    continue;
                }
            }
        }
        items.push_back({&c, cx});
    }
    std::sort(
        items.begin(), items.end(), [](const Item &a, const Item &b) { return a.depth > b.depth; });

    vm::View v;
    v.fov = cam.fov;
    v.w = w;
    v.h = h;
    std::vector<vm::STri> tris;
    std::vector<SDL_Vertex> run;
    for (const Item &it : items) {
        const brass::Casing &c = *it.c;
        const Kind &k = kinds_[int(c.type) - 1];
        float sf[3], sr[3], su[3];
        vm::angleVectors(c.ang[0], c.ang[1], c.ang[2], sf, sr, su);
        const float ax[3][3] = {
            {sf[0], sf[1], sf[2]}, {-sr[0], -sr[1], -sr[2]}, {su[0], su[1], su[2]}};
        const float d[3] = {c.pos[0] - cam.eye[0], c.pos[1] - cam.eye[1], c.pos[2] - cam.eye[2]};
        vm::Placement pl;
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                pl.R[i][j] = dot(rows[i], ax[j]);
            }
            pl.t[i] = dot(rows[i], d);
        }
        vm::project(k.mesh, pl, v, 0, tris);
        std::sort(tris.begin(), tris.end(), [](const vm::STri &a, const vm::STri &b) {
            return a.depth > b.depth;
        });
        const float a = c.alpha();
        const float lr = (light ? light[0] : 1.f) * k.tint[0],
                    lg = (light ? light[1] : 1.f) * k.tint[1],
                    lb = (light ? light[2] : 1.f) * k.tint[2];
        int runTex = -2;
        auto flush = [&]() {
            if (run.empty()) {
                return;
            }
            SDL_Texture *t = (runTex >= 0 && runTex < (int)k.tex.size()) ? k.tex[runTex] : nullptr;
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
                sv.color = {std::min(1.f, t.v[q].shade * lr),
                            std::min(1.f, t.v[q].shade * lg),
                            std::min(1.f, t.v[q].shade * lb),
                            a};
                sv.tex_coord = {t.v[q].u, t.v[q].v};
                run.push_back(sv);
            }
        }
        flush();
    }
}

void BrassView::collect(const wr::Camera &cam,
                        const std::vector<brass::Casing> &casings,
                        const float *light,
                        std::vector<gw::MeshItem> &out) const {
    float cf[3], cr[3], cu[3];
    vm::angleVectors(cam.pitch, cam.yaw, cam.roll, cf, cr, cu);
    for (const brass::Casing &c : casings) {
        if (c.type == brass::Shell::None || !kinds_[int(c.type) - 1].ok) {
            continue;
        }
        const Kind &k = kinds_[int(c.type) - 1];
        const float d[3] = {c.pos[0] - cam.eye[0], c.pos[1] - cam.eye[1], c.pos[2] - cam.eye[2]};
        if (cf[0] * d[0] + cf[1] * d[1] + cf[2] * d[2] < 2.f) {
            continue;
        }
        float sf[3], sr[3], su[3];
        vm::angleVectors(c.ang[0], c.ang[1], c.ang[2], sf, sr, su);
        gw::MeshItem it;
        for (int i = 0; i < 3; ++i) {
            it.axis[0][i] = sf[i];
            it.axis[1][i] = -sr[i];
            it.axis[2][i] = su[i];
            it.pos[i] = c.pos[i];
            it.light[i] = (light ? light[i] : 1.f) * k.tint[i];
        }
        it.alpha = c.alpha();
        it.lambert = true;
        it.mesh = &k.mesh;
        it.tex = &k.src;
        out.push_back(it);
    }
}
