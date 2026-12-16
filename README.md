# Counter-Droid

A Counter-Strike 1.6 style shooter written in C++ with SDL3, for Android, Linux and Windows.

## Features

- CS 1.6 movement (GoldSrc `pm_shared`), weapons, recoil, buy menu and grenades
- de_dust2 with baked lightmaps, GoldSrc `.mdl` models, bullet holes and shell casings
- Bots with six skill levels (plus Mixed) that spread out, take cover and ambush
- LAN and direct-connect multiplayer for up to 8 players
- Touch, keyboard/mouse and gamepad controls

## Game modes

| Mode | Rules |
| --- | --- |
| Classic | Team rounds, no respawns |
| Deathmatch | Free for all with respawns |
| Team Deathmatch | Shared team frag limit with respawns |
| Last Man Standing | Free for all, no respawns, shrinking time limit |
| VIP Escort | One player is the VIP and the other team hunts him |

## Download

Every push to `main` builds all three platforms in GitHub Actions ("Build And Deploy").
Download the files from the run's artifacts, or from Releases for `v*` tags.

## Build

### Android

Needs JDK 17 and the Android SDK/NDK. The APK targets arm64-v8a, Android 7.0 or newer.

```
cd android && ./gradlew assembleRelease
```

### Linux

```
sudo apt install build-essential cmake ninja-build libx11-dev libxext-dev libxcursor-dev libxi-dev libxrandr-dev libxfixes-dev libxss-dev libxtst-dev libwayland-dev wayland-protocols libxkbcommon-dev libdecor-0-dev libasound2-dev libpulse-dev libgl-dev libegl-dev libgles-dev libdrm-dev libgbm-dev libudev-dev libdbus-1-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target cs16_sdl3
./build/cs16_sdl3
```

### Windows

In an MSYS2 MINGW64 shell (MSVC is not supported):

```
pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target cs16_sdl3
./build/cs16_sdl3.exe
```

## Controls

| Action | Keyboard | Gamepad |
| --- | --- | --- |
| Move / look | WASD / mouse | Left / right stick |
| Jump / crouch / walk | Space / Ctrl / Shift | A / B / L3 |
| Fire / aim | Left / right click | RT / LT |
| Buy menu | B | Back |
| Drop weapon | G | |
| Menu | Esc | Start |

On touch screens, use the left half to move, the right half to look and the on-screen buttons for actions.

## Notes

- `pm_shared` is GPL/Valve-licensed code, and the game uses Counter-Strike assets. Check the licensing before distributing builds.
- Technical details are in [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).
