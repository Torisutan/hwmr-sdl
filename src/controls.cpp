/* Which keys and buttons drive. The names in hwmr.ini are those of RecompLauncher, so that its page can change them too. */
#include <SDL3/SDL.h>
#include <string>
#include <string.h>
#include "input.h"
#include "controls.h"
#include "port.h"

extern char keyNames[256][20];

#define KEY_GAME -2             /* no option: the key of the original */
#define BIT(button) (1u << SDL_GAMEPAD_BUTTON_##button)

const char *const actionNames[ACTIONS] = {"gas", "brake", "left", "right", "push", "camera"};

static const Buttons buttonsDefault[ACTIONS] = {
    {BIT(SOUTH) | BUTTON_RIGHT_TRIGGER, 1 << 0}, {BIT(WEST) | BUTTON_LEFT_TRIGGER, 1 << 1}, {0, 0}, {0, 0},
    {BIT(EAST) | BIT(RIGHT_SHOULDER), 1 << 2}, {BIT(NORTH) | BIT(LEFT_SHOULDER), 1 << 3}
};
Buttons padButtons[ACTIONS] = {
    {BIT(SOUTH) | BUTTON_RIGHT_TRIGGER, 1 << 0}, {BIT(WEST) | BUTTON_LEFT_TRIGGER, 1 << 1}, {0, 0}, {0, 0},
    {BIT(EAST) | BIT(RIGHT_SHOULDER), 1 << 2}, {BIT(NORTH) | BIT(LEFT_SHOULDER), 1 << 3}
};
#define KEYS_GAME {KEY_GAME, KEY_GAME, KEY_GAME, KEY_GAME, KEY_GAME, KEY_GAME}
static int keysGiven[PLAYERS][ACTIONS] = {KEYS_GAME, KEYS_GAME, KEYS_GAME, KEYS_GAME};
static int keysDefault[PLAYERS][ACTIONS];

/* The first name of a code is written, all are read; keyNames has the rest. */
static const struct {
    int key;
    const char *name;
} keyWords[] = {
    {DIK_UP, "Up"}, {DIK_DOWN, "Down"}, {DIK_LEFT, "Left"}, {DIK_RIGHT, "Right"}, {DIK_RETURN, "Return"}, {DIK_RETURN, "Enter"},
    {DIK_LSHIFT, "Left Shift"}, {DIK_RSHIFT, "Right Shift"}, {DIK_LCONTROL, "Left Ctrl"}, {DIK_RCONTROL, "Right Ctrl"},
    {DIK_LMENU, "Left Alt"}, {DIK_RMENU, "Right Alt"}, {KEY_SHIFT, "Shift"}, {KEY_CTRL, "Ctrl"}, {KEY_CTRL, "Control"}, {KEY_ALT, "Alt"},
    {DIK_OEM_102, "IntlBackslash"}, {DIK_MULTIPLY, "NumpadMultiply"}, {DIK_ADD, "NumpadAdd"}, {DIK_SUBTRACT, "NumpadSubtract"},
    {DIK_DIVIDE, "NumpadDivide"}, {DIK_DECIMAL, "NumpadDecimal"}, {DIK_EQUALS, "Equal"}, {DIK_APOSTROPHE, "Quote"}, {DIK_GRAVE, "Backquote"},
    {DIK_LBRACKET, "BracketLeft"}, {DIK_RBRACKET, "BracketRight"}, {DIK_SCROLL, "ScrollLock"}, {DIK_SYSRQ, "PrintScreen"},
    {DIK_APPS, "ContextMenu"}, {DIK_DELETE, "Del"}, {DIK_INSERT, "Ins"}, {DIK_PRIOR, "PgUp"}, {DIK_NEXT, "PgDn"}
};

/* The names of Xbox gamepads, but for the place: A is the lower one of the four, whatever is written on it. */
static const struct {
    Uint32 bit;
    const char *name, *other, *place;           /* place: for a gamepad of an unknown kind */
    const char *xbox, *playstation, *nintendo;
} buttonWords[] = {
    {BIT(SOUTH), "A", "Cross", "South", "A", "Cross", "B"},
    {BIT(EAST), "B", "Circle", "East", "B", "Circle", "A"},
    {BIT(WEST), "X", "Square", "West", "X", "Square", "Y"},
    {BIT(NORTH), "Y", "Triangle", "North", "Y", "Triangle", "X"},
    {BUTTON_RIGHT_TRIGGER, "RT", "R2", "RT", "RT", "R2", "ZR"},
    {BUTTON_LEFT_TRIGGER, "LT", "L2", "LT", "LT", "L2", "ZL"},
    {BIT(RIGHT_SHOULDER), "RB", "R1", "RB", "RB", "R1", "R"},
    {BIT(LEFT_SHOULDER), "LB", "L1", "LB", "LB", "L1", "L"},
    {BIT(LEFT_STICK), "LS", "L3", "L stick", "LS", "L3", "L stick"},
    {BIT(RIGHT_STICK), "RS", "R3", "R stick", "RS", "R3", "R stick"},
    {BIT(DPAD_UP), "D-Pad Up", "", "D-pad up", "D-pad up", "Up", "Up"},
    {BIT(DPAD_DOWN), "D-Pad Down", "", "D-pad down", "D-pad down", "Down", "Down"},
    {BIT(TOUCHPAD), "Touchpad", "", "Touchpad", "Touchpad", "Touchpad", "Touchpad"},
    {BIT(MISC1), "Misc 1", "", "Misc 1", "Share", "Microphone", "Capture"},
    {BIT(RIGHT_PADDLE1), "Paddle 1", "", "Paddle 1", "Paddle 1", "Paddle 1", "Paddle 1"},
    {BIT(RIGHT_PADDLE2), "Paddle 2", "", "Paddle 2", "Paddle 2", "Paddle 2", "Paddle 2"},
    {BIT(LEFT_PADDLE1), "Paddle 3", "", "Paddle 3", "Paddle 3", "Paddle 3", "Paddle 3"},
    {BIT(LEFT_PADDLE2), "Paddle 4", "", "Paddle 4", "Paddle 4", "Paddle 4", "Paddle 4"}
};

bool buttonUsable(int button)
{
    for (const auto &word : buttonWords)
        if (word.bit == 1u << button)
            return true;
    return false;
}

/* Small letters without spaces and lines: "Page Up", "PAGE_UP" and "PageUp" are the same. */
static std::string plain(const std::string &name)
{
    std::string all;

    for (char c : name)
        if (!strchr(" \t_-\"'", c))
            all += (char)SDL_tolower((unsigned char)c);
    return all;
}

static int keyFind(const std::string &name)
{
    std::string word = plain(name);
    int i;

    for (const auto &known : keyWords)
        if (plain(known.name) == word)
            return known.key;
    for (i = 1; i < 256; i++)
        if (i != DIK_ESCAPE && keyNames[i][0] && plain(keyNames[i]) == word)
            return i;
    return KEY_NONE;
}

/* As in hwmr.ini. */
static std::string keyWord(int key)
{
    std::string name;
    bool first = true;

    if (key < 0)
        return "";
    for (const auto &known : keyWords)
        if (known.key == key && (key >= 256 || key == DIK_OEM_102 || !keyNames[key][0] || strchr(known.name, ' ') || key == DIK_RETURN ||
            key == DIK_UP || key == DIK_DOWN || key == DIK_LEFT || key == DIK_RIGHT))
            return known.name;
    for (const char *c = keyNames[key]; *c; c++) {
        name += first ? *c : (char)SDL_tolower(*c);
        first = *c == ' ';
    }
    return name;
}

/* Calls "each" for the parts between the signs |. */
template <class Each> static void split(const char *text, Each each)
{
    std::string part;

    for (;; text++) {
        if (*text && *text != '|') {
            part += *text;
            continue;
        }
        if (!plain(part).empty())
            each(part);
        part.clear();
        if (!*text)
            break;
    }
}

/* The column and action of an option. */
static bool nameRead(const char *name, int *column, int *action)
{
    const char *const columns[] = {"key1-", "key2-", "key3-", "key4-", "pad-"};
    int i, j;

    for (i = 0; i <= CONTROL_PAD; i++) {
        size_t size = strlen(columns[i]);

        for (j = 0; j < ACTIONS; j++) {
            if (!strncmp(name, columns[i], size) && !strcmp(name + size, actionNames[j]) && !(i == CONTROL_PAD && (j == ACTION_LEFT || j == ACTION_RIGHT))) {
                *column = i;
                *action = j;
                return true;
            }
        }
    }
    return false;
}

std::string controlName(int column, int action)
{
    return (column == CONTROL_PAD ? "pad-" : "key" + std::to_string(column + 1) + "-") + actionNames[action];
}

bool isControl(const char *name)
{
    int column, action;

    return nameRead(name, &column, &action);
}

/* An empty text or "none" takes the key away. */
bool controlSet(const char *name, const char *text)
{
    int column, action;
    int key = KEY_NONE;
    Buttons buttons = {0, 0};
    bool none = plain(text).empty() || plain(text) == "none";

    if (!nameRead(name, &column, &action))
        return false;
    if (column < CONTROL_PAD) {
        split(text, [&](const std::string &word) {
            if (key == KEY_NONE)
                key = keyFind(word);
        });
        if (key == KEY_NONE && !none)
            return false;
        keysGiven[column][action] = key;
        return true;
    }
    split(text, [&](const std::string &word) {
        std::string name = plain(word);
        int number = 0;

        for (const auto &known : buttonWords)
            if (name == plain(known.name) || (known.other[0] && name == plain(known.other)))
                buttons.gamepad |= known.bit;
        if (sscanf(name.c_str(), "button%d", &number) == 1 && number >= 1 && number <= 32)
            buttons.joystick |= 1u << (number - 1);
    });
    if (!none && !buttons.gamepad && !buttons.joystick)
        return false;
    padButtons[action].gamepad = buttons.gamepad;
    if (buttons.joystick)               /* RecompLauncher does not know these; without one they stay */
        padButtons[action].joystick = buttons.joystick;
    return true;
}

static void join(std::string *all, const std::string &word)
{
    if (!all->empty())
        *all += "|";
    *all += word;
}

std::string controlGet(const char *name)
{
    int column, action, i;
    std::string all;

    if (!nameRead(name, &column, &action))
        return "";
    if (column < CONTROL_PAD)
        return keyWord(settings.controls[column].keys[action]);
    for (const auto &known : buttonWords)
        if (padButtons[action].gamepad & known.bit)
            join(&all, known.name);
    if (padButtons[action].joystick != buttonsDefault[action].joystick)
        for (i = 0; i < 32; i++)
            if (padButtons[action].joystick >> i & 1)
                join(&all, "Button " + std::to_string(i + 1));
    return all;
}

void controlsApply(void)
{
    int i, j;

    for (i = 0; i < PLAYERS; i++) {
        for (j = 0; j < ACTIONS; j++) {
            keysDefault[i][j] = settings.controls[i].keys[j];
            if (keysGiven[i][j] != KEY_GAME)
                settings.controls[i].keys[j] = keysGiven[i][j];
        }
    }
}

void controlsReset(void)
{
    int i;

    for (i = 0; i < PLAYERS; i++)
        memcpy(settings.controls[i].keys, keysDefault[i], sizeof(keysDefault[i]));
    memcpy(padButtons, buttonsDefault, sizeof(padButtons));
}

void keyAssign(int player, int action, int key)
{
    int old = settings.controls[player].keys[action];
    int i, j;

    for (i = 0; i < PLAYERS && key != KEY_NONE; i++)
        for (j = 0; j < ACTIONS; j++)
            if (settings.controls[i].keys[j] == key)
                settings.controls[i].keys[j] = old;
    settings.controls[player].keys[action] = key;
}

/* An action that loses its only button gets the old ones. */
static void bitsAssign(Uint32 Buttons::*kind, int action, Uint32 bits)
{
    Uint32 old = padButtons[action].*kind;
    int i;

    for (i = 0; i < ACTIONS; i++) {
        Uint32 &other = padButtons[i].*kind;

        if (i == action || !(other & bits))
            continue;
        other &= ~bits;
        if (!other)
            other = old & ~bits;
    }
    padButtons[action].*kind = bits;
}

void buttonAssign(int action, Buttons pressed)
{
    bool none = !pressed.gamepad && !pressed.joystick;

    if (pressed.gamepad || none)
        bitsAssign(&Buttons::gamepad, action, pressed.gamepad);
    if (pressed.joystick)
        bitsAssign(&Buttons::joystick, action, pressed.joystick);
}

/* SDL's letters go up to U+00FF. */
static bool canDraw(const char *text)
{
    Uint32 c;

    while ((c = SDL_StepUTF8(&text, NULL)) != 0)
        if (c < 32 || c > 255 || (c >= 127 && c <= 160))
            return false;
    return true;
}

std::string keyText(int key)
{
    const char *name;

    if (key < 0)
        return "-";
    if (key >= 256)
        return keyWord(key);
    name = SDL_GetKeyName(SDL_GetKeyFromScancode(keyScancode(key), SDL_KMOD_NONE, false));
    return name[0] && canDraw(name) ? name : keyWord(key);
}

static const char *wordText(int i, SDL_Gamepad *gamepad)
{
    switch (gamepad ? SDL_GetGamepadType(gamepad) : SDL_GAMEPAD_TYPE_UNKNOWN) {
    case SDL_GAMEPAD_TYPE_XBOX360:
    case SDL_GAMEPAD_TYPE_XBOXONE:
        return buttonWords[i].xbox;
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5:
        return buttonWords[i].playstation;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
        return buttonWords[i].nintendo;
    default:
        return buttonWords[i].place;
    }
}

std::string buttonText(int action)
{
    SDL_Gamepad *gamepad = gamepadFirst();
    std::string all;
    int i;

    if (!gamepad && joystickCount) {
        for (i = 0; i < 32; i++)
            if (padButtons[action].joystick >> i & 1)
                all += (all.empty() ? "Button " : ", ") + std::to_string(i + 1);
    } else {
        for (i = 0; i < (int)SDL_arraysize(buttonWords); i++)
            if (padButtons[action].gamepad & buttonWords[i].bit)
                all += (all.empty() ? "" : ", ") + std::string(wordText(i, gamepad));
    }
    return all.empty() ? "-" : all;
}

std::string gamepadText(SDL_GamepadButton button)
{
    SDL_Gamepad *gamepad = gamepadFirst();
    int i;

    if (button == SDL_GAMEPAD_BUTTON_BACK) {
        switch (gamepad ? SDL_GetGamepadType(gamepad) : SDL_GAMEPAD_TYPE_UNKNOWN) {
        case SDL_GAMEPAD_TYPE_XBOXONE:
            return "View";
        case SDL_GAMEPAD_TYPE_PS3:
            return "Select";
        case SDL_GAMEPAD_TYPE_PS4:
            return "Share";
        case SDL_GAMEPAD_TYPE_PS5:
            return "Create";
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
            return "Minus";
        default:
            return "Back";
        }
    }
    for (i = 0; i < (int)SDL_arraysize(buttonWords); i++)
        if (buttonWords[i].bit == 1u << button)
            return wordText(i, gamepad);
    return "";
}
