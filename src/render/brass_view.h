#pragma once
// Draws ejected shell casings (game/brass.h) with the shell .mdl files from assets/models/:
//   pshell.mdl (pistol + 9mm/.45 SMG), rshell.mdl (rifle), rshell_big.mdl (AWP/Scout/G3SG1), shotgunshell.mdl (M3/XM1014).
// A missing shotgunshell.mdl falls back to a red-tinted, enlarged rshell.mdl. Casings are projected with the world camera and
// painted through SDL_RenderGeometry on top of the world, before the viewmodel. The world's depth buffer hides casings behind walls.
#include <SDL3/SDL.h>
#include <string>
#include <vector>
#include "game/brass.h"
#include "render/mdl.h"
#include "render/world_raster.h"
#include "render/gpu_world.h"

class BrassView {
public:
    ~BrassView() { unload(); }
    void init(SDL_Renderer* r, const std::string& modelDir);        // modelDir e.g. "assets/models/"
    void unload();
    // cam: the camera the world was rendered with (eye, pitch/yaw incl. punch, roll, horizontal fov). depth: that frame's
    // world framebuffer (optional) for the wall test. light: RGB multiplier (0..1), e.g. the lightmap light under the player.
    void draw(SDL_Renderer* r, int w, int h, const wr::Camera& cam, const std::vector<brass::Casing>& casings,
              const float* light = nullptr, const wr::Framebuffer* depth = nullptr);
    // GPU path: one MeshItem per visible casing (depth testing against the world happens on the GPU, per pixel).
    void collect(const wr::Camera& cam, const std::vector<brass::Casing>& casings, const float* light, std::vector<gw::MeshItem>& out) const;
private:
    struct Kind {
        mdl::MeshBuffer mesh; std::vector<SDL_Texture*> tex; std::vector<mdl::Texture> src; bool ok = false; float tint[3] = {1, 1, 1};
    };
    bool loadKind(Kind& k, const std::string& file, float scale);
    SDL_Renderer* r_ = nullptr;
    Kind kinds_[4];                                                  // Pistol, Rifle, Big, Shotgun
};
