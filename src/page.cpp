/* The page with the options of the port, over the menu of the game. F1 or the "back" button of a gamepad opens it. It is drawn by SDL into the
   window, so nothing of the game's own picture changes. */
#include <SDL3/SDL.h>
#include <string>
#include "dd.h"
#include "options.h"
extern "C" {
#include "car.h"
#include "object.h"
#include "camera.h"
#include "texture.h"
}
#include "input.h"
#include "sound.h"
#include "race.h"
#include "menu.h"
#include "page.h"

#define CHOICES_MAX 6

typedef struct {
    const char *label, *value;
} Choice;

typedef struct {
    const char *name;           /* of the option; NULL = something to press */
    const char *label;
    const char *help;
    const char *first;          /* the value without hwmr.ini; NULL = "Defaults" leaves it */
    Choice choices[CHOICES_MAX];        /* none = percent */
} Row;

#define NO_YES {{"No", "0"}, {"Yes", "1"}}

/* The names and texts are close to those of recomplauncher.json, the values are the same. */
static const Row rows[] = {
    {"window", "Window", "Alt+Enter does the same.", NULL, {{"Whole screen", "0"}, {"Window", "1"}}},
    {"hardware", "3D hardware", "The same as the 3D switch in the options of the game.", NULL, NO_YES},
    {"aspect", "Shape of the picture", "Wide ones show more at the sides. From the next race.", "4:3",
     {{"4:3", "4:3"}, {"16:10", "16:10"}, {"16:9", "16:9"}, {"21:9", "21:9"}, {"As the window", "auto"}}},
    {"smooth", "Smooth motion", "As many pictures as the screen can show. For 3D hardware.", "0", NO_YES},
    {"perspective", "Exact surfaces", "Textures do not bend. For 3D hardware. From the next race.", "0", NO_YES},
    {"scale", "Resolution", "For 3D hardware. From the next race.", "0",
     {{"As the screen", "0"}, {"1x", "1"}, {"2x", "2"}, {"3x", "3"}, {"4x", "4"}}},
    {"filter", "Enlarging", "How the picture without 3D hardware is made larger.", "linear",
     {{"Smooth", "linear"}, {"Sharp", "sharp"}, {"Hard pixels", "nearest"}}},
    {"vsync", "Wait for the screen", "The picture does not tear. Smooth motion always waits.", "0", NO_YES},
    {"sound-volume", "Sound volume", "", "100", {}},
    {"music-volume", "Music volume", "", "100", {}},
    {"rumble", "Rumble", "The gamepad shakes when the car hits something.", "0", NO_YES},
    {"fixes", "Repairs", "Of bugs, not of how cars drive. From the next race.", "0", NO_YES},
    {NULL, "Defaults", "For all but the window and the 3D hardware.", NULL, {}},
    {NULL, "Close", "", NULL, {}}
};

#define ROWS ((int)SDL_arraysize(rows))
#define ROW_DEFAULTS (ROWS - 2)
#define ROW_CLOSE (ROWS - 1)

/* Of the page, in points of the menu's picture. */
#define LEFT 70
#define RIGHT 570
#define TOP 24
#define BOTTOM 446
#define FIRST_ROW 64
#define ROW_H 23
#define LETTER 1.5f             /* size of a letter, times 8 */

static bool pageOpen, closing;      /* closing: until all keys are up, so that the game does not see the last one */
static int row;
static bool changed[ROWS];
static bool saveFailed;
static u_char realKeys[256];
static int realLeft, realRight;
static bool hidden;             /* the keys, from the game */
static int leftBefore, rightBefore;
static short hoverX, hoverY;

static bool chooses(int r)
{
    return rows[r].name && rows[r].choices[0].label;
}

static bool isPercent(int r)
{
    return rows[r].name && !rows[r].choices[0].label;
}

static std::string valueNow(int r)
{
    if (!strcmp(rows[r].name, "window") && dd.window)
        return SDL_GetWindowFlags(dd.window) & SDL_WINDOW_FULLSCREEN ? "0" : "1";
    if (!strcmp(rows[r].name, "hardware"))
        return settings.direct3d ? "1" : "0";
    return optionGet(rows[r].name);
}

static void valueSet(int r, const char *value)
{
    const char *name = rows[r].name;

    if (valueNow(r) == value)
        return;
    if (!strcmp(name, "hardware")) {
        menuHardwareNext();
        if (options.hardware < 0)       /* the game saves its own setting */
            return;
    }
    optionSet(name, value);
    changed[r] = true;
    if (!strcmp(name, "window") && dd.window)
        SDL_SetWindowFullscreen(dd.window, !options.window);
    else if ((!strcmp(name, "vsync") || !strcmp(name, "smooth")) && dd.renderer)
        SDL_SetRenderVSync(dd.renderer, options.vsync || options.smooth);
    else if (!strcmp(name, "filter") && dd.picture)
        SDL_SetTextureScaleMode(dd.picture, options.scaleMode);
    else if (!strcmp(name, "aspect"))
        menuModesFind();
}

static void valueStep(int r, int way)
{
    int i, count;

    if (isPercent(r)) {
        i = SDL_clamp((atoi(valueNow(r).c_str()) + way * 10) / 10 * 10, 0, 100);
        valueSet(r, std::to_string(i).c_str());
    } else if (chooses(r)) {
        std::string now = valueNow(r);

        for (count = 0; count < CHOICES_MAX && rows[r].choices[count].label; count++)
            ;
        for (i = 0; i < count && now != rows[r].choices[i].value; i++)
            ;
        i = i == count ? 0 : (i + way + count) % count;     /* another value can come from hwmr.ini */
        valueSet(r, rows[r].choices[i].value);
    } else
        return;
    menuSound(3);
}

static void pageClose(void)
{
    pageOpen = false;
    closing = true;
    menuSound(0);
    pageSave();
}

static void rowPress(int r)
{
    int i;

    if (r == ROW_CLOSE) {
        pageClose();
    } else if (r == ROW_DEFAULTS) {
        for (i = 0; i < ROWS; i++)
            if (rows[i].first)
                valueSet(i, rows[i].first);
        menuSound(0);
    } else
        valueStep(r, 1);
}

void pageSave(void)
{
    int i;

    saveFailed = false;
    for (i = 0; i < ROWS; i++) {
        if (changed[i]) {
            changed[i] = !optionSave(rows[i].name, valueNow(i).c_str());
            saveFailed = saveFailed || changed[i];
        }
    }
}

static void pageKeys(void)
{
    int over;

    if (keysPressed[DIK_ESCAPE] || keysPressed[DIK_BACK] || keysPressed[DIK_F1]) {
        pageClose();
        return;
    }
    if (keysPressed[DIK_UP] || keysPressed[DIK_DOWN]) {
        row = (row + (keysPressed[DIK_UP] ? ROWS - 1 : 1)) % ROWS;
        menuSound(1);
    }
    if (keysPressed[DIK_LEFT])
        valueStep(row, -1);
    if (keysPressed[DIK_RIGHT])
        valueStep(row, 1);
    if (keysPressed[DIK_RETURN] || keysPressed[DIK_NUMPADENTER]) {
        rowPress(row);
        return;
    }
    over = mouseX >= LEFT && mouseX < RIGHT && mouseY >= FIRST_ROW ? (mouseY - FIRST_ROW) / ROW_H : -1;
    if (over < 0 || over >= ROWS)
        return;
    if (mouseX != hoverX || mouseY != hoverY)
        row = over;
    if (mouseLeft && !leftBefore)
        rowPress(over);
    else if (mouseRight && !rightBefore)
        valueStep(over, -1);
}

void pageInput(void)
{
    bool held = mouseLeft || mouseRight;
    int i;

    hidden = false;
    if (mainFunc != menuRun)
        return;
    if (closing) {
        for (i = 0; i < 256; i++)
            held = held || keys[i];
        closing = held;
    }
    if (pageOpen) {
        pageKeys();
    } else if (!closing && keys[DIK_F1] && keysPressed[DIK_F1]) {
        pageOpen = true;
        row = 0;
        menuSound(0);
    }
    leftBefore = mouseLeft;
    rightBefore = mouseRight;
    hoverX = mouseX;
    hoverY = mouseY;
    if (!pageOpen && !closing)
        return;
    hidden = true;
    menuIdle(1);
    memcpy(realKeys, keys, sizeof(keys));
    realLeft = mouseLeft;
    realRight = mouseRight;
    memset(keys, 0, sizeof(keys));
    memset(keysPressed, 0, sizeof(keysPressed));
    mouseLeft = mouseRight = 0;
}

void pageInputEnd(void)
{
    if (!hidden)
        return;
    memcpy(keys, realKeys, sizeof(keys));
    mouseLeft = realLeft;
    mouseRight = realRight;
}

static void text(SDL_Renderer *renderer, float x, float y, const char *line)
{
    SDL_SetRenderScale(renderer, LETTER, LETTER);
    SDL_RenderDebugText(renderer, x / LETTER, y / LETTER, line);
    SDL_SetRenderScale(renderer, 1, 1);
}

static float textWidth(const char *line)
{
    return strlen(line) * SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE * LETTER;
}

static void hintDraw(SDL_Renderer *renderer)
{
    const char *line = joystickCount ? "F1 or Back button: more options" : "F1: more options";
    float x = 632 - textWidth(line);

    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    text(renderer, x + 1, 463, line);
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    text(renderer, x, 462, line);
}

void pageDraw(SDL_Renderer *renderer)
{
    static const SDL_FRect whole = {0, 0, 640, 480}, page = {LEFT, TOP, RIGHT - LEFT, BOTTOM - TOP};
    const char *help;
    int i, j;

    if (mainFunc != menuRun)
        return;
    if (!pageOpen) {
        if (menu == &menuOptions)
            hintDraw(renderer);
        return;
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 110);
    SDL_RenderFillRect(renderer, &whole);
    SDL_SetRenderDrawColor(renderer, 16, 22, 48, 235);
    SDL_RenderFillRect(renderer, &page);
    SDL_SetRenderDrawColor(renderer, 255, 190, 40, 255);
    SDL_RenderRect(renderer, &page);
    text(renderer, LEFT + 14, TOP + 14, "MORE OPTIONS");
    for (i = 0; i < ROWS; i++) {
        float y = FIRST_ROW + i * ROW_H;
        std::string value;

        if (i == row) {
            SDL_FRect bar = {LEFT + 6, y, RIGHT - LEFT - 12, ROW_H - 1};

            SDL_SetRenderDrawColor(renderer, 200, 40, 30, 255);
            SDL_RenderFillRect(renderer, &bar);
        }
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        text(renderer, LEFT + 14, y + 6, rows[i].label);
        if (!rows[i].name)
            continue;
        value = valueNow(i);
        if (isPercent(i))
            value += " %";
        for (j = 0; j < CHOICES_MAX && rows[i].choices[j].label; j++) {
            if (value == rows[i].choices[j].value) {
                value = rows[i].choices[j].label;
                break;
            }
        }
        if (optionFixed(rows[i].name))
            value += " *";
        value = "< " + value + " >";
        text(renderer, RIGHT - 14 - textWidth(value.c_str()), y + 6, value.c_str());
    }
    help = saveFailed ? "hwmr.ini could not be written." :
           rows[row].name && optionFixed(rows[row].name) ? "* The command line sets this again at the next start." : rows[row].help;
    SDL_SetRenderDrawColor(renderer, 255, 190, 40, 255);
    SDL_SetRenderScale(renderer, 1, 1);
    SDL_RenderDebugText(renderer, LEFT + 14, FIRST_ROW + ROWS * ROW_H + 14, help);
    SDL_SetRenderDrawColor(renderer, 180, 190, 220, 255);
    SDL_RenderDebugText(renderer, LEFT + 14, BOTTOM - 18,
                        joystickCount ? "Cross: choose, change   South: next   East: close" : "Arrows: choose, change   Enter: next   Esc: close");
}
