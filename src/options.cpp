/* The settings and their file. All names are inferred, that of the file too. */
#include "stream.h"
#include <string.h>
#include "dd.h"
#include "pictures.h"
extern "C" {
#include "car.h"
#include "object.h"
#include "camera.h"
#include "texture.h"
}
#include "sound.h"
#include "race.h"
#include "input.h"
#include "menu.h"

// GLOBAL: HOTWHEELS 0x004720a8
Settings settings;

// FUNCTION: HOTWHEELS 0x00426a80
void optionsDefault()
{
    int i;

    for (i = 0; i < JOYSTICKS; i++) {
        settings.joystickSettings[i].buttons[0] = 0;
        settings.joystickSettings[i].buttons[2] = 1;
        settings.joystickSettings[i].buttons[3] = 2;
        settings.joystickSettings[i].buttons[1] = 3;
        settings.joystickSettings[i].used = 0;
    }
    settings.direct3d = 0;
    settings.screenSize = 0;
    settings.gameLevel = 0;
    settings.twoPlayers = 0;
    settings.gameMode = 0;
    settings.world = 0;
    settings.controls[0].unk80 = 0;
    settings.controls[0].kind = kindOrder[0];
    settings.controls[0].device = CONTROL_KEYBOARD;
    settings.controls[0].keys[0] = DIK_UP;
    settings.controls[0].keys[1] = DIK_DOWN;
    settings.controls[0].keys[2] = DIK_LEFT;
    settings.controls[0].keys[3] = DIK_RIGHT;
    settings.controls[0].keys[4] = DIK_RSHIFT;
    settings.controls[0].keys[5] = DIK_RCONTROL;
    settings.controls[1].unk80 = 0;
    settings.controls[1].kind = kindOrder[1];
    settings.controls[1].device = CONTROL_KEYBOARD;
    settings.controls[1].keys[0] = DIK_T;
    settings.controls[1].keys[1] = DIK_G;
    settings.controls[1].keys[2] = DIK_F;
    settings.controls[1].keys[3] = DIK_H;
    settings.controls[1].keys[4] = DIK_LSHIFT;
    settings.controls[1].keys[5] = DIK_LCONTROL;
    for (i = MENU_PLAYERS; i < PLAYERS; i++) {
        static const int keys[PLAYERS - MENU_PLAYERS][6] = {
            {DIK_NUMPAD8, DIK_NUMPAD5, DIK_NUMPAD4, DIK_NUMPAD6, DIK_NUMPAD0, DIK_DECIMAL}, {DIK_I, DIK_K, DIK_J, DIK_L, DIK_U, DIK_O}
        };

        memcpy(settings.controls[i].keys, keys[i - MENU_PLAYERS], sizeof(settings.controls[i].keys));
    }
    settings.levelsOpen = 0;
    for (i = 0; i < KINDS; i++)
        settings.kindsUnlocked[i] = 0;
    settings.kindsUnlocked[1] = 1;
    settings.kindsUnlocked[3] = 1;
}

/* 0 = it was unlocked already. */
// FUNCTION: HOTWHEELS 0x00426bb0
int prizeUnlock(short n)
{
    if (settings.kindsUnlocked[n] == 1)
        return 0;
    settings.kindsUnlocked[n] = 1;
    return 1;
}

// FUNCTION: HOTWHEELS 0x00426bd0
int prizeLocked(short n)
{
    return settings.kindsUnlocked[n] != 1;
}

// FUNCTION: HOTWHEELS 0x00426bf0
void optionsLoad()
{
    std::ifstream file;
    int i, unlocked = 0;

    streamOpen(file, "data\\menu\\settings.dat");
    if (file) {
        file >> settings.direct3d;
        file >> settings.screenSize;
        file >> settings.gameLevel;
        file >> settings.twoPlayers;
        file >> settings.gameMode;
        file >> settings.world;
        for (i = 0; i < MENU_PLAYERS; i++) {
            file >> settings.controls[i].kind;
            file >> settings.controls[i].device;
        }
        for (i = 0; i < KINDS; i++)
            file >> settings.kindsUnlocked[i];
        file >> settings.levelsOpen;
        for (i = 0; i < KINDS; i++)
            unlocked += settings.kindsUnlocked[i] == 1;
        if (!file || unlocked < 2)      /* cut off or damaged; the menu would never find a car */
            optionsDefault();
        settings.direct3d = settings.direct3d != 0;
        settings.screenSize = SDL_clamp(settings.screenSize, 0, 2);
        settings.gameLevel = SDL_clamp(settings.gameLevel, 0, 2);
        settings.twoPlayers = SDL_clamp(settings.twoPlayers, 0, 1);
        settings.gameMode = SDL_clamp(settings.gameMode, 0, 2);
        settings.world = SDL_clamp(settings.world, 0, 2);
        settings.levelsOpen = SDL_clamp(settings.levelsOpen, 0, 2);
        for (i = 0; i < MENU_PLAYERS; i++)
            if (settings.controls[i].kind < 0 || settings.controls[i].kind >= KINDS)
                settings.controls[i].kind = kindOrder[i];
    }
    for (i = 0; i < MENU_PLAYERS; i++) {
        if (settings.controls[i].device < 0 || settings.controls[i].device > joystickCount + 1)
            settings.controls[i].device = CONTROL_KEYBOARD;
    }
    for (i = 0; i < JOYSTICKS; i++)
        settings.joystickSettings[i].used = 0;
    for (i = 0; i < MENU_PLAYERS; i++) {
        if (settings.controls[i].device)
            settings.joystickSettings[settings.controls[i].device - 1].used = 1;
    }
}

// FUNCTION: HOTWHEELS 0x00426d60
void optionsSave()
{
    std::ofstream file;
    int i;

    streamOpen(file, "data\\menu\\settings.dat");
    file << settings.direct3d << "\n";
    file << settings.screenSize << "\n";
    file << settings.gameLevel << "\n";
    file << settings.twoPlayers << "\n";
    file << settings.gameMode << "\n";
    file << settings.world << "\n";
    for (i = 0; i < MENU_PLAYERS; i++) {
        file << settings.controls[i].kind << "\n";
        file << settings.controls[i].device << "\n";
    }
    for (i = 0; i < KINDS; i++)
        file << settings.kindsUnlocked[i] << "\n";
    file << settings.levelsOpen;
}
