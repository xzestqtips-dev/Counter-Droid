cmake_minimum_required(VERSION 3.20)
project(cs16_sdl3 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# SDL3: use system package if present, otherwise fetch a pinned release.
find_package(SDL3 QUIET CONFIG)
if(NOT SDL3_FOUND)
  include(FetchContent)
  FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.2.10 GIT_SHALLOW TRUE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(SDL3)
endif()

# ENet (UDP networking for the LAN multiplayer), vendored in extern/enet.
add_library(enet STATIC
  extern/enet/callbacks.c extern/enet/compress.c extern/enet/host.c extern/enet/list.c extern/enet/packet.c
  extern/enet/peer.c extern/enet/protocol.c extern/enet/unix.c extern/enet/win32.c)
target_include_directories(enet PUBLIC extern/enet/include)
target_compile_definitions(enet PRIVATE HAS_FCNTL=1 HAS_POLL=1 HAS_GETADDRINFO=1 HAS_GETNAMEINFO=1 HAS_INET_PTON=1 HAS_INET_NTOP=1 HAS_MSGHDR_FLAGS=1 HAS_SOCKLEN_T=1)
if(WIN32)
  target_link_libraries(enet PUBLIC ws2_32 winmm)
endif()

file(GLOB CS16_PM_SRC extern/cs16/pm_shared/*.cpp)
add_library(game_core STATIC
  src/engine/engine.cpp
  src/audio/audio.cpp
  src/net/net.cpp
  src/platform/input.cpp
  src/platform/touch.cpp
  src/game/game.cpp
  src/game/weapons.cpp
  src/game/grenades.cpp
  src/game/economy.cpp
  src/game/brass.cpp
  src/game/nav.cpp
  src/game/bot.cpp
  src/game/pm_world.cpp
  src/game/pm_glue.cpp
  src/render/mdl.cpp
  src/render/anim_fsm.cpp
  src/render/zraster.cpp
  src/render/zlayer.cpp
  src/render/viewmodel_math.cpp
  src/render/viewmodel.cpp
  src/render/sprite.cpp
  src/render/brass_view.cpp
  src/render/drop_view.cpp
  src/render/world_raster.cpp
  src/render/gl_api.cpp
  src/render/gpu_world.cpp
  src/render/world_cull.cpp
  src/render/skybox.cpp
  src/render/wad.cpp
  src/render/decal.cpp
  src/render/buy_menu.cpp
  src/render/main_menu.cpp
  src/render/retro_ui.cpp
  src/render/player_view.cpp
  src/map/json.cpp
  src/map/glb.cpp
  src/map/map.cpp
  src/map/lightmap.cpp
  ${CS16_PM_SRC})
target_include_directories(game_core PUBLIC src extern/cs16/include extern/cs16/pm_shared extern/stb)
# pm_shared (GoldSrc) uses Windows string functions; compat header is force-included.
target_compile_options(game_core PRIVATE -include pm_compat.h -Wno-write-strings)
target_link_libraries(game_core PUBLIC SDL3::SDL3 enet)
# Gameplay, skinning and the CPU fallback rasteriser run on the CPU: optimise them even in debug builds (assembleDebug = -O0).
target_compile_options(game_core PRIVATE -O3)
# The baked lightmap (.lm) is only valid if the luxel layout comes out identical on every CPU. Fused multiply-add (the default on
# Android/arm64) changes a few triangle extents by one luxel, the .lm is then rejected as stale and the world falls back to flat
# shading (no shadows). Keep this geometry code strictly IEEE so the desktop bake and the phone runtime agree.
set_source_files_properties(src/map/map.cpp src/map/lightmap.cpp src/map/glb.cpp src/map/json.cpp
                            PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")

# Headless movement self-test (desktop): ./build/pm_test
if(NOT ANDROID)
  add_executable(lightbake src/tools_lightbake.cpp)
  target_link_libraries(lightbake PRIVATE game_core)
  add_executable(cull_test src/tools_cull_test.cpp)
  target_link_libraries(cull_test PRIVATE game_core)
  add_executable(map_test src/tools_map_test.cpp)
  target_link_libraries(map_test PRIVATE game_core)
  add_executable(pm_test src/tools_pm_test.cpp)
  target_link_libraries(pm_test PRIVATE game_core)
  add_executable(touch_test src/tools_touch_test.cpp)
  target_link_libraries(touch_test PRIVATE game_core)
  add_executable(mdl_test src/tools_mdl_test.cpp)
  target_link_libraries(mdl_test PRIVATE game_core)
  add_executable(anim_test src/tools_anim_test.cpp)
  target_link_libraries(anim_test PRIVATE game_core)
  add_executable(weapon_test src/tools_weapon_test.cpp)
  target_link_libraries(weapon_test PRIVATE game_core)
  add_executable(drop_test src/tools_drop_test.cpp)
  target_link_libraries(drop_test PRIVATE game_core)
  add_executable(viewmodel_test src/tools_viewmodel_test.cpp)
  target_link_libraries(viewmodel_test PRIVATE game_core)
  add_executable(brass_test src/tools_brass_test.cpp)
  target_link_libraries(brass_test PRIVATE game_core)
  add_executable(economy_test src/tools_economy_test.cpp)
  target_link_libraries(economy_test PRIVATE game_core)
  add_executable(decal_test src/tools_decal_test.cpp)
  target_link_libraries(decal_test PRIVATE game_core)
  add_executable(bot_test src/tools_bot_test.cpp)
  target_link_libraries(bot_test PRIVATE game_core)
  add_executable(mode_test src/tools_mode_test.cpp)
  target_link_libraries(mode_test PRIVATE game_core)
  add_executable(loadout_test src/tools_loadout_test.cpp)
  target_link_libraries(loadout_test PRIVATE game_core)
  add_executable(nade_net_test src/tools_nade_net_test.cpp)   # multiplayer grenades + blast knockback, headless (two Games, fake link)
  target_link_libraries(nade_net_test PRIVATE game_core)
endif()

if(ANDROID)
  add_library(main SHARED src/main.cpp)   # SDL3 Android expects libmain.so
else()
  add_executable(cs16_sdl3 src/main.cpp)
endif()
foreach(t main cs16_sdl3)
  if(TARGET ${t})
    target_link_libraries(${t} PRIVATE game_core)
  endif()
endforeach()

# Desktop: copy assets next to the executable (Android packs assets/ via Gradle).
if(NOT ANDROID)
  add_custom_command(TARGET cs16_sdl3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:cs16_sdl3>/assets)
endif()


if(NOT ANDROID)
  add_executable(buymenu_shot src/tools_buymenu_shot.cpp)
  target_link_libraries(buymenu_shot PRIVATE game_core)
  add_executable(mainmenu_shot src/tools_mainmenu_shot.cpp)
  target_link_libraries(mainmenu_shot PRIVATE game_core)
  add_executable(botside_shot src/tools_botside_shot.cpp)
  target_link_libraries(botside_shot PRIVATE game_core)
endif()

if(NOT ANDROID)
  add_executable(fullframe src/tools_fullframe.cpp)
  target_link_libraries(fullframe PRIVATE game_core)
endif()

if(NOT ANDROID)
  add_executable(inspect_test src/tools_inspect_test.cpp)
  target_link_libraries(inspect_test PRIVATE game_core)
endif()
