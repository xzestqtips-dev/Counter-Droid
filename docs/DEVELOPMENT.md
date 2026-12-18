# Development notes

Detailed technical notes. Some sections may lag behind the code.

Build: cmake -S . -B build && cmake --build build -j && ./build/cs16_sdl3
(Linux needs SDL3 build deps: X11/Wayland, ALSA/Pulse dev packages, unless SDL3 is installed.)
Layout: src/platform (input), src/engine (loop, window, fixed 100 Hz tick), src/game (player state; hook PM_PlayerMove here),
extern/cs16 (drop the pm_shared/gamerules code here), android/ (notes).
WASD move, mouse look, Space jump, Ctrl duck (hold), Shift walk, Esc quit.

## Desktop (Windows / Linux)

Needs CMake 3.20+, Ninja (or Make) and GCC or Clang. MSVC (`cl.exe`) is not supported. SDL3 is fetched and linked statically, so the game is one executable plus `assets/cstrike/`.

**Linux** - install the SDL3 build deps once (Debian/Ubuntu): `sudo apt install build-essential cmake ninja-build libx11-dev libxext-dev libxcursor-dev libxi-dev libxrandr-dev libxfixes-dev libxss-dev libwayland-dev wayland-protocols libxkbcommon-dev libdecor-0-dev libasound2-dev libpulse-dev libgl-dev libegl-dev libdrm-dev libgbm-dev libudev-dev libdbus-1-dev`. Then `cmake -S . -B build -G Ninja && cmake --build build --target cs16_sdl3 && ./build/cs16_sdl3`.

**Windows** - install [MSYS2](https://www.msys2.org), open the *MSYS2 MINGW64* shell and run `pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja`, then the same three commands as Linux (`./build/cs16_sdl3.exe`). The exe is a GUI-subsystem program with no console window; configure with `-DCS16_CONSOLE=ON` to see the `SDL_Log` output. Cross-compiling from Linux works too with `x86_64-w64-mingw32-g++-posix` and a MinGW toolchain file.

**Portable package** - `cmake --install build --prefix dist` gives `dist/` (exe + `assets/cstrike/`); `cd build && cpack` writes `Counter-Droid-Windows-*.zip` / `Counter-Droid-Linux-*.tar.gz`. Actions > "Build Desktop (Windows + Linux)" does this on every push and attaches the packages to a `v*` release next to the APK. `-DCS16_STATIC_SDL=OFF` links a shared SDL3 instead (`SDL3.dll` / `libSDL3.so` is copied beside the exe). Config and the skin folder live in SDL's pref path (`%APPDATA%\cs16\cs16_sdl3\` on Windows, `~/.local/share/cs16/cs16_sdl3/` on Linux). Controls: the keyboard / mouse / gamepad ones at the top; the touch UI appears only on touch screens or with `CS16_TOUCH=1`.

## Android APK
Push this repo to GitHub: Actions > "Build And Deploy" builds the signed release APK `Counter-Droid.apk` (arm64-v8a) and
uploads it as an artifact; a `v*` tag also publishes it as a GitHub Release. Locally: Android Studio, open android/, or `cd android && ./gradlew assembleRelease`
(needs JDK 17 + Android SDK/NDK). Game data goes in assets/cstrike/ and is packed into the APK.
Package id: com.cs.droid (app name: Counter Droid), landscape, SDL3 3.2.10 fetched by CMake.

## Movement (pm_shared) wiring
Real GoldSrc PM_Move runs every 100 Hz tick (src/game/pm_glue.cpp). Engine callbacks (traces, point contents, test position)
are served by a box-collision stand-in (src/game/pm_world.cpp) until a BSP loader exists. Movement settings are the
standard CS 1.6 server defaults (gravity 800, accelerate 5, airaccelerate 10, friction 4, stopspeed 75, stepsize 18, maxspeed 250 for the player).
Self-test: build then run ./build/pm_test (jump height, gravity, speed cap, duck, stairs, wall, ledges).
Stubbed: footstep/sound callbacks, ladders/water (no BSP contents), surface textures.
Run speed follows the held weapon (`PmGlue::setMaxSpeed`, called every tick by `Game` and by each bot; zoomed weapons use their zoom speed; 250 only until the first call).
Physinfo is real now: `PmGlue::setPhysinfo(key, value)` fills the `\\key\\value` string pm_shared reads. Console / command: `slj 1` turns on the super long jump (duck-jump while moving; off by default), `autobhop 1` makes a held jump key re-jump on landing (CS 1.6 has no autohop, so off by default; the speed cap above still applies). Timed bunnyhopping already worked.
License note: pm_shared is GPL/Valve-licensed code; keep that in mind if you distribute the APK.

## Gamepad
`Input` (src/platform/input.cpp) opens the first gamepad (hot-plug aware) through SDL's standard mapping: left stick move (analog), right stick look (dead zone + squared curve, 220 / 140 deg/s), RT fire, LT secondary fire / scope, A jump, B duck (hold), X reload, Y use / pick up, L3 walk (hold), D-pad up / right / down / left = slot1 / slot2 / slot3 / slot4, Back = buy menu, Start = main menu. Buttons that send commands go through `Input::takeCommands()` and the same router as the touch buttons. Menus (main, pause, options, multiplayer, buy) are driven by the pad too: D-pad or left stick move (hold repeats), A select, B back (buy menu: its Back / Exit row), LB / RB = left / right (option values, model cycle), Start / Back close the menu (resume). The pad's buttons become synthetic key presses in `Engine::event`. Fingers need nothing here: `TouchControls` consumes the finger events and the engine turns finger -> mouse events off.

## Touch controls
Loads your Xash3D touch layout unchanged: assets/cstrike/touch/touch_presets/my_touch.cfg (+ icons in assets/cstrike/touch/).
- Left half: joystick (the `_joy` button, or a floating stick from first contact in the `_move` zone). Right half: look (`_look` zone).
- Buttons follow the cfg: +attack, +attack2, +jump, +duck, +reload held; slot1-3, nade_*, buy, pickup, menu are one-shot commands -> Game::onCommand().
- Button heights keep the cfg's pixel aspect on any screen shape (same as Xash). Weapon icons from assets/cstrike/touch/weapon_icons sit in the slot/grenade rings;
  call TouchControls::setSlotIcon("slot_primary","m4a1") when the loadout changes.
- Always on in the Android build. On desktop: CS16_TOUCH=1 ./cs16_sdl3 (mouse acts as a finger), or automatic when a touch screen is present.
Tests: ./build/touch_test assets/cstrike/touch/touch_presets/my_touch.cfg

## MDL models (GoldSrc studio, v10)
`src/render/mdl.{h,cpp}` loads .mdl files: bones, bodyparts/submodels, skins, 8-bit textures (-> RGBA, masked = alpha 0),
sequences (RLE animation, frame interpolation, multi-blend), events, attachments. Companion files are picked up automatically:
`<name>T.mdl` (textures) and `<name>01.mdl`, `02.mdl`... (external animation groups). Files go through SDL_LoadFile, so APK assets work.
```cpp
mdl::Model m; std::string err;
if (!m.load("models/v_ak47.mdl", &err)) SDL_Log("%s", err.c_str());
std::vector<mdl::Mat34> bones; mdl::MeshBuffer mesh;
float frame = 0; int seq = m.findSequence("idle1");
m.advance(seq, frame, dt);              // loops / clamps per sequence flags
m.pose(seq, frame, bones);              // model-space bone matrices (blend 0..1 for multi-blend seqs)
m.buildMesh(/*body*/0, /*skin*/0, bones, mesh);   // skinned triangle list + per-texture batches
m.attachmentPos(m.findAttachment("muzzle"), bones, xyz);
```
Corrupt/truncated files fail with an error string (every offset is bounds-checked; fuzzed under ASan/UBSan).
Bone controllers, hitboxes and sound events are implemented (below). **Root motion**: STUDIO_X/Y/Z pin the sequence's motion bone translation and STUDIO_LX/LY/LZ slide it along `linearMove` over the sequence (done in `pose()`); `m.rootMotion(seq, fromFrame, toFrame, out)` gives the entity movement to apply. **Chrome / fullbright**: NF_CHROME textures use the view-space normal as environment-map coordinates (GoldSrc StudioChrome) in the GPU mesh shader and the CPU viewmodel path; NF_FULLBRIGHT skips lighting in the GPU shader. The CPU third-person fallback (`player_view::tri`) does chrome and fullbright too; additive batches on the GPU mesh path are not done.
**Bone controllers**: `m.controllers()` lists them (bone, type, start/end, rest, index 0..3 = blend, 4 = mouth). `m.pose(seq, frame, bones, blend, ctrl)` takes an optional
array of `mdl::kNumControllers` bytes (0..255) and applies them like the engine's `StudioCalcBoneAdj` (linear start..end, loop type in degrees, mouth 0..64, rotation
controllers in degrees -> radians); `nullptr` keeps the compiled pose. Start from `m.controllerRest(ctrl)` and change single values (`poseMix` / `poseGait` take it too).
**Hitboxes**: `m.hitboxes()` (bone, group 1 head / 2 chest / 3 stomach / 4-5 arms / 6-7 legs, bone-space box) and
`m.traceHitboxes(bones, start, end, t, &group, &box)`, a ray test in model space against a posed skeleton (nearest box entry).
**Sound events**: `m.soundEvents(seq, fromFrame, toFrame)` returns the wavs of the sequence's AE_SV_PLAYSOUND (1004) / AE_CL_PLAYSOUND (5004) events in a frame window
(name + optional volume), `m.soundTable()` every wav the model can play (for precaching). The studiohdr's own `soundtable` fields are an unused leftover in version 10 and are ignored.
Bullets use the hitboxes: `Game::traceRay` tests the actor hull first (broad phase), then the hitboxes of `models/player/leet/leet.mdl` posed as `idle1` (standing) or
`crouch_idle` (ducked), placed on the hull's floor and turned by the actor's yaw. A bullet that crosses the hull but touches no box flies on; the hit group comes from the
box (head x4 = headshot kill-feed, legs x0.75, ...). Without that file it falls back to the old height-fraction groups. For bots and remote players the pose is the one they are drawn in this frame: `Engine::animateBots` calls `PlayerView::poseReference` (same action, sequences and frames as the renderer, posed on leet) and hands the skeleton to `Game::setActorPose`, so a running, crouch-running, reloading or dying player's boxes move with the animation. The local player and any actor without a supplied pose still use the static `idle1` / `crouch_idle` pose.
Test: `python3 tools/make_test_mdl.py test.mdl && ./build/mdl_test test.mdl` (or pass any real .mdl to dump its info).

## Animation state machine (.anim)
`src/render/anim_fsm.{h,cpp}`: animation logic lives in a text file instead of code. Game code only sets parameters;
the graph picks sequences, crossfades, and emits events. Full syntax is documented at the top of `anim_fsm.h`.
```
param speed float 0
param fire  trigger
default idle
state idle  seq=idle1 loop
state shoot seq=shoot1 once on_enter=sfx_shoot
transition any   shoot fade=0.03 restart if fire
transition shoot idle  fade=0.1 exit          # 'exit' = when the one-shot finishes (exittime=0.7 for 70%)
```
```cpp
mdl::AnimGraph graph; graph.load("anim/v_ak47.anim", model, &err);   // errors carry the line number
mdl::AnimController ctl; ctl.init(&model, &graph);
ctl.setEventCallback([](const mdl::AnimEvent& e){ /* e.name: "sfx_shoot", or "mdl" for events baked into the MDL */ });
ctl.setFloat("speed", spd); ctl.trigger("fire");   // unknown names are ignored, so one game can drive any graph
ctl.update(dt); ctl.evaluate(bones); model.buildMesh(0, 0, bones, mesh);
```
- Conditions: `name`, `!name`, `name OP number` (`> < >= <= == !=`), joined with `&&`. Transitions are checked in file order, first match wins, one per update.
- Triggers last exactly one update (consumed whether or not a transition used them); use `bool` for buffered input.
- `blend=<param> blendmin= blendmax=` maps a parameter onto multi-blend sequences (e.g. walk/run by speed).
- Crossfades blend per bone (slerp + lerp). Interrupting a fade drops the older source animation (tiny pop).
- Test: `./build/anim_test test.mdl your.anim` (transitions, triggers, events, crossfade, error messages, 6000-graph fuzz); the test needs a `.anim` written for the generated test model, the template for that was removed.

## Weapons (ported from ReGameDLL_CS / cs16-client)
`src/game/weapons.{h,cpp}` is the CS 1.6 weapon logic with no engine dependencies. `Game::tick` feeds it the player state each tick
(`cs::PlayerInput`: on-ground, ducking, speed, buttons, view angles, eye position) and it returns `cs::Events` (shots, sounds, anim triggers) plus a view punch.
- Ported: damage, range modifier, penetration, bullet distance, cycle/reload times, clip + reserve limits, max speed (incl. scoped), accuracy models
  (cubic/square/pistol-time/sniper-time), per-state spread tiers (air/moving/duck/standing), `KickBack` recoil tables, shots-fired decay,
  scope levels (Scout/AWP/G3SG1/SG550 and AUG/SG552 zoom), M4A1/USP silencer, Glock18/FAMAS burst, shell-by-shell shotgun reload,
  `FireBullets3` (spread, wall penetration by surface type, distance falloff) and the 9/6 pellet buckshot fan.
- Stubbed / data only: knife melee, grenades, shields, C4. `Game::traceRay` only knows the box world (entity = -1), so hook players/bots in there.
- Commands: `slot1` primary, `slot2` pistol, `slot3` knife, `slot4` grenades. The game starts with knife + team pistol; buy the rest.
- Anim triggers sent to the `.anim` graph: `fire`, `reload`, `draw`.
Test: `./build/weapon_test` (31 checks: spread/recoil numbers, semi-auto, bursts, zoom, shotgun reload, penetration, Game integration).

## First-person weapon models (view models)
`src/render/viewmodel.{h,cpp}` draws the current weapon's `assets/cstrike/models/v_<weapon>.mdl` (28 CS 1.6 models) on top of the frame and is driven by
the weapon logic: `Engine::frame` swaps the model when `Arsenal::current()` changes (draw anim) and calls `ViewModel::feed(events, arsenal)`.
- Sequences are picked by name: idle/draw/reload/shoot* (random, `shootlast`/`shoot_empty` on the last round), Elite alternates `shoot_left*`/`shoot_right*`,
  USP/M4A1 use the `_unsil` set while unsilenced and `add_silencer`/`detach_silencer` on toggle, shotguns chain `start_reload` -> `insert` -> `after_reload`,
  knife alternates `midslash1/2`, grenades play `pullpin` (throw logic is still stubbed). Idle loops; every one-shot falls back to idle.
- Placement is `src/render/viewmodel_math.cpp`, ported from cs16-client `cl_dll/view.cpp`: gun origin = eye, `-1` on world z, then `V_CalcQuakeGuns`
- Pitch offsets: `kLookDownFar` / `kLookUpLower` in `viewmodel_math.h` (defaults 1.5 / 1.5 game units, scaled by sin(pitch)): looking down the gun sits a little farther from the eye, looking up a little lower. Pitch 0 is unchanged; set both to 0 for stock.
  (+1 forward, +1 up, `right * GetGunOffset(weapon)`; the per-weapon table is copied verbatim, weapons not in it - Elite, knife, grenades - get no offset),
  gun angles = view angles while the camera also gets the recoil punch (so the gun dips on every shot). The default `cl_righthand 1` root-bone Y mirror from
  `StudioModelRenderer.cpp` is applied (not for the knife, like `g_bHoldingKnife`); the offset table assumes it.
- Deliberately left out: view bob (`V_CalcBob` origin/tilt), idle sway, weapon lag. Hidden while scoped (fov <= 40), like the original.
- Rasterized on the CPU with a per-pixel z-buffer (`src/render/zraster.{h,cpp}`, perspective-correct, additive textures after opaque ones, no depth write), then composited over the frame (`zlayer`), so thin geometry no longer sorts wrongly. Above `kViewModelMaxLines` (720) screen lines it renders smaller and is upscaled.
Test: `./build/viewmodel_test assets/cstrike/models/` (offset table, placement maths, projects every v_ model); add `out.ppm ak47` to also dump a software render.

## Muzzle flash
`src/render/sprite.{h,cpp}` loads GoldSrc `.spr` (IDSP v2); `assets/cstrike/sprites/muzzleflash1..4.spr` are the flash sprites. `ViewModel` runs the MDL's own
studio events like GoldSrc: event 5001/5011/5021/5031 = attachment 0/1/2/3, option = flash type, fired when the shoot sequence reaches the event frame
(frame 0), so M4A1/USP use attachment 2 unsilenced and Elite alternates attachments 0/1. Engine `R_MuzzleFlash` rules: sprite = `type % 10`
(muzzleflash1..4), scale = `(type / 10) * 0.1` (0.5 if the tens digit is 0), additive, full brightness, one random frame, random roll (0-20 deg for sprite 1,
0-359 otherwise), alive 0.01 s (at least one drawn frame). Positioned at the model attachment through the same bones/placement as the mesh, drawn behind
the gun (the viewmodel uses a squeezed depth range, so it hides part of the flash). The gun is also brightened briefly (`kFlashGunLight`, 0 = off),
standing in for the EF_MUZZLEFLASH dlight. The world dlight is done too: `Engine` feeds `ViewModel::flashLevel()` to `GpuWorld::setDlight` (warm point light 28 units ahead of the eye, radius 100-131, linear falloff, fading over ~0.1 s) and the map and the skinned models are lit by it in the GPU shaders. No shadowing (walls do not block it). The CPU fallback has it too, as a post pass (`wr::addDlight`: rebuilds each pixel's world position from the z-buffer, same linear falloff, no facing term).

## Maps (.glb)
`src/map/glb.{h,cpp}` loads glTF 2.0 binaries (node hierarchy, triangle meshes, materials, embedded or external images; bounds-checked,
no SDL). `src/map/map.{h,cpp}` turns one into a game map in GoldSrc units: y-up -> z-up as (x, -z, y) * scale, textures per material
from `maps/<name>/<material>.png` (or embedded), spawns and options from `maps/<name>.cfg` (format at the top of `map.h`).
- Collision: map triangles go into `PmWorld::mesh` (2D grid broad-phase, swept AABB vs triangle with SAT, exact ray cast for the point
  hull). `sweepWorld()` serves pm_shared traces and bullet traces. Triangles are two-sided and have no volume.
- Rendering: `src/render/world_raster.{h,cpp}` software rasterizer (perspective-correct, z-buffer), 360 lines internal, scaled up with
  nearest filtering; the viewmodel is drawn on top at full resolution. Horizontal FOV is widened from the 4:3 base like GoldSrc.
- de_dust2 is in `assets/cstrike/maps/` and loads at start. `CS16_MAP=name` picks another map, `CS16_MAP=` (empty) the box test level.
- Test: `./build/map_test assets/cstrike/maps/ de_dust2` (spawn floor checks), add `out.ppm x y z pitch yaw [w h]` to render a frame.
Not implemented: lightmaps/vertex lighting (flat sun shading), water/ladders/brush entities, PVS (all ~8.8k triangles are submitted).


## Crouching (real CS 1.6 numbers, straight from pm_shared)
- Hull 72 -> 36 units (origin drops 18 on the ground), view offset 17 -> 12 (eye 53 -> 30 above the floor).
- Duck takes 0.4 s (view eases down on a spline, hull swaps at the end); in the air the duck hull applies at once.
- Crouched move speed = weapon max speed x 0.333 (AK-47: 221 -> 73.6). Crouch-jump apex 45 units.
- Standing up: hull and movement snap back at once (as in CS 1.6); the camera alone eases up over 0.1 s (`Game::kStandEase`, set 0 for stock behaviour).
- Releasing duck under a low ceiling keeps you crouched until there is room to stand.
- Touch: a button with command `+duck` is hold-to-crouch; use `toggleduck` as its command for tap-to-toggle.
- Weapon accuracy/recoil already switch to the duck tier (see `Cond::Duck` in weapons.cpp).
- Test level has a 50-unit crawl space (stand = blocked, crouch = fits): `./build/pm_test`.

## Jumping / bunnyhop timing (CS 1.6, verified against pm_shared)
- Takeoff vz = sqrt(2*800*45); holding jump gives one hop (no autohop). Release and press again to hop.
- Jump on the first frame after landing: PM_Jump runs before PM_Friction, so you keep all your speed.
- Late by one 100 Hz frame: ~11% slower (221 -> 197 with the AK-47); 5 frames late: 137; it keeps bleeding off until
  the 1315 ms `fuser2` timer set at takeoff expires (that timer also weakens a quick re-jump: vz 227 vs 260).
- Takeoff speed above 1.2 x max speed is cropped (PM_PreventMegaBunnyJumping).

## Walk key
- Shift (or a touch button with command `+speed`) walks at 0.52 x the weapon's max speed (cl_movespeedkey): AK-47 115, knife 130.
  Diagonals are capped to the same speed. Weapon spread already uses the real speed, so walking is as accurate as standing.

## Skybox
`assets/cstrike/sky/<name>/{ft,bk,lf,rt,up,dn}.png` (GoldSrc face names). The default set is `des`; set `CS16_SKY=<name>` to pick another
set, or `CS16_SKY=` (empty) to fall back to the map's flat `sky r g b` colour. It is drawn only behind pixels the map leaves empty
(`src/render/skybox.cpp`, called from `world_raster.cpp`).

## Lighting (CS 1.6 look)
World surfaces use baked lightmaps like GoldSrc: `assets/cstrike/maps/<name>.lm`, one 16-unit-luxel lightmap per triangle side
(sun with soft shadows + sky ambient scaled by hemisphere occlusion). At runtime the pixel is `texture x lightmap`, with the
lightmap byte (linear light in 2.2 gamma, 255 = full texture brightness) passed through GoldSrc's own `BuildGammaTable` curve (`wr::goldsrcLight`: lightgamma 2.5, brightness 1 = the engine defaults) so shadows stay readable, then an optional gamma/brightness/
contrast pass. Re-bake after changing the map or the sun: `./lightbake assets/cstrike/maps/ de_dust2 [sunI ambI]` (a stale/missing
.lm falls back to the old flat shading). Tweak live with env vars: `CS16_LIGHTGAMMA` (2.5), `CS16_LIGHTBRIGHT` (1),
`CS16_GAMMA` (1), `CS16_BRIGHT` (1), `CS16_CONTRAST` (1), `CS16_LIGHT=0` (fullbright). Sun direction/colours are constants in
`src/tools_lightbake.cpp`; `wr::look()` exposes the same values to an in-game menu.

The first-person weapon is lit like GoldSrc's viewmodel: each frame the lightmap under the player's eye is sampled
(`wr::lightAtPoint`) and eased into a colour multiplier on the viewmodel (floor 0.15), so the gun darkens in shade and tunnels.

## Shell ejection (brass)
`src/game/brass.{h,cpp}` is the casing simulation (no SDL): launch velocity as cs16-client's `EV_GetDefaultShellInfo` (player velocity + right 50-70 + up 100-150 + forward 25),
random spin up to 256 deg/s, gravity 800, point-trace bounces against the map (`Game::updateEffects`), settles flat on the floor, fades out over the last 0.6 s of a 2.5 s life.
Spawn point = the viewmodel's **attachment 1** (the ejection port; the akimbo Elites use attachments 2/3 for their two ports). Trigger = the studio muzzle event of the shoot
sequence, except AWP/Scout which eject when the bolt is worked (the `boltup` / `scout_bolt` sound event in the sequence).
Models (assets/cstrike/models/): `pshell.mdl` pistols + 9mm/.45 SMGs, `rshell.mdl` rifles/P90/M249, `rshell_big.mdl` AWP/Scout/G3SG1, `shotgunshell.mdl` M3/XM1014
(optional: without it `rshell.mdl` is drawn 1.6x larger and tinted red). `src/render/brass_view.{h,cpp}` draws them over the world with the world's depth buffer as the wall test, under the viewmodel.
`Game::takeBrassBounces()` reports hard impacts (position, speed, shell type) for the pl_shell1-3 / sshell1-3 sounds once audio exists.
Tuning constants are at the top of `brass.h`. Test: `./build/brass_test`.

## Bullet holes (decals)
Every bullet / buckshot pellet that ends on the map leaves a decal (`Game::decals()`, newest last, capped at `decal::kMaxInstances` = 300, oldest dropped first).
Textures come from the stock `assets/cstrike/decals.wad` (`{shot1`..`{shot5`, one picked at random per hit like `DECAL_GUNSHOT1 + RANDOM_LONG(0,4)`, random roll).
- `src/render/wad.{h,cpp}`: WAD3 reader (miptex lumps, bounds-checked, no SDL). Names starting with `{` follow the engine rules: last palette entry
  pure blue = alpha test (index 255 transparent), anything else = alpha gradient (RGB = last palette entry, alpha = pixel index; that is what decals.wad uses).
  Other decals in the same WAD ({blood1.., {smscorch1.., {bigshot1..) decode the same way: `wad::Archive::texture(name, img)`.
- `src/render/decal.{h,cpp}`: `decal::Instance` (position, surface normal, roll, variant) and `decal::Textures` (loads the five shot textures from the WAD bytes).
- `wr::render(map, cam, fb, sky, &decals, &decalTex)` blends them in a pass after the world and before sky/tone. Each decal is a flat 16x16-unit quad on the plane it was
  shot into; a pixel is only touched when the world depth buffer agrees with that plane (two-sided test), so holes stop at the wall's edge, never show through
  walls and are skipped when seen from behind. Only one extra pass, no per-surface data. 300 spread-out decals cost ~2-3 ms/frame on a desktop CPU at 640x360.
- Penetration: each segment of a penetrating bullet that hits a surface marks that surface (an AK round through a thin wall can leave two holes). Exit holes
  are drawn on the far side too (`Game::addExitDecal` / `addPenetrationExit`, in the trace callback of `Game::resolveShot`): when the resumed segment hits the wall's
  back face it gets the hole there; otherwise the far surface is looked up backwards from where the bullet resumed, and a zero-thickness wall gets the hole on its
  back side. Exit holes face away from the shooter (so they are only visible from the far side) and spawn no smoke puff.
- Missing `decals.wad`: logged, shots simply leave no marks.
Test: `./build/decal_test assets/cstrike/ [frame.ppm]` (WAD decode + corruption fuzz, rendering checks on de_dust2, a real `Game` firing at a wall, the 300 cap).

## Wall smoke puffs
Each world impact spawns one of `assets/cstrike/sprites/wall_puff1..4.spr` (additive, 30 frames). Speed, size, drift and brightness are in `src/render/puff.h`.

## Player models
`assets/cstrike/models/player/` holds 4 T and 4 CT models. Only `leet.mdl` carries animations; the other seven were stripped with `tools/strip_player_anims.py` and share leet's sequences, matched by bone name (`mdl::Model::shareAnimations`). Models that still have their own sequences keep them. Stand-ins are placed at spawn points; Each stand-in animates on its own (`PlayerView::drive`): shot -> flinch, killed -> death1..3 (holds the last frame until respawn). F7 forces one action on all of them (idle, walk, run, crouch, crouch-run, shoot, reload, jump, flinch, death, crouch-death), then returns to automatic (`src/render/player_view.cpp`).

Stand-ins hold the weapon you have selected (`assets/cstrike/models/p_*.mdl`), bone-merged onto the player skeleton like GoldSrc, with the matching aim / shoot / reload set.

## Buy menu (retro 2000s style)
`src/render/buy_menu.{h,cpp}`: olive-drab VGUI-style window, orange pixel text with shadow, numbered list, weapon preview with orange icon + stat bars.
Keys: B / touch "buy" opens, 1-9 pick, 0 back/exit, Up/Down + Enter, Esc closes. Tap outside the window to close on touch.
Preview offscreen: `./build/buymenu_shot assets/cstrike/ shot.bmp 1280 720 [category 1-7] [money]` (run with SDL_VIDEODRIVER=dummy).

## Main menu
`src/render/main_menu.{h,cpp}` (+ shared look in `render/retro_ui.h`): the game now starts on a retro main menu over the slowly turning map:
Multiplayer (LAN: LAN Hotspot / LAN Router pages, see below), New Game, Options (team, kill messages, bot difficulty, touch / mouse look, audio, video), Quit.
**Multiplayer (LAN, `src/net/net.{h,cpp}`, ENet over UDP)**: the Multiplayer window has two pages. *LAN Hotspot*: Create Server, Router IP (type the host's address) and Connect to Server.
*LAN Router*: Create Server, Find Server (broadcasts on every network interface; hosts answer within ~2 s and the list fills in) and Connect to Server. The host listens on UDP 40000 and answers
discovery on 40001; up to 8 players. The menu only reports the choice and the engine does the networking; the pause window shows `Router IP x  Ping n ms`.
What is synced: chat; movement (everybody simulates their own and reports ~20 times a second, the host relays); combat (the shooter resolves his bullets against the remote players he sees,
the hit goes to the victim, who applies damage and announces his death; shots are relayed for animation and bullet holes); and the match (the host runs the rules and sends round messages and a clock,
clients follow; weapons dropped on the floor are relayed). Remote players show up as bots-like actors, animated and hit-tested like bots.
Grenades are synced too (protocol `CS16NET7`: builds must match to join): you simulate your own grenade, announce the throw (origin, direction, how long the pin was out) and later where it went off, and the host relays both.
The other devices fly a copy, fast-forwarded by the estimated link delay, that only goes off on that message (if it never comes it goes off 2 s after its fuse). Every device runs the effects and applies the blast to **its own player only**
(the victim applies damage, like bullets), so nobody is hurt twice. Flashbang and smoke effects are local to each device.
Blast knockback (single player and multiplayer): HE pushes whoever it hurts, GoldSrc's DamageForce (damage x 5, max 1000 units/s) times `nade::kKnockScale` (0.6, a tuning knob); blocked friendly fire pushes nobody.
Internet play: *Router IP* takes an IPv4 address or a host name, optionally `:port` (`my.server.net:40000`); the host forwards UDP 40000 on its router. There is no internet server list and no NAT punch-through: it is direct connect only (LAN discovery still only finds LAN hosts).
Latency handling: you always move on your own prediction (everybody simulates their own player, so your controls never wait for the network). Other players are drawn between two reports, `netinterp::Buffer::delay()` behind the newest one (70 ms on a steady link, up to 250 ms on a jittery one),
extrapolated with their velocity up to 120 ms when packets are late (a player standing on the floor is not sunk). Bullets are resolved by the *shooter* against exactly those drawn positions, so what you see is what you hit.
There is no host-side rewind or validation of hits: nothing stops a modified client from claiming hits (fine for friends, not for a public server).
**Long-distance / lossy links**: shots, hits and kills are sent twice, as the normal reliable packet and as an immediate unsequenced twin in its own datagram (ENet bundles queued commands into one datagram, so the twin needs `enet_host_flush` in between). The receiver keeps the first copy and drops the other by a per-sender 16-bit sequence window (`Dedup` in `net.cpp`, wrapped in a `kDup` message). A lost reliable packet otherwise waits for ENet's retransmit timer, several times the ping: on a simulated 285 ms link with 8% loss the worst hit/kill delay went from ~577 ms to ~153 ms. Cost: about 3 bytes + one extra packet per combat event; these events are no longer delivered in send order (each hit is independent damage, so order does not matter). Round, cfg, drop, grenade and chat messages stay plain reliable-ordered. Measure with `tools/nettests/wanproxy.py` (loss, delay, jitter, byte counts) + `wan_test.cpp`: `python3 wanproxy.py 0.08 125 30 41000 30 & ./wan_test 26 41000`.
Net tests (no SDL needed beyond `SDL_GetTicks`): `tools/nettests/` (`nettest`, `nadetest` grenade relay + host-name connect, `interp_test`), build each with ENet from `extern/enet`; `nade_net_test` (CMake) runs two headless Games through a fake link.

New Game > Game Mode page (CS 1.6 cvars, per match; Classic and VIP Escort show the ones that apply): round time (mp_roundtime), freeze time (mp_freezetime),
rounds to win (mp_winlimit), frag limit (mp_fraglimit), time limit (mp_timelimit), start money (mp_startmoney), friendly fire (mp_friendlyfire),
bot knives only (bot_knives_only). Left/Right change a value backwards/forwards. Tables and defaults live in `src/game/gamemode.h`.
Bot names: `assets/cstrike/botm.cfg` ([CT] / [T] sections, 1750 names each).
Esc / the touch "menu" button in game opens it again, with an extra "Resume Game" entry. New Game calls `Game::newGame(ct)` ($800, knife + team pistol).
Preview: `./build/mainmenu_shot assets/cstrike/ shot.bmp 1280 720 [page 0 main|1 options|2 multi] [inGame 0|1] [selected]`.

## Renderer: CPU / GPU split (OpenGL 3.0 / OpenGL ES 3.0)
The world is drawn on the GPU by `src/render/gpu_world.{h,cpp}` (loader: `src/render/gl_api.{h,cpp}`), inside the GL context
of SDL's own renderer (`opengl` on desktop, `opengles2` on Android, which hands back a GLES 3.x context on GLES3 devices).
- CPU: 100 Hz movement and weapons, animation + skinning (`mdl buildMesh`), whole-actor culling, building the per-frame lists
  (decals, puffs, casings, actors), `lightAtPoint` (now a 128-unit grid lookup instead of a scan over every map triangle).
- GPU: map triangles (one static vertex buffer, one draw per texture), lightmaps (RGBA16F atlas holding the light-gamma
  curve, so it matches the CPU's LUT-then-bilinear), masked textures, skybox, bullet holes (two stencil passes give the same
  "only on its own surface" clipping as the CPU version), smoke puffs, player models, shell casings (now depth-tested per
  pixel), the gamma/contrast/brightness pass and the nearest upscale from the 360-line internal resolution.
- SDL's 2D renderer still draws the viewmodel, HUD, buy menu, main menu and touch controls on top; the GL state is saved and
  restored around the world pass so SDL's cached state stays valid.
- VSync is on (`CS16_VSYNC=0` to disable for benchmarks).
- Fallback: if the context is older than GL 3.0 / GLES 3.0, a shader fails, or `CS16_CPU=1` is set, the old CPU rasteriser runs.

## Game modes
New Game -> Game Mode (Classic / VIP Escort, team size) -> Team -> Player Models -> Play. `src/game/gamemode.h` holds the settings,
`Game::startMatch(cfg, ct, botSkill)` builds the match. Bot difficulty (Bad, Worse, Medium, Good, Best, Expert, Mixed = random per bot) is a row of the Game Mode page and of Options > Game; it is saved in config.cfg. Env defaults for New Game: `CS16_MODE=classic|vip`, `CS16_PLAYERS=n`.
- **Classic**: any team size from 1v1 to 12v12 (you included; you + mates vs enemies, all bots). Rounds: freeze time (5 s, nobody moves or shoots, buy menu open), then live;
  a round ends when a team has nobody alive (time up = CT win, no bomb). Dead players wait for the next round; survivors keep their gear, the dead lose it and rebuy.
  Win / loss money like CS. First team to 8 round wins takes the match, then a new match starts after 8 s.
- **VIP Escort**: same rules as Classic, but one CT is the VIP (pistol only, full armor). The Ts win the round if the VIP dies; the CTs win if every T is dead or time runs out.
Limits and constants live in `gm::Config` (winRounds, fragLimit, timeLimit, freezeTime, roundTime, ...). Test: `./build/mode_test` (run from the project dir so assets/cstrike/ is found).

**Knife**: slash (attack, 20 / 15 on quick follow-ups, 48 units) and stab (attack2, 65, 32 units, x3 from behind). The hit is a fan of 5 short traces
(centre + 9 units left/right/up/down) so the knife connects like CS's hull trace; the nearest fighter wins. Works for the player and bots: with a knife in hand
(bot_knives_only, or no ammo) bots run at the enemy, swing, and stab when right on top of it. Backstab uses the victim's yaw (the player's too).

**Options pages** (Options > Multiplayer / Crosshair / Sound / Video; saved to `config.cfg` in SDL's pref path, e.g. `~/.local/share/cs16/cs16_sdl3/`):
- *Multiplayer*: player name (Enter to type, Enter = ok, Esc = cancel; max 15 chars). Shown on the scoreboard and to the other players.
- *Crosshair*: colour (Green, Red, Blue, Yellow, Cyan, Pink, White) and size (Small / Medium / Large) with a live preview. Drawn by `src/render/crosshair.h`; hidden while scoped, dead or in the buy menu.
- *Sound*: master / effects / music volume (0-100 %). Stored only: the game has no audio yet.
- *Video*: resolution (Native, 640x480 ... 1920x1080; windowed = window size, fullscreen = closest display mode), aspect ratio (Normal 4:3 / Widescreen) and Stretch 4:3
  (Normal only: stretch the 4:3 picture over the window, or off = centred with black bars), plus Fullscreen. Resolution does nothing on Android.
- *Voice* (Options > Voice, multiplayer only; see `src/audio/voice.h`): laid out by the original `resource/OptionsSubVoice.res` (loaded like the Multiplayer / Mouse / Video pages), proximity voice chat at 8 kHz mono mu-law in 20 ms frames, relayed by the host. The voice key is rebindable under Keyboard > Voice chat (default V). Sliders move in 10 % steps; tapping a slider sets it directly.
  - *Enable voice in this game*: off = nothing is sent or played.
  - *Voice transmit volume* (50 % = unchanged) and *Boost microphone gain* (x3): the level of what you send.
  - *Voice receive volume*: other players' voices, multiplied with the master volume.
  - *Voice overdrive*: how far sound effects are turned down while someone is talking (0 = off). Music has no audio yet.
  - Added to the original page (drawn in the space its Miles label leaves free): *Push to talk* (off = the key toggles the mic and a noise gate decides what is sent; on = send only while the key is held, mic stays open 1.5 s after release) and *Mic sensitivity* (the open-mic gate, default 50 %; ignored in push to talk).
  - *Test microphone*: keeps the mic open and drives the 19-bar level meter; nothing is sent. Stops when you leave the page.
  - The touch `voicerecord` command still latches the mic on/off. Config keys: `voiceEnable`, `voiceMode` (1 = push to talk), `volVoice`, `micVol`, `micBoost`, `micSens`, `overdrive`, plus `key11` for the voice key.

## Dropped weapons
A dying player / bot drops its primary weapon (no primary: its pistol); the clip and reserve ammo stay on the weapon.
- **Pause menu > Drop Weapon** (right under Resume Game) throws the weapon in your hands and returns to the game. The knife is never droppable: while it is in hand the row is greyed out and does nothing. Also: **G** key / `drop` console command.
- **Pick up**: walk over a weapon when that slot is free (a short lock stops you re-taking what you just threw); **E** / the touch `pickup` button swaps it for the one you hold. Bots do not pick weapons up.
- Weapons lie on the floor 90 s (max 24); Classic clears them each round. Models: `assets/cstrike/models/w_<weapon>.mdl` (`src/render/drop_view.*`), logic in `src/game/game.cpp` (`dropOnDeath`, `dropWeapon`, `updateDrops`, `pickupTick`), data in `src/game/drops.h`.
- Test: `./build/drop_test`.

## Rendering optimisation (GPU path)
`src/render/world_cull.{h,cpp}` is a Unity-style visibility system that has no GL / SDL dependency:
- BVH over the map triangles (leaves of <= 16 triangles), hierarchical frustum culling (a node outside drops its whole subtree).
- Software occlusion culling: the BVH is walked front to back; each node's box is tested against a 128-wide conservative depth buffer and every
  surviving leaf rasterises its big opaque triangles into it as occluders (alpha-tested textures never occlude; only pixels an occluder covers completely count).
- Static batching: vertices are stored sorted by (texture, leaf); the visible runs go into one dynamic index buffer (16-bit when the map allows) -> one indexed draw per visible texture.
- Dynamic objects (players, weapon drops via `MeshItem::radius`, decals, smoke puffs) are tested against the same frustum + occlusion buffer. Puffs are sorted by texture (additive = order independent) so each texture is one draw.
- Cached uniform locations and mesh-texture lookups, no redundant texture / blend state changes.
Test: `./build/cull_test assets/cstrike/maps/ de_dust2 400` renders the whole map with a brute-force z-buffer from many cameras and fails if any triangle that owns a pixel was culled.

## Menu colours
`assets/cstrike/menu.cfg` recolours the main / pause / options menus and the buy menu (olive window, orange text by default). One line per colour: `name R G B [A]` or `name #RRGGBB[AA]`;
delete a line to get its default back. Re-read at start and each time a menu opens. Names: win, win_light, win_dark, well, bar, select, inset, well_dark, rule, cell, outline, tooltip, shade, text, text_bright, text_dim, disabled, red, green, blue.

## Grenades
HE / flashbang / smoke work like CS-Droid's (`src/game/grenades.{h,cpp}`, state machine in `Arsenal::nadeHeld / nadeTick`): press = pull the pin (fuse starts, HE 2.0 s, others 1.5 s), release = throw, hold too long = it drops and goes off at your feet.
Thrown grenades are tumbling `w_*.mdl` bodies (`WeaponDrop::thrown`), HE does 100 damage falling off to 0 at 350 units (blocked by walls) and looks like an explosion: a hot core + orange fireball (additive, tinted wall_puff sprites, `puff::Instance::fire`), embers, an orange blast light (`Game::blastLight`) and dark smoke that starts as the fire dies (`delay` = negative puff age), flashbangs white out whoever sees them (and blind bots), smoke is a cloud of big slow puffs that bots cannot see through.
The HD grenade models in `assets/cstrike/models` were shrunk with `tools/shrink_mdl.py` (texture downscale + UV fix-up + mesh decimation + strips); run it again on the originals with `python3 tools/shrink_mdl.py in.mdl out.mdl`.
Synced over the network and pushing on HE blasts: see *Multiplayer* above. Bots throw HE / flashbangs (`Game::botGrenades`). Not done: sounds for `Sfx::PinPull` / `Sfx::Throw` on the player's own grenades (check `onCommand` / audio before relying on this line).

## GoldSrc look (lighting / textures / post)
Following the usual "make it feel like GoldSrc" checklist:
- **Lighting**: no per-pixel lighting on models. `kMeshVS` (gpu_world.cpp) does the light, the Lambert term, the muzzle dlight and the chrome coordinates per vertex; the fragment shader only does texture * colour. The map uses baked lightmaps at GoldSrc's 16-unit luxels, no GI, no normal maps / PBR (diffuse only).
- **Textures**: `src/render/retro_tex.h` caps map textures at 128 x 128 (box-filtered down by powers of two) and cuts every texture (map and model) to RGB565 when it is loaded. `CS16_RETRO_TEX=0` turns it off, `CS16_RETRO_MAX=64` / `256` changes the cap. The GPU path samples them bilinear with no mipmaps (the CPU fallback stays point-sampled).
- **Post**: no anti-aliasing (no MSAA is requested; the picture is upscaled nearest).

## maps.pak (all maps in one compressed file)
`tools/pak/pakpack` packs everything under `assets/cstrike/maps` (bsp, glb, lm, nav, ngr, textures, maps.txt) into one zstd file, `maps.pak`
(33 MB -> 13 MB). Format: `src/platform/pak.h`; reader: `src/platform/pak.cpp`; `gfs::load` (`src/platform/gamefs.h`) reads it.
- Lookup order in `gfs::load`: game-folder override, then the loose file, then `maps.pak`. A loose file always wins, so editing a map
  while developing needs no re-pack. The map list (`Engine::scanMaps`) merges both.
- Desktop: `cmake --build build` builds `maps.pak` (target `maps_pak`, part of `cs16_sdl3`); `cmake --install` / cpack ship it instead
  of the loose maps. Android: CI runs `tools/pak` first (`pakpack assets/cstrike/maps.pak assets/cstrike maps`), then `build.gradle`
  leaves `cstrike/maps/**` out of the APK when `assets/cstrike/maps.pak` exists (without it, local builds pack the loose maps as before).
- By hand: `pakpack <out.pak> <baseDir> <subdir>...`, `pakpack --list <pak>`, `pakpack --verify <pak> <baseDir>`.
- `assets/cstrike/maps.pak` is a build output (in `.gitignore`); do not commit it.
