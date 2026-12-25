# Hot Wheels Micro Racers SDL

An SDL3 port of *Hot Wheels Micro Racers*, the PC game from January 2000. It's based on my decompilation,
[HWMR-decomp](https://github.com/Torisutan/HWMR-decomp), and runs natively on Windows, Linux and macOS.

You need your own copy of the game. There are no game files in this repo.

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

## What it does

By default it plays and looks like the original. These are all optional:

- widescreen and ultrawide (16:10, 16:9, 21:9 or whatever your window is)
- rendering at your screen's resolution, with anti-aliasing
- full view distance. The original cuts off far away scenery, so parts of the office are just black
- custom textures from PNG files, any size up to 16x the original
- higher frame rates. The original is locked to 40 fps; the physics still run at 40, so the driving is the same
- perspective-correct textures, so the ground no longer warps near the camera
- gamepad support, including menus and rumble
- copies the game files and music from your installed game, CD or disc image
- rebindable keys and buttons, dead zone and steering sensitivity
- replays that you can save and share
- a ghost of your best run
- 0 to 3 opponents in single races
- split screen for 3 and 4 players
- network play for 2 to 4 players, on a local network or over the internet
- fixes for some of the original's bugs

Press F1 in the menu to change them. And the old software renderer is still there.

See [CHANGELOG.md](CHANGELOG.md) for what changed between versions.

## Getting it running

1. Download a [release](https://github.com/Torisutan/hwmr-sdl/releases) for your system and run it.
2. It asks where your copy of the game is. Pick one of these:
   - the folder the game is installed in (the one with `HotWheels.exe` and `DATA`)
   - the CD
   - a disc image: `.cue` with `.bin`, `.ccd` with `.img`, or `.iso`

It copies the game files (17 MB) and the music to its own folder, so you don't need the CD or image after that. If your disc only has an installer
on it, install the game first and pick that folder. On Linux or a Mac you can do that with Wine.

You can also put the program in the game's folder, or run `hwmr --data=/path/to/game`. Then nothing is copied.

It's also set up for [RecompLauncher](https://recomplauncher.com): pick your game folder there and change the settings on the game's page.

I haven't been able to try the Mac version on a real Mac yet. If you do, please open an issue and tell me how it went.

### Music

The music is on the CD as audio tracks, so it isn't in the installed game or in an `.iso`. If you picked one of those, press F1 in the menu and go to
"Import music" to add it from the CD or from a `.cue` or `.ccd` image. It's saved as `.wav`, about 10 MB per minute. On a Mac, copying music straight
from the CD doesn't work, so use an image there.

If you already have the tracks as files, name them `track02` to `track05` (`.ogg` or `.wav`) and import that folder, or put them in a folder called
`music` next to `DATA`. Without them you just get no music.

Copying music straight from a CD drive is new and only tested on Linux with a simulated drive. If it doesn't work with yours, please open an issue.

## Controls

| | Player 1 | Player 2 | Gamepad |
|---|---|---|---|
| Gas | Up | T | A or right trigger |
| Brake | Down | G | X or left trigger |
| Steer | Left, Right | F, H | left stick or D-pad |
| Extra push | Right Shift | Left Shift | B or right shoulder |
| Camera | Right Ctrl | Left Ctrl | Y or left shoulder |
| Quit the race | Esc | Esc | Start |

The gamepad buttons are Xbox names; on other pads it's the button in the same position. In single player the first gamepad works alongside the
keyboard, and so does the mouse (left button gas, right brake, both for the extra push, middle for the camera). For two players, pick who uses what
in the options menu.

For 3 or 4 players, press F1, go to "Split screen" and set how many you are. Then start a two player game from the menu as usual. All players
pick their cars there. Players 3 and 4 can also take locked ones, because at the start only two are unlocked. Player 3 has the numpad (8, 5, 4, 6,
0 to push, period for the camera) and player 4 has I, K, J, L, U and O, or they can use gamepads. Gamepads go to the players who chose one, in order.
Many keyboards can't handle that many keys at once, so use gamepads if you can.

To rebind things, press F1 in the menu (Back on a gamepad) and go to Controls. Steering and Start on the gamepad are fixed.

## Network play

Pick the computer in the main menu. One player hosts, up to three others join, and everyone has the whole screen to themselves. The host picks the
track and starts the race. Championship, single race and pursuit all work.

- On the same network, hosted games show up in the list by themselves.
- Over the internet, the host has to forward UDP port 27515 in their router and give the others their public IP address. They pick "Join by address".
  With a VPN like Tailscale you don't need to forward anything, just use the VPN address.

Everyone needs the same version and the same game files, and a different car. If someone leaves in the middle of a race, the computer drives their
car. If the host closes the game, it's over for everyone.

The further apart you are, the later your car reacts: about 50 ms on a local network, and roughly the ping plus 50 ms over the internet. Network play is
new and I've only tested it on one computer with simulated delay and packet loss, so please open an issue if something goes wrong.

## Replays and ghost

The game remembers your last five races until you quit. To watch one, press F1 in the menu and go to Replays. S saves it to the `replays` folder,
so it's still there next time. The files are small (about 10 KB), and you can put replays from other people in that folder too.

| | Keyboard | Gamepad |
|---|---|---|
| Follow another car (single player) | Left, Right | D-pad |
| Fast forward | hold Up | hold D-pad up |
| Pause | Space | A |
| Quit | Esc | B |

A replay only stores what you pressed and runs the race again, so it needs the same game files. If `ai.dat` or `physics.dat` are different, it goes
wrong and the list tells you. You can change all graphics settings and it still works. Races where you used the `keys` cheat aren't recorded.

With Ghost on, your best run on each track and difficulty drives along as a see-through car. You can't crash into it. It works in the championship and
in single races, and is only saved while the setting is on. To start over, delete the file from the `ghosts` folder. If you want to practise alone,
set Opponents to None.

## Settings

Settings from the F1 page are saved to `hwmr.ini`. You can edit that file yourself (`name=value`) or pass the same settings on the command line
(`--name=value`). The command line wins, and those settings get a `*` on the F1 page.

`hwmr.ini`, your saves, replays and the log are in:

- Windows: `%APPDATA%\hwmr-sdl`
- Linux: `~/.local/share/hwmr-sdl`
- macOS: `~/Library/Application Support/hwmr-sdl`

The game folder itself is never written to. Alt+Enter toggles fullscreen.

| Setting | |
|---|---|
| `data` | folder that contains `DATA`, or a disc image. The files are copied from the image the first time |
| `user` | where to keep settings and saves instead of the folders above |
| `music` | folder with the music, or a `.cue` or `.ccd` image to play it from |
| `window` | run in a window. `size=960x720` sets its size |
| `hardware` | 1 for the hardware renderer, 0 for the software one. If not set, the game's own "3D hardware" option decides |
| `aspect` | aspect ratio in races: `16:9`, any other ratio up to 2.4:1, or `auto` to follow the window. Menus stay 4:3 |
| `view-distance` | `full` draws all scenery no matter how far away it is. `normal` is what the original does |
| `vsync` | V-sync |
| `filter` | how the software renderer's picture is scaled up: `linear`, `sharp` or `nearest` |
| `sound-volume`, `music-volume` | 0 to 100 |
| `key1-gas`, `key1-brake`, `key1-left`, `key1-right`, `key1-push`, `key1-camera` | keys for player 1. The others are `key2-...` to `key4-...` |
| `pad-gas`, `pad-brake`, `pad-push`, `pad-camera` | gamepad buttons |
| `dead-zone` | stick dead zone in percent, default 25 |
| `stick-steering`, `mouse-steering` | steering sensitivity in percent, 10 to 300 |
| `rumble`, `rumble-strength` | rumble on or off, and how strong (0 to 100) |
| `fixes` | bug fixes, see below |
| `opponents` | opponents in single races, 0 to 3. There are never more than 4 cars |
| `players` | players in split screen, 2 to 4 |
| `player3`, `player4` | `gamepad` (default) or `keyboard` |
| `car3`, `car4` | cars of players 3 and 4, set by the menu: `deora`, `track-t`, `hauler`, `semifast`, `tail-dragger`, `turbo-flame` or `whatta-drag` |
| `name` | your name in network games |
| `port` | UDP port for network games, default 27515. It has to be the same for everyone |
| `host` | 1 opens a network game on start. With 2 to 4 the first race starts as soon as that many players are there |
| `join` | join the network game at this address on start |
| `network` | 0 removes the network entry from the main menu |
| `ghost` | 1 shows your best run as a ghost |
| `replay` | play this replay file on start |
| `renderer` | force an SDL render driver, e.g. `vulkan` or `opengl` |
| `log` | more log output |

These need the hardware renderer:

| Setting | |
|---|---|
| `scale` | render at N times the game's resolution. 0 (default) matches your screen |
| `antialias` | 2 or 4. Renders at 2 or 4 times the size in each direction and scales down. Drops to 2 if 4 would take too much memory, which it does at 4K |
| `perspective` | perspective-correct textures. Also closes the gaps between polygons and near the camera |
| `smooth` | draw as many frames as your screen can show |
| `textures` | 0 turns custom textures off, see below |

Keys are named by their position on a US keyboard, for example `key1-gas=W` or `key1-push=Right Shift`. Plain `Shift`, `Ctrl` or `Alt` means either one.
Leave it empty for no key. Buttons are `A`, `B`, `X`, `Y`, `LB`, `RT` and so on, and you can give more than one: `pad-gas=A|RT`. Controllers that SDL
doesn't recognise use `Button 1`, `Button 2`, ...

### Custom textures

1. Press F1 in the menu and pick "Export textures", or run `hwmr --export-textures`. This saves the original textures to `textures-original`, in the
   same folder as `hwmr.ini`.
2. Copy the ones you want to change to `textures` (next to it) and edit them. They can be larger than the original, e.g. 1024x1024 instead of 256x256.
   Going to 4096x4096 makes loading slow and needs several GB of video memory if you do it for everything.
3. Start a race. Changes show up from the next race, you don't have to restart.

The 8 characters at the end of the name, like `1a2b3c4d`, tell the game which texture it is, so keep those. The rest of the name doesn't matter
(`desk-1a2b3c4d_4x.png` works), and you can sort the files into subfolders.

- This only works with the hardware renderer.
- The cars have separate textures for each world, because the original uses different colours there. `slumber` is the playroom and `wave` the beach.
- Transparent parts are kept if your program saves the PNG without transparency.
- Menus and loading screens can't be changed yet.
- If a texture doesn't show up, look in `logs/hwmr.log`.

### Bug fixes

`fixes=1` turns these on. None of them change how the cars drive, except that yours no longer gets slightly faster or slower with every race.

- wrong normals on reflections
- holes in surfaces close to the camera, and polygons missing behind it or at the screen edge
- skid marks floating above the ground
- broken-off car parts hanging in the air, or with the wrong texture
- the first dust puff staying in use after a race
- black line at the right and bottom of the screen (hardware renderer)

With the hardware renderer it also turns on `perspective`. [BUGS.md](BUGS.md) has all the bugs I found in the original.

## Building

You need CMake 3.16 or newer, a C/C++ compiler (GCC, Clang or MSVC) and SDL3. libvorbisfile is optional and only used for `.ogg` music.

    cmake -S . -B build
    cmake --build build

Custom textures need SDL 3.4 or newer.

No SDL3 installed? Add `-DHWMR_FETCH_SDL=ON` and CMake downloads and builds it. For a 32-bit build on 64-bit Linux use
`-DCMAKE_TOOLCHAIN_FILE=cmake/linux32.cmake`, and `-DHWMR_SANITIZE=ON` turns on the sanitizers. `-DHWMR_STRICT=ON` turns on strict warnings and makes them errors.

Release files are made by `packaging/pack.sh`. Pushing a tag like `v1.2.3` builds them for every system and publishes them with that version's
section from `CHANGELOG.md`.

## Testing

    tests/run.py --data /path/to/game build/hwmr

This plays recorded races without a window and compares every frame with the expected result. Every build has to match to the pixel. If you changed
something on purpose, `--update` saves the new results. A scenario can have a `.args` file with more options.

`tests/replay.py` takes the same arguments. It saves a replay of each race, plays it and compares the cars in every step.

To record your own, play with `--record=file` and replay it with `--script=file`. `--headless` runs without a window and `--hash=file` writes one line
per frame.

## Source

Most of the code is the decompilation, with the same function and file names. `port.cpp`, `page.cpp`, `controls.cpp`, `smooth.cpp`, `ddraw.cpp`,
`d3d.cpp`, `input.cpp`, `mixer.cpp`, `cd.cpp`, `music.cpp`, `disc.cpp`, `setup.cpp`,
`replace.cpp`, `replay.cpp` and `ghost.cpp` are new or rewritten for SDL, `span.c` replaces the original's assembler, and `state.c` is for the tests.

A few things that will bite you if you change it:

- Structs that are read from files have fixed sizes and offsets (`include/load.h`). The ones with pointers are built from them after loading.
- `u_long` is always 32 bits. Primitives are linked by offset, not by address.
- Only convert floats to integers with `FTOI()`. CPUs disagree about out-of-range values.
- Never call the random number function twice in one expression. Compilers disagree about the order.
- Keep the compiler flags in `CMakeLists.txt`: signed `char`, wrapping overflow, no contracted floating point.
