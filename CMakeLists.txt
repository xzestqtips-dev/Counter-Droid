cmake_minimum_required(VERSION 3.20)
project(cs16_sdl3 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Desktop targets (Linux, Windows) need GCC or Clang: pm_shared is force-included with pm_compat.h (-include) and the GCC
# flags below. On Windows use MinGW-w64 (MSYS2 / llvm-mingw) or clang, not cl.exe.
if(MSVC AND NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  message(FATAL_ERROR "MSVC (cl.exe) is not supported. On Windows use MinGW-w64 (MSYS2 mingw64) or clang.")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# Desktop: link a fetched SDL3 statically so the game is one exe + assets/ (no SDL3.dll / libSDL3.so to ship).
option(CS16_STATIC_SDL "Link the fetched SDL3 statically (desktop)" ON)

# SDL3: use system package if present, otherwise fetch a pinned release.
find_package(SDL3 QUIET CONFIG)
if(NOT SDL3_FOUND)
  include(FetchContent)
  FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.2.10 GIT_SHALLOW TRUE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  if(NOT ANDROID AND CS16_STATIC_SDL)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
  endif()
  FetchContent_MakeAvailable(SDL3)
endif()

# zstd: decompresses maps.pak at run time (fetched like SDL3).
include(cmake/zstd.cmake)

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
  src/platform/pak.cpp
  src/game/game.cpp
  src/game/weapons.cpp
  src/game/grenades.cpp
  src/game/economy.cpp
  src/game/bomb.cpp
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
  src/render/vgui_menu.cpp
  src/cs_ui/cs_ui.cpp
  src/render/main_menu.cpp
  src/render/retro_ui.cpp
  src/render/player_view.cpp
  src/map/json.cpp
  src/map/glb.cpp
  src/map/map.cpp
  src/map/lightmap.cpp
  src/map/bsp.cpp
  ${CS16_PM_SRC})
target_include_directories(game_core PUBLIC src extern/cs16/include extern/cs16/pm_shared extern/stb)
# pm_shared (GoldSrc) uses Windows string functions; compat header is force-included.
target_compile_options(game_core PRIVATE -include pm_compat.h -Wno-write-strings)
target_link_libraries(game_core PUBLIC SDL3::SDL3 enet)
target_link_libraries(game_core PRIVATE libzstd_static)
# Gameplay, skinning and the CPU fallback rasteriser run on the CPU: optimise them even in debug builds (assembleDebug = -O0).
target_compile_options(game_core PRIVATE -O3)
# The baked lightmap (.lm) is only valid if the luxel layout comes out identical on every CPU. Fused multiply-add (the default on
# Android/arm64) changes a few triangle extents by one luxel, the .lm is then rejected as stale and the world falls back to flat
# shading (no shadows). Keep this geometry code strictly IEEE so the desktop bake and the phone runtime agree.
set_source_files_properties(src/map/map.cpp src/map/lightmap.cpp src/map/glb.cpp src/map/json.cpp src/map/bsp.cpp
                            PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")

# Headless movement self-test (desktop): ./build/pm_test
if(NOT ANDROID)
  add_executable(lightbake src/tools_lightbake.cpp)
  target_link_libraries(lightbake PRIVATE game_core)
  add_executable(navbake src/tools_navbake.cpp)
  target_link_libraries(navbake PRIVATE game_core)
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
  add_executable(view_test src/tools_view_test.cpp)
  target_include_directories(view_test PRIVATE src)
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
  # maps.pak: every file under assets/cstrike/maps in one zstd-compressed file. The packages ship it instead of the loose maps.
  add_subdirectory(tools/pak)
  file(GLOB_RECURSE CS16_MAP_FILES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/assets/cstrike/maps/*)
  add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/maps.pak
    COMMAND pakpack ${CMAKE_BINARY_DIR}/maps.pak ${CMAKE_SOURCE_DIR}/assets/cstrike maps
    DEPENDS pakpack ${CS16_MAP_FILES} COMMENT "Packing maps.pak")
  add_custom_target(maps_pak ALL DEPENDS ${CMAKE_BINARY_DIR}/maps.pak)
  add_dependencies(cs16_sdl3 maps_pak)

  add_custom_command(TARGET cs16_sdl3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:cs16_sdl3>/assets)

  if(WIN32)
    # No console window for the game (SDL's main-callbacks supplies WinMain); the test/tool executables keep theirs.
    # Configure with -DCS16_CONSOLE=ON to get the log window back.
    option(CS16_CONSOLE "Show a console window on Windows (SDL_Log output)" OFF)
    if(NOT CS16_CONSOLE)
      set_target_properties(cs16_sdl3 PROPERTIES WIN32_EXECUTABLE TRUE)
    endif()
    # MinGW: do not depend on libgcc / libstdc++ / winpthread DLLs.
    if(MINGW)
      target_link_options(cs16_sdl3 PRIVATE -static -static-libgcc -static-libstdc++)
    endif()
    # A shared SDL3 (system package or CS16_STATIC_SDL=OFF): put SDL3.dll next to the exe.
    if(TARGET SDL3::SDL3-shared)
      add_custom_command(TARGET cs16_sdl3 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:cs16_sdl3>)
    endif()
  elseif(UNIX AND NOT APPLE)
    # Shared SDL3 shipped beside the exe is found without LD_LIBRARY_PATH.
    set_target_properties(cs16_sdl3 PROPERTIES BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN")
  endif()

  # Portable package: cmake --install build --prefix dist && cpack  (zip on Windows, tar.gz on Linux)
  install(TARGETS cs16_sdl3 RUNTIME DESTINATION .)
  install(DIRECTORY ${CMAKE_SOURCE_DIR}/assets DESTINATION .
          REGEX "/cstrike/maps(/|$)" EXCLUDE)      # the maps ship as one file:
  install(FILES ${CMAKE_BINARY_DIR}/maps.pak DESTINATION assets/cstrike)
  install(FILES ${CMAKE_SOURCE_DIR}/README.md DESTINATION .)
  if(TARGET SDL3::SDL3-shared)
    install(FILES $<TARGET_FILE:SDL3::SDL3-shared> DESTINATION .)
  endif()
  set(CPACK_PACKAGE_NAME "Counter-Droid")
  set(CPACK_PACKAGE_FILE_NAME "Counter-Droid-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
  if(WIN32)
    set(CPACK_GENERATOR ZIP)
  else()
    set(CPACK_GENERATOR TGZ)
  endif()
  set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
  include(CPack)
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
