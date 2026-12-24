# Hot Wheels Micro Racers with SDL

A port of the PC game *Hot Wheels Micro Racers* (January 2000) to SDL3, made from the source of
[HWMR-decomp](https://github.com/Torisutan/HWMR-decomp). It needs the files of the original game; none are included.

The game plays as the original did. Everything new is an option.

## Features

- **Runs on today's computers:** Windows, Linux, Steam Deck and Mac, without DirectX or a CD in the drive
- **Sharp picture:** in the resolution of the screen with the hardware renderer, or the original's software picture in 256 colours
- **Wide pictures:** 16:9, 16:10, 21:9 or the shape of the window show more of the track at the sides
- **Smooth motion:** as many pictures as the screen can show instead of 40 a second, while driving and times stay the same
- **Exact surfaces:** textures do not bend, and nothing is missing close to the camera
- **Gamepads:** in races and in the menu, with rumble, and with the names of the buttons as on your gamepad
- **Your own controls:** change keys and buttons, dead zone, and how strongly stick and mouse steer
- **Options in the game:** F1 in the menu, no files to edit
- **Two players** on one screen, as in the original, with keyboard, mouse and gamepads
- **Repairs** of bugs of the original, for those who want them
- **RecompLauncher:** installs and updates the port, and has its options on the page of the game

What is new in each version is in [CHANGELOG.md](CHANGELOG.md).

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

## How to play

1. You need the files of an installed copy of the game: the folder with `HotWheels.exe` and `DATA` in it. On Linux and Mac, Wine can install it from
   the disc.
2. Get the file for your system from the [releases](https://github.com/Torisutan/hwmr-sdl/releases), or build it yourself (below).
3. Put the program into that folder and start it, or say where the folder is: `hwmr --data=/path/to/game`.

With [RecompLauncher](https://recomplauncher.com), choose the folder of the game there; it starts the game and has all options on the game's page.
Everything the game writes then stays in the launcher's folder for it.

## Build

CMake 3.16, a C and C++ compiler (GCC, Clang or Visual C++) and SDL 3 are needed. libvorbisfile is optional, for music as OGG files.

    cmake -S . -B build
    cmake --build build

- Without SDL 3 on the computer: `-DHWMR_FETCH_SDL=ON` downloads and builds it, and Ogg Vorbis.
- `packaging/pack.sh` makes the files of a release; a tag like `v1.2.3` on GitHub does it for all systems, with the text for it from `CHANGELOG.md`.
- 32-bit x86 on 64-bit Linux: `-DCMAKE_TOOLCHAIN_FILE=cmake/linux32.cmake`.
- With checks for memory errors: `-DHWMR_SANITIZE=ON`.

## Options

Upper and lower case in file names do not matter. Settings, best times and `logs/hwmr.log` go to the user's own folder, never to that of the game:
`%APPDATA%\hwmr-sdl` on Windows, `~/.local/share/hwmr-sdl` on Linux, `~/Library/Application Support/hwmr-sdl` on a Mac, or the one `user` names.
Alt+Enter changes between window and whole screen.

Options stand on the command line as `--name=value`, or as `name=value` in `hwmr.ini` in the user's folder:

| Option | Meaning |
|---|---|
| `data` | folder with `DATA` |
| `user` | folder for settings, best times and pictures |
| `music` | folder with the music |
| `window`, `size=960x720` | a window, and its size |
| `hardware` | begin with the hardware renderer, `hardware=0` with that of the original; otherwise as chosen in the menu |
| `vsync` | wait for the screen |
| `filter` | how the picture is enlarged: `nearest`, `sharp` or `linear` |
| `scale` | with the hardware renderer: pixels for one of the game, 0 = as many as fit |
| `aspect` | shape of the picture in a race: `16:9`, another ratio up to 2.4:1, or `auto` for that of the window. More is seen at the sides. The menu stays 4:3 |
| `perspective` | with the hardware renderer: exact corners. Textures do not bend, nothing is missing close to the camera, no gaps between surfaces |
| `smooth` | with the hardware renderer: as many pictures in a race as the screen can show, instead of 40 a second. The game itself still runs at its 40 steps, so driving and times stay the same |
| `renderer` | SDL's driver, for example `vulkan` or `opengl` |
| `sound-volume`, `music-volume` | in percent |
| `key1-gas`, `key1-brake`, `key1-left`, `key1-right`, `key1-push`, `key1-camera` | keys of the first player, see below; `key2-...` those of the second |
| `pad-gas`, `pad-brake`, `pad-push`, `pad-camera` | buttons of the gamepads |
| `rumble` | the gamepad shakes when the car hits something, lands or blows up |
| `rumble-strength` | in percent |
| `dead-zone` | percent of the way of a stick that does not count yet, 25 by default |
| `stick-steering`, `mouse-steering` | how strongly they steer, 100 percent by default, from 10 to 300 |
| `fixes` | repair bugs of the original, see below |
| `log` | say what happens |

The hardware renderer is chosen in the menu of the game, as "Direct3D" was.

Most of them can be changed in the game too: F1, or the Back button of a gamepad, opens a page with them over the menu, not during a race. It writes to
`hwmr.ini`. What stands on the command line is marked with `*`, because it counts again at the next start.

### Music

The original played the audio tracks of its CD. Copy them from the disc as `track02` to `track05` (`.wav` or `.ogg`) into `music` beside `DATA`
or in the user's folder. An `.iso` file does not contain them. Without them the game runs without music.

### Keys

| | First player | Second player |
|---|---|---|
| Gas, brake | up, down | T, G |
| Steer | left, right | F, H |
| Extra push | right Shift | left Shift |
| Camera | right Ctrl | left Ctrl |

F1 in the menu, then "Controls", changes them, the buttons of the gamepads, the dead zone and how strongly stick and mouse steer. In `hwmr.ini` a key has its English name by its place on a US
keyboard, for example `key1-gas=W` or `key1-push=Right Shift`; `Shift`, `Ctrl` and `Alt` mean either side, and nothing after the `=` means no key.
Esc always leaves the race. With one player the mouse drives too: left button gas, right brake, both together extra push, middle camera.

### Gamepads

With one player the first gamepad works beside the keyboard; for two, choose the devices in the menu. Left stick or cross: steer. South or right
trigger: gas. West or left trigger: brake. East or right shoulder: extra push. North or left shoulder: camera. Start: leave the race.

All but steering and Start can be changed. In `hwmr.ini` the buttons have the names of an Xbox gamepad by their place, so `A` is the lower one of the
four on every gamepad, and `|` stands between several: `pad-gas=A|RT`. Devices whose layout SDL does not know have `Button 1` and so on.

In the menu: cross or left stick to choose, south to confirm, east to go back, Back button for more options.

### Repairs

`fixes` changes only what does not touch the handling of the cars:

- reflections use the right normals
- holes in surfaces close to the camera are closed
- skid marks stay on the ground
- broken-off pieces do not hang in the air, and show the right part of the picture
- the player's car does not get slower or faster with every race
- the first puff of dust is free again in the next race
- surfaces that reach behind the camera, and things at the edge of the picture, are not left out
- the hardware renderer draws as with `perspective`, and so does not leave out large surfaces near the camera

`BUGS.md` lists what is known about the original.

## Test

`--script` plays keys from a file, with a clock that goes on by the same step in every frame. `--record=file` writes such a file while somebody
plays. `--headless` needs no screen. `--hash=file` writes a line for every frame, so that two builds can be compared:

    tests/run.py --data /path/to/game build/hwmr

All builds have to agree in every pixel. After a change that is meant to be seen, `--update` writes the new results.

## Source

The names of functions and files are those of the decompilation, and most of the code is the same. New are `port.cpp` (options, files, clock,
scripts), `ddraw.cpp`, `d3d.cpp`, `input.cpp`, `mixer.cpp`, `cd.cpp`, `music.cpp` (SDL instead of DirectX), `span.c` (was assembler) and `state.c`.

What to keep in mind when changing it:

- Structures of the files have fixed sizes and offsets, in `include/load.h`. Those with pointers are made from them.
- `u_long` has 32 bits everywhere. Primitives are linked by offsets, not addresses.
- Floating point numbers become integers only through `FTOI()`; processors differ in what they make of numbers out of range.
- Random numbers must not be asked for twice in one expression; the order differs between compilers.
- The options for the compiler in `CMakeLists.txt` are needed: signed `char`, overflow that wraps, no contracted floating point.
