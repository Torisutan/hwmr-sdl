/* Which keys and buttons drive: the options "key1-..." to "key4-..." and "pad-...". Of the port, not of the original, whose keys were fixed. */
#ifndef CONTROLS_H
#define CONTROLS_H

#include <SDL3/SDL.h>
#include <string>
#include "settings.h"

#define ACTIONS 6
#define ACTION_LEFT 2           /* these two are always on the stick and the cross of a gamepad */
#define ACTION_RIGHT 3

#define KEY_NONE -1
#define KEY_SHIFT 256           /* either one of two; RecompLauncher does not tell them apart. Below are the DIK_ codes. */
#define KEY_CTRL 257
#define KEY_ALT 258

/* One bit for each button. */
typedef struct {
    Uint32 gamepad;             /* 1 << SDL_GAMEPAD_BUTTON_..., and the triggers: */
#define BUTTON_LEFT_TRIGGER (1u << 30)
#define BUTTON_RIGHT_TRIGGER (1u << 31)
    Uint32 joystick;            /* of a device whose layout SDL does not know */
} Buttons;

extern const char *const actionNames[ACTIONS];          /* in the order of PlayerControls.keys */
extern Buttons padButtons[ACTIONS];

bool isControl(const char *name);                       /* one of these options */
bool controlSet(const char *name, const char *text);    /* false if there is no such key or button */
std::string controlGet(const char *name);
void controlsApply(void);                               /* after optionsDefault: what the options say */
void controlsReset(void);
std::string controlName(int column, int action);        /* column: keys of a player, or: */
#define CONTROL_PAD PLAYERS
void keyAssign(int player, int action, int key);        /* another action with this key gets the old one */
void buttonAssign(int action, Buttons pressed);         /* also with none */
std::string keyText(int key);                           /* for the player, as it is written on the keyboard */
std::string buttonText(int action);                     /* .. and on the gamepad */
std::string gamepadText(SDL_GamepadButton button);

/* What input.cpp sees while the page waits for a key or button. */
#define CAPTURE_NONE 0
#define CAPTURE_KEY 1
#define CAPTURE_BUTTON 2
void captureStart(int what);
bool captured(int *key, Buttons *buttons);              /* ends it */
SDL_Gamepad *gamepadFirst(void);                        /* NULL = none */
void rumbleTry(void);                                   /* so that the player feels the strength */
SDL_Scancode keyScancode(int key);
bool buttonUsable(int button);                          /* the others belong to the menu and to steering */

#endif
