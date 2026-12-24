# Changes

## 0.3.0 (2026-12-24)

- The keys of both players and the buttons of the gamepads can be changed: F1 in the menu, then "Controls". RecompLauncher can change them too.
- New settings for the controls: dead zone of the stick, how strongly stick and mouse steer, and strength of the rumble.
- The page shows the buttons as they are written on the connected gamepad: Xbox, PlayStation or Nintendo Switch.
- Gamepads whose layout SDL does not know can be set up too.
- Without changes, the controls are the same as before.

## 0.2.0 (2026-12-24)

- A page with the options in the game: F1 in the menu, or the Back button of a gamepad. No need to write `hwmr.ini` by hand.
- Smooth motion also covers trails, dust, flying pieces, skid marks and shock waves.
- RecompLauncher finds the program in the Linux files.

## 0.1.0 (2026-12-24)

The first release.

- The game runs on Windows, Linux and Mac, on 64-bit and ARM processors too, with SDL3 instead of DirectX. It plays as the original did.
- Hardware renderer with all colours and in the resolution of the screen, and the original's software renderer.
- Options for wide pictures, exact surfaces, smooth motion above 40 pictures a second, and repairs of bugs of the original.
- Gamepads in races and in the menu, with rumble.
- Music from `.ogg` or `.wav` files.
- Support for RecompLauncher.
- The back wheels of the player's car no longer vanish at the lower edge of the picture.
