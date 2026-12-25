# Changelog

## 0.6.0 (unreleased)

- Network play for 2 to 4 players: pick the computer in the main menu. Games on your network show up in a list, over the internet you join by address
- Split screen for 3 and 4 players (F1, then Split screen), in all game modes. Everyone picks their car in the two player menu
- Fixed replays of two player pursuits going wrong after player 1 was knocked out
- Fixed a read past the end of a table at top speed
- Fixed crashes with a damaged or cut off `settings.dat`
- Fixed weak rumble in very hard crashes

## 0.5.0 (2026-12-25)

- Replays: watch your last five races again and save the ones you want to keep (F1, then Replays). You can pause, fast forward and follow the other
  cars
- Ghost: race against your best run on each track
- Fewer opponents in single races, or none at all
- If the game files are missing, the game now asks for them. Pick the installed game, the CD or a disc image and it copies what it needs
- Music can be copied from the CD or from a `.cue` or `.ccd` image, on the first start or later with F1, then Import music
- `--data` and `--music` also take disc images
- If a game file is missing, the message says which one
- Fixed settings and saves not working on Windows if your user name has letters like ü or é in it

## 0.4.0 (2026-12-24)

- Anti-aliasing for the hardware renderer (2x and 4x)
- Custom textures: export the originals as PNG, edit or upscale them, and put them in the `textures` folder
- View distance setting. Full shows walls and shelves in the office that used to be black
- Races now render at exactly your screen's resolution. Before, 1080p and 4K could look blurry because the picture was scaled up
- The picture adjusts when you resize the window or go fullscreen during a race
- Fixed thin black bars at the sides in widescreen
- Fixed jagged steps along some edges at high resolutions with perspective correction on
- With bug fixes on, the black line at the right and bottom of the screen is gone
- Clearer names for the settings, and a rewritten README

## 0.3.0 (2026-12-24)

- Keys and gamepad buttons can be changed, in the game (F1, then Controls) or in RecompLauncher
- New settings for dead zone, stick and mouse sensitivity, and rumble strength
- Button names match your gamepad (Xbox, PlayStation or Switch)
- Controllers that SDL doesn't recognise can be set up too

## 0.2.0 (2026-12-24)

- Settings page in the game: press F1 in the menu, or Back on a gamepad
- Smooth motion now includes tyre trails, dust, debris, skid marks and shock waves
- Fixed RecompLauncher not finding the program in the Linux builds

## 0.1.0 (2026-12-24)

First release.

- Runs on Windows, Linux and macOS, including 64-bit and ARM
- Hardware renderer at your screen's resolution, plus the original software renderer
- Widescreen, perspective correction, higher frame rates and bug fixes, all optional
- Gamepad support with rumble
- Music from `.ogg` or `.wav` files
- RecompLauncher support
- Fixed the player's back wheels disappearing at the bottom of the screen
