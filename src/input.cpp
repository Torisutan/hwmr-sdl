/* Keyboard, mouse and joysticks with SDL. In the original this was DirectInput. */
#include <SDL3/SDL.h>
#include "input.h"
#include "options.h"
#include "replay.h"
#include "controls.h"
#include "dd.h"

#define KEY_DELAY 300       /* ms until a held key repeats */
#define KEY_REPEAT 50
#define MOUSE_SPEED 900

extern int (*mainFunc)(void);
int gameUpdate(void);

void portRecord(const char *word, const char *name, int a, int b);

/* The names of the keys, in the order of the DIK_ codes. */
// GLOBAL: HOTWHEELS 0x004601ec
char keyNames[256][20] = {
    "", "ESCAPE", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "MINUS", "EQUALS", "BACKSPACE", "TAB",
    "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "LEFT BRACKET", "RIGHT BRACKET", "RETURN",
    "LEFT CONTROL", "A", "S", "D", "F", "G", "H", "J", "K", "L", "SEMICOLON", "APOSTROPHE", "GRAVE",
    "LEFT SHIFT", "BACKSLASH", "Z", "X", "C", "V", "B", "N", "M", "COMMA", "PERIOD", "SLASH", "RIGHT SHIFT",
    "NUMPAD STAR", "LEFT ALT", "SPACE", "CAPS LOCK", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9",
    "F10", "NUM LOCK", "SCROLL", "NUMPAD 7", "NUMPAD 8", "NUMPAD 9", "NUMPAD MINUS", "NUMPAD 4", "NUMPAD 5",
    "NUMPAD 6", "NUMPAD PLUS", "NUMPAD 1", "NUMPAD 2", "NUMPAD 3", "NUMPAD 0", "NUMPAD PERIOD", "", "", "",
    "F11", "F12", "", "", "", "", "", "", "", "", "", "", "", "F13", "F14", "F15", "", "", "", "", "", "", "",
    "", "", "KANA", "", "", "", "", "", "", "", "", "CONVERT", "", "NO CONVERT", "", "YEN", "", "", "", "",
    "", "", "", "", "", "", "", "", "", "", "", "NUMPAD EQUALS", "", "", "CIRCUMFLEX", "AT", "COLON",
    "UNDERLINE", "KANJI", "STOP", "AX", "UNLABELED", "", "", "", "", "NUMPAD ENTER", "RIGHT CONTROL", "", "",
    "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "NUMPAD COMMA", "",
    "NUMPAD SLASH", "", "SYSRQ", "RIGHT ALT", "", "", "", "", "", "", "", "", "", "", "", "", "PAUSE", "",
    "HOME", "UP ARROW", "PAGE UP", "", "LEFT ARROW", "", "RIGHT ARROW", "", "END", "DOWN ARROW", "PAGE DOWN",
    "INSERT", "DELETE", "", "", "", "", "", "", "", "LEFT WIN", "RIGHT WIN", "APPS", "POWER", "SLEEP",
};
// GLOBAL: HOTWHEELS 0x0046a084
u_char keys[256];
// GLOBAL: HOTWHEELS 0x0046a184
u_char keysBefore[256];
// GLOBAL: HOTWHEELS 0x0046a348
short mouseX;
// GLOBAL: HOTWHEELS 0x0046a34a
short mouseY;
// GLOBAL: HOTWHEELS 0x0046a34c
MousePos mousePosBefore;
// GLOBAL: HOTWHEELS 0x0046a350
MousePos mouseMove;
// GLOBAL: HOTWHEELS 0x0046a354
int mouseLeft;
// GLOBAL: HOTWHEELS 0x0046a358
int mouseRight;
// GLOBAL: HOTWHEELS 0x0046a35c
int mouseLeftBefore;
// GLOBAL: HOTWHEELS 0x0046a360
int mouseRightBefore;
// GLOBAL: HOTWHEELS 0x0046a364
u_char keysPressed[256];    /* pressed in this frame, or repeated */
// GLOBAL: HOTWHEELS 0x0046ae90
Pad pads[PLAYERS];
// GLOBAL: HOTWHEELS 0x0046aeb0
uint32_t keyTimes[256];
// GLOBAL: HOTWHEELS 0x0046b2b4
bool keyFirst[256];         /* has not repeated yet */
// GLOBAL: HOTWHEELS 0x0046b3b8
int joystickCount;

/* A device that is connected. The game asks for them by number. */
struct InputDevice {
    SDL_JoystickID id;
    SDL_Gamepad *gamepad;       /* 0 = SDL does not know its layout */
    SDL_Joystick *joystick;
};

/* The devices as the events left them. What was pressed and let go between two frames still counts for one. */
static bool keyDown[256], keyTapped[256];
static bool driveDown[256], driveTapped[256];   /* the same without what gamepadKey does, for driving */
static bool drive[256];
static bool buttonDown[3], buttonTapped[3];
static bool releaseLeft, releaseRight;
static int moveX;
static SDL_JoystickID joysticks[JOYSTICKS];
static SDL_Gamepad *listened[JOYSTICKS];        /* open all the time, because only open ones send events */
static SDL_Joystick *listenedPlain[JOYSTICKS]; /* .. those without a known layout */
static InputDevice devices[PLAYERS];
static int capture;             /* CAPTURE_ */
static bool captureDone;
static int captureKey;
static Buttons captureButtons;

void captureStart(int what)
{
    capture = what;
    captureDone = false;
}

bool captured(int *key, Buttons *buttons)
{
    if (!captureDone)
        return false;
    *key = captureKey;
    *buttons = captureButtons;
    captureStart(CAPTURE_NONE);
    return true;
}

static void captureEnd(int what, int key, Uint32 gamepad, Uint32 joystick)
{
    if (capture != what || captureDone)
        return;
    captureDone = true;
    captureKey = key;
    captureButtons.gamepad = gamepad;
    captureButtons.joystick = joystick;
}

SDL_Gamepad *gamepadFirst(void)
{
    int i;

    for (i = 0; i < JOYSTICKS; i++)
        if (listened[i])
            return listened[i];
    return NULL;
}

/* DIK_ codes by the scan codes of SDL. */
static int keyCode(SDL_Scancode code)
{
    static const u_char letters[26] = {
        DIK_A, DIK_B, DIK_C, DIK_D, DIK_E, DIK_F, DIK_G, DIK_H, DIK_I, DIK_J, DIK_K, DIK_L, DIK_M, DIK_N, DIK_O, DIK_P, DIK_Q, DIK_R, DIK_S,
        DIK_T, DIK_U, DIK_V, DIK_W, DIK_X, DIK_Y, DIK_Z
    };
    static const struct {
        SDL_Scancode from;
        u_char to;
    } others[] = {
        {SDL_SCANCODE_RETURN, DIK_RETURN}, {SDL_SCANCODE_ESCAPE, DIK_ESCAPE}, {SDL_SCANCODE_BACKSPACE, DIK_BACK}, {SDL_SCANCODE_TAB, DIK_TAB},
        {SDL_SCANCODE_SPACE, DIK_SPACE}, {SDL_SCANCODE_MINUS, DIK_MINUS}, {SDL_SCANCODE_EQUALS, DIK_EQUALS},
        {SDL_SCANCODE_LEFTBRACKET, DIK_LBRACKET}, {SDL_SCANCODE_RIGHTBRACKET, DIK_RBRACKET}, {SDL_SCANCODE_BACKSLASH, DIK_BACKSLASH},
        {SDL_SCANCODE_NONUSHASH, DIK_BACKSLASH}, {SDL_SCANCODE_SEMICOLON, DIK_SEMICOLON}, {SDL_SCANCODE_APOSTROPHE, DIK_APOSTROPHE},
        {SDL_SCANCODE_GRAVE, DIK_GRAVE}, {SDL_SCANCODE_COMMA, DIK_COMMA}, {SDL_SCANCODE_PERIOD, DIK_PERIOD}, {SDL_SCANCODE_SLASH, DIK_SLASH},
        {SDL_SCANCODE_CAPSLOCK, DIK_CAPITAL}, {SDL_SCANCODE_F11, DIK_F11}, {SDL_SCANCODE_F12, DIK_F12}, {SDL_SCANCODE_PRINTSCREEN, DIK_SYSRQ},
        {SDL_SCANCODE_SCROLLLOCK, DIK_SCROLL}, {SDL_SCANCODE_PAUSE, DIK_PAUSE}, {SDL_SCANCODE_INSERT, DIK_INSERT}, {SDL_SCANCODE_HOME, DIK_HOME},
        {SDL_SCANCODE_PAGEUP, DIK_PRIOR}, {SDL_SCANCODE_DELETE, DIK_DELETE}, {SDL_SCANCODE_END, DIK_END}, {SDL_SCANCODE_PAGEDOWN, DIK_NEXT},
        {SDL_SCANCODE_RIGHT, DIK_RIGHT}, {SDL_SCANCODE_LEFT, DIK_LEFT}, {SDL_SCANCODE_DOWN, DIK_DOWN}, {SDL_SCANCODE_UP, DIK_UP},
        {SDL_SCANCODE_NUMLOCKCLEAR, DIK_NUMLOCK}, {SDL_SCANCODE_KP_DIVIDE, DIK_DIVIDE}, {SDL_SCANCODE_KP_MULTIPLY, DIK_MULTIPLY},
        {SDL_SCANCODE_KP_MINUS, DIK_SUBTRACT}, {SDL_SCANCODE_KP_PLUS, DIK_ADD}, {SDL_SCANCODE_KP_ENTER, DIK_NUMPADENTER},
        {SDL_SCANCODE_KP_1, DIK_NUMPAD1}, {SDL_SCANCODE_KP_2, DIK_NUMPAD2}, {SDL_SCANCODE_KP_3, DIK_NUMPAD3}, {SDL_SCANCODE_KP_4, DIK_NUMPAD4},
        {SDL_SCANCODE_KP_5, DIK_NUMPAD5}, {SDL_SCANCODE_KP_6, DIK_NUMPAD6}, {SDL_SCANCODE_KP_7, DIK_NUMPAD7}, {SDL_SCANCODE_KP_8, DIK_NUMPAD8},
        {SDL_SCANCODE_KP_9, DIK_NUMPAD9}, {SDL_SCANCODE_KP_0, DIK_NUMPAD0}, {SDL_SCANCODE_KP_PERIOD, DIK_DECIMAL},
        {SDL_SCANCODE_NONUSBACKSLASH, DIK_OEM_102}, {SDL_SCANCODE_APPLICATION, DIK_APPS}, {SDL_SCANCODE_LCTRL, DIK_LCONTROL},
        {SDL_SCANCODE_LSHIFT, DIK_LSHIFT}, {SDL_SCANCODE_LALT, DIK_LMENU}, {SDL_SCANCODE_LGUI, DIK_LWIN}, {SDL_SCANCODE_RCTRL, DIK_RCONTROL},
        {SDL_SCANCODE_RSHIFT, DIK_RSHIFT}, {SDL_SCANCODE_RALT, DIK_RMENU}, {SDL_SCANCODE_RGUI, DIK_RWIN}
    };
    size_t i;

    if (code >= SDL_SCANCODE_A && code <= SDL_SCANCODE_Z)
        return letters[code - SDL_SCANCODE_A];
    if (code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_0)
        return DIK_1 + (code - SDL_SCANCODE_1);
    if (code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_F10)
        return DIK_F1 + (code - SDL_SCANCODE_F1);
    for (i = 0; i < SDL_arraysize(others); i++)
        if (others[i].from == code)
            return others[i].to;
    return 0;
}

SDL_Scancode keyScancode(int key)
{
    int i;

    for (i = 1; i < SDL_SCANCODE_COUNT; i++)
        if (keyCode((SDL_Scancode)i) == key)
            return (SDL_Scancode)i;
    return SDL_SCANCODE_UNKNOWN;
}

static void keySet(int key, bool down)
{
    if (keyDown[key] != (down != 0))
        portRecord(down ? "down" : "up", keyNames[key], 0, 0);
    keyDown[key] = down != 0;
    if (down)
        keyTapped[key] = true;
}

void inputKey(int key, int down)
{
    keySet(key, down != 0);
    driveDown[key] = down != 0;
    if (down) {
        driveTapped[key] = true;
        captureEnd(CAPTURE_KEY, key, 0, 0);
    }
}

void inputMouse(int x, int y, int dx, int dy)
{
    portRecord("mouse", NULL, x, y);
    if (dx || dy)
        portRecord("move", NULL, dx, dy);
    mousePosBefore.x = mouseX;
    mousePosBefore.y = mouseY;
    mouseX = x;
    mouseY = y;
    mouseMove.x = mouseX - mousePosBefore.x;
    mouseMove.y = mouseY - mousePosBefore.y;
    moveX += dx;
}

void inputButton(int button, int down)
{
    if (button < 0 || button > 2)
        return;
    portRecord("button", NULL, button, down);
    buttonDown[button] = down != 0;
    if (down)
        buttonTapped[button] = true;
    if (button == 0) {
        if (down) {
            mouseLeftBefore = 0;
            mouseLeft = 1;
        } else if (mouseLeftBefore == 0 && mouseLeft == 1) {
            releaseLeft = true;         /* the game has not seen it yet */
        } else {
            mouseLeftBefore = 1;
            mouseLeft = 0;
        }
    }
    if (button == 1) {
        if (down) {
            mouseRightBefore = 0;
            mouseRight = 1;
        } else if (mouseRightBefore == 0 && mouseRight == 1) {
            releaseRight = true;
        } else {
            mouseRightBefore = 1;
            mouseRight = 0;
        }
    }
}

void inputRelease(void)
{
    int i;

    for (i = 0; i < 256; i++)
        if (keyDown[i] || driveDown[i])
            inputKey(i, false);
    for (i = 0; i < 3; i++)
        if (buttonDown[i])
            inputButton(i, false);
}

/* Gamepads in the menu, which only knows keys, and for leaving a race. Driving is in joystickRead. */
static void gamepadKey(int button, bool down)
{
    static const struct {
        int button;
        u_char key;
        bool race;              /* also while a race runs */
    } buttons[] = {
        {SDL_GAMEPAD_BUTTON_DPAD_UP, DIK_UP, false}, {SDL_GAMEPAD_BUTTON_DPAD_DOWN, DIK_DOWN, false},
        {SDL_GAMEPAD_BUTTON_DPAD_LEFT, DIK_LEFT, false}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, DIK_RIGHT, false},
        {SDL_GAMEPAD_BUTTON_SOUTH, DIK_RETURN, true}, {SDL_GAMEPAD_BUTTON_EAST, DIK_ESCAPE, false}, {SDL_GAMEPAD_BUTTON_START, DIK_ESCAPE, true},
        {SDL_GAMEPAD_BUTTON_BACK, DIK_F1, false}
    };
    static bool held[SDL_arraysize(buttons)];
    bool race = mainFunc == gameUpdate && !replayOn();
    size_t i;

    for (i = 0; i < SDL_arraysize(buttons); i++) {
        if (buttons[i].button != button || down == held[i] || down && race && !buttons[i].race)
            continue;
        held[i] = down;
        keySet(buttons[i].key, down);
    }
}

/* The left stick in the menu is like the cross. */
static void gamepadStick(int axis, int value)
{
    static int side[2];
    int now = value < -20000 ? -1 : value > 20000 ? 1 : abs(value) < 12000 ? 0 : side[axis];

    if (now == side[axis])
        return;
    if (side[axis])
        gamepadKey(axis ? side[axis] < 0 ? SDL_GAMEPAD_BUTTON_DPAD_UP : SDL_GAMEPAD_BUTTON_DPAD_DOWN :
                   side[axis] < 0 ? SDL_GAMEPAD_BUTTON_DPAD_LEFT : SDL_GAMEPAD_BUTTON_DPAD_RIGHT, false);
    side[axis] = now;
    if (now)
        gamepadKey(axis ? now < 0 ? SDL_GAMEPAD_BUTTON_DPAD_UP : SDL_GAMEPAD_BUTTON_DPAD_DOWN :
                   now < 0 ? SDL_GAMEPAD_BUTTON_DPAD_LEFT : SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true);
}

void inputEvent(const SDL_Event *event)
{
    SDL_Event e = *event;
    int key;

    switch (e.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        key = keyCode(e.key.scancode);
        if (key && !e.key.repeat)
            inputKey(key, e.key.down);
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if (dd.renderer)
            SDL_ConvertEventToRenderCoordinates(dd.renderer, &e);
        if (SDL_GetWindowRelativeMouseMode(dd.window))
            inputMouse(SDL_clamp(mouseX + (int)e.motion.xrel, 0, dd.width - 1), SDL_clamp(mouseY + (int)e.motion.yrel, 0, dd.height - 1),
                       (int)event->motion.xrel, (int)event->motion.yrel);
        else
            inputMouse((int)e.motion.x, (int)e.motion.y, (int)event->motion.xrel, (int)event->motion.yrel);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        inputButton(e.button.button == SDL_BUTTON_LEFT ? 0 : e.button.button == SDL_BUTTON_RIGHT ? 1 : e.button.button == SDL_BUTTON_MIDDLE ? 2 : -1,
                    e.button.down);
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        if (e.gbutton.down && buttonUsable(e.gbutton.button))
            captureEnd(CAPTURE_BUTTON, KEY_NONE, 1u << e.gbutton.button, 0);
        gamepadKey(e.gbutton.button, e.gbutton.down);
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY)
            gamepadStick(e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY, e.gaxis.value);
        else if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER && e.gaxis.value > 16000)
            captureEnd(CAPTURE_BUTTON, KEY_NONE, BUTTON_LEFT_TRIGGER, 0);
        else if (e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER && e.gaxis.value > 16000)
            captureEnd(CAPTURE_BUTTON, KEY_NONE, BUTTON_RIGHT_TRIGGER, 0);
        break;
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
        if (e.jbutton.button < 32 && !SDL_IsGamepad(e.jbutton.which))
            captureEnd(CAPTURE_BUTTON, KEY_NONE, 0, 1u << e.jbutton.button);
        break;
    case SDL_EVENT_JOYSTICK_ADDED:
    case SDL_EVENT_JOYSTICK_REMOVED:
        joysticksFind();
        break;
    }
}

/* Returns 0 on failure. */
// FUNCTION: HOTWHEELS 0x0041b6a0
int inputInit(void)
{
    int i;

    for (i = 0; i < PLAYERS; i++) {
        pads[i].state = PAD_CLOSED;
        pads[i].buttons = 0;
        pads[i].x = 0;
        pads[i].y = 0;
        pads[i].device = 0;
    }
    memset(keys, 0, sizeof(keys));
    memset(keysBefore, 0, sizeof(keysBefore));
    memset(keysPressed, 0, sizeof(keysPressed));
    mouseY = mousePosBefore.y = mouseMove.y = 0;
    mouseX = mousePosBefore.x = mouseMove.x = 0;
    mouseLeft = mouseLeftBefore = mouseRight = mouseRightBefore = 0;
    return 1;
}

/* List the joysticks. */
// FUNCTION: HOTWHEELS 0x0041b890
int joysticksFind(void)
{
    SDL_JoystickID *list;
    int count = 0;
    int i;

    joystickCount = 0;
    if (options.headless)
        return 1;
    for (i = 0; i < JOYSTICKS; i++) {
        SDL_CloseGamepad(listened[i]);
        listened[i] = NULL;
        SDL_CloseJoystick(listenedPlain[i]);
        listenedPlain[i] = NULL;
    }
    list = SDL_GetJoysticks(&count);
    for (i = 0; list && i < count && joystickCount < JOYSTICKS; i++) {
        if (SDL_IsGamepad(list[i]))
            listened[joystickCount] = SDL_OpenGamepad(list[i]);
        else
            listenedPlain[joystickCount] = SDL_OpenJoystick(list[i]);
        joysticks[joystickCount++] = list[i];
    }
    SDL_free(list);
    return 1;
}

/* Open a joystick for a player. Returns 0 on failure. */
// FUNCTION: HOTWHEELS 0x0041b930
int joystickOpen(int joystick, int pad)
{
    InputDevice *device = &devices[pad];

    joystickClose(pad);
    if (joystick >= joystickCount)
        return 0;
    device->id = joysticks[joystick];
    device->gamepad = SDL_IsGamepad(device->id) ? SDL_OpenGamepad(device->id) : NULL;
    device->joystick = device->gamepad ? SDL_GetGamepadJoystick(device->gamepad) : SDL_OpenJoystick(device->id);
    if (!device->joystick)
        return 0;
    pads[pad].device = device;
    pads[pad].state = PAD_OPEN;
    return 1;
}

// FUNCTION: HOTWHEELS 0x0041bb10
int joystickClose(int pad)
{
    if (pads[pad].device) {
        if (pads[pad].device->gamepad)
            SDL_CloseGamepad(pads[pad].device->gamepad);
        else
            SDL_CloseJoystick(pads[pad].device->joystick);
        pads[pad].device = 0;
        pads[pad].state = PAD_CLOSED;
    }
    return 1;
}

/* The main loop sets the mouse variables; this ends a frame. */
// FUNCTION: HOTWHEELS 0x0041bb50
void mouseNextFrame(void)
{
    mouseLeftBefore = mouseLeft;
    mouseRightBefore = mouseRight;
    mouseMove.x = 0;
    mouseMove.y = 0;
    if (releaseLeft)
        mouseLeft = 0;
    if (releaseRight)
        mouseRight = 0;
    releaseLeft = false;
    releaseRight = false;
}

void padRumble(int pad, int strength, int time)
{
    InputDevice *device = pads[pad].device;
    int size = SDL_clamp(strength, 0, 255) * 257 * options.rumbleStrength / 100;

    if (options.rumble && pads[pad].state == PAD_OPEN && device)
        SDL_RumbleJoystick(device->joystick, (Uint16)size, (Uint16)(size / 2), time);
}

void rumbleTry(void)
{
    SDL_Gamepad *gamepad = gamepadFirst();
    int size = 65535 * options.rumbleStrength / 100;

    if (options.rumble && gamepad)
        SDL_RumbleGamepad(gamepad, (Uint16)size, (Uint16)(size / 2), 250);
}

/* An axis outside of the dead zone, from 0 at its edge, as DirectInput gave it. */
static short axisValue(int value)
{
    int size = abs(value), zone = options.deadZone * 32768 / 100;

    if (size <= zone)
        return 0;
    size = SDL_min((size - zone) * 32767 / (32767 - zone), 32767);
    return value < 0 ? -size : size;
}

/* In the order of PlayerControls.keys. */
static const int actionPads[ACTIONS] = {PADRup, PADRdown, PADRleft, PADRright, PADLdown, PADLup};

static bool actionHeld(const InputDevice *device, int action)
{
    Uint32 wanted = device->gamepad ? padButtons[action].gamepad : padButtons[action].joystick;
    int i;

    if (!device->gamepad) {
        for (i = 0; i < 32; i++)
            if (wanted >> i & 1 && SDL_GetJoystickButton(device->joystick, i))
                return true;
        return false;
    }
    for (i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; i++)
        if (wanted >> i & 1 && SDL_GetGamepadButton(device->gamepad, (SDL_GamepadButton)i))
            return true;
    return wanted & BUTTON_LEFT_TRIGGER && SDL_GetGamepadAxis(device->gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 8000 ||
           wanted & BUTTON_RIGHT_TRIGGER && SDL_GetGamepadAxis(device->gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 8000;
}

static void joystickRead(Pad *pad)
{
    InputDevice *device = pad->device;
    int x, y;
    int i;

    if (device->gamepad) {
        SDL_Gamepad *g = device->gamepad;

        x = axisValue(SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX));
        x = SDL_clamp(x * options.stickSteering / 100, -32767, 32767);
        y = 0;                          /* triggers and buttons drive; the stick only steers */
        if (SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_DPAD_LEFT))
            x = -32767;
        if (SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_DPAD_RIGHT))
            x = 32767;
    } else {
        SDL_Joystick *j = device->joystick;

        x = SDL_clamp(axisValue(SDL_GetJoystickAxis(j, 0)) * options.stickSteering / 100, -32767, 32767);
        y = axisValue(SDL_GetJoystickAxis(j, 1));
    }
    if (x)
        pad->x = (short)x;
    if (y)
        pad->y = (short)y;
    for (i = 0; i < ACTIONS; i++)
        if (actionHeld(device, i))
            pad->buttons |= actionPads[i];
}

static bool keyDrives(int key)
{
    switch (key) {
    case KEY_NONE:
        return false;
    case KEY_SHIFT:
        return drive[DIK_LSHIFT] || drive[DIK_RSHIFT];
    case KEY_CTRL:
        return drive[DIK_LCONTROL] || drive[DIK_RCONTROL];
    case KEY_ALT:
        return drive[DIK_LMENU] || drive[DIK_RMENU];
    default:
        return drive[key];
    }
}

/* Read all devices and set the buttons of the pads. */
// FUNCTION: HOTWHEELS 0x0041bb80
int inputRead(void)
{
    uint32_t time;
    bool left, right, middle;
    int move;
    int i, j, keyboards = 0;

    memcpy(keysBefore, keys, sizeof(keys));
    for (i = 0; i < 256; i++) {
        keys[i] = keyDown[i] || keyTapped[i] ? 0x80 : 0;
        keyTapped[i] = false;
        drive[i] = driveDown[i] || driveTapped[i];
        driveTapped[i] = false;
    }
    time = portMillis();
    for (i = 0; i < 256; i++) {
        if (!keys[i])
            keysPressed[i] = 0;
        if (keys[i]) {
            if (!keysBefore[i]) {
                keysPressed[i] = 1;
                keyTimes[i] = time;
                keyFirst[i] = true;
            } else if (keyFirst[i] && time - keyTimes[i] > KEY_DELAY) {
                keyFirst[i] = false;
                keyTimes[i] = time;
                keysPressed[i] = 1;
            } else if (!keyFirst[i] && time - keyTimes[i] > KEY_REPEAT) {
                keyTimes[i] = time;
                keysPressed[i] = 1;
            } else {
                keysPressed[i] = 0;
            }
        }
    }

    for (i = 0; settings.raceTwoPlayers && i <= settings.raceTwoPlayers; i++)
        keyboards += settings.controls[i].device == CONTROL_KEYBOARD;
    for (i = 0; i < PLAYERS; i++) {
        if (i > settings.raceTwoPlayers)
            break;
        pads[i].buttons = 0;
        pads[i].x = 0;
        pads[i].y = 0;
        for (j = 0; j < ACTIONS; j++)
            if (keyDrives(settings.controls[i].keys[j]))
                pads[i].buttons |= actionPads[j];
        if (!settings.raceTwoPlayers || settings.controls[i].device == CONTROL_MOUSE) {
            move = SDL_clamp(moveX, -10000, 10000) * (MOUSE_SPEED * options.mouseSteering / 100);
            moveX = 0;
            pads[i].x = (short)SDL_clamp(move, -32768, 32767);
            left = buttonDown[0] || buttonTapped[0];
            right = buttonDown[1] || buttonTapped[1];
            middle = buttonDown[2] || buttonTapped[2];
            buttonTapped[0] = buttonTapped[1] = buttonTapped[2] = false;
            if (left && right)
                pads[i].buttons |= PADRup | PADLdown;
            if (left && !right)
                pads[i].buttons |= PADRup;
            if (!left && right)
                pads[i].buttons |= PADRdown;
            if (middle)
                pads[i].buttons |= PADLup;
        }
        if (pads[i].state == PAD_OPEN && pads[i].device)
            joystickRead(&pads[i]);
        if (pads[i].x < 0)
            pads[i].buttons |= PADRleft;
        if (pads[i].x > 0)
            pads[i].buttons |= PADRright;
        if (pads[i].y < 0)
            pads[i].buttons |= PADRup;
        if (pads[i].y > 0)
            pads[i].buttons |= PADRdown;
        /* two or more players on one keyboard need not hold the accelerator */
        if (keyboards > 1 && settings.controls[i].device == CONTROL_KEYBOARD)
            pads[i].buttons |= PADRup;
    }
    return 1;
}

// FUNCTION: HOTWHEELS 0x0041bfe0
int inputExit(void)
{
    int i;

    for (i = 0; i < PLAYERS; i++)
        joystickClose(i);
    for (i = 0; i < JOYSTICKS; i++) {
        SDL_CloseGamepad(listened[i]);
        listened[i] = NULL;
        SDL_CloseJoystick(listenedPlain[i]);
        listenedPlain[i] = NULL;
    }
    return 1;
}
