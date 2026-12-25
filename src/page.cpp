/* The page with the options of the port, over the menu of the game. F1 or the "back" button of a gamepad opens it. It is drawn by SDL into the
   window, so nothing of the game's own picture changes. */
#include <SDL3/SDL.h>
#include <set>
#include <string>
#include "dd.h"
#include "options.h"
#include "replace.h"
#include "setup.h"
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
#include "controls.h"
#include "replay.h"
#include "net.h"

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

#define PAD_KEYS {{"Gamepad", "gamepad"}, {"Keyboard", "keyboard"}}

/* The names and texts are close to those of recomplauncher.json, the values are the same. */
static const Row rows[] = {
    {"window", "Display", "Alt+Enter does the same.", NULL, {{"Fullscreen", "0"}, {"Window", "1"}}},
    {"hardware", "3D hardware", "Same as the 3D switch in the game's own options.", NULL, NO_YES},
    {"aspect", "Aspect ratio", "Wider shows more at the sides. From the next race.", "4:3",
     {{"4:3", "4:3"}, {"16:10", "16:10"}, {"16:9", "16:9"}, {"21:9", "21:9"}, {"Match window", "auto"}}},
    {"view-distance", "View distance", "Full shows scenery the original leaves black.", "normal", {{"Original", "normal"}, {"Full", "full"}}},
    {"smooth", "Smooth motion", "More than 40 fps. Needs 3D hardware.", "0", NO_YES},
    {"perspective", "Perspective fix", "Textures don't warp. Needs 3D hardware. From the next race.", "0", NO_YES},
    {"textures", "Custom textures", "Your own PNG files. Needs 3D hardware. From the next race.", "1", NO_YES},
    {"scale", "Resolution", "Needs 3D hardware. From the next race.", "0",
     {{"Match screen", "0"}, {"1x", "1"}, {"2x", "2"}, {"3x", "3"}, {"4x", "4"}}},
    {"antialias", "Anti-aliasing", "Smooths jagged edges. Needs 3D hardware.", "0", {{"Off", "0"}, {"2x", "2"}, {"4x", "4"}}},
    {"filter", "Scaling", "How the picture is scaled up without 3D hardware.", "linear",
     {{"Smooth", "linear"}, {"Sharp", "sharp"}, {"Pixels", "nearest"}}},
    {"vsync", "V-sync", "Prevents tearing. Always on with smooth motion.", "0", NO_YES},
    {"sound-volume", "Sound volume", "", "100", {}},
    {"music-volume", "Music volume", "", "100", {}},
    {"rumble", "Rumble", "When you hit something, land or blow up.", "0", NO_YES},
    {"fixes", "Bug fixes", "For bugs in the original game. From the next race.", "0", NO_YES},
    {"opponents", "Opponents", "In single races.", "3", {{"3", "3"}, {"2", "2"}, {"1", "1"}, {"None", "0"}}},
    {"ghost", "Ghost", "Race against your best run. Not in pursuit or with two players.", "0", NO_YES},
    {NULL, "Split screen ...", "For 3 or 4 players.", NULL, {}},
    {NULL, "Replays ...", "Watch your last races again, and save them.", NULL, {}},
    {NULL, "Import music ...", "From the CD, a .cue or .ccd image, or a folder.", NULL, {}},
    {NULL, "Export textures", "Saves the original textures as PNG files, to edit them.", NULL, {}},
    {NULL, "Controls ...", "Keys, gamepad buttons, steering.", NULL, {}},
    {NULL, "Defaults", "Resets everything except display and 3D hardware.", NULL, {}},
    {NULL, "Close", "", NULL, {}},
    /* the page for split screen */
    {"players", "Players", "Start a two player game, all cars are chosen there.", "2", {{"2", "2"}, {"3", "3"}, {"4", "4"}}},
    {"player3", "Player 3 controls", "Pads go to players in order. The keys always work too.", "gamepad", PAD_KEYS},
    {"player4", "Player 4 controls", "Pads go to players in order. The keys always work too.", "gamepad", PAD_KEYS},
    {NULL, "Keys ...", "For players 3 and 4.", NULL, {}},
    {NULL, "Back", "", NULL, {}}
};

#define ROWS_ALL ((int)SDL_arraysize(rows))
#define SPLIT_ROWS 5
#define ROWS (ROWS_ALL - SPLIT_ROWS)    /* of the first page */
#define ROW_SPLIT (ROWS - 7)
#define ROW_REPLAYS (ROWS - 6)
#define ROW_MUSIC (ROWS - 5)
#define ROW_EXPORT (ROWS - 4)
#define ROW_CONTROLS (ROWS - 3)
#define ROW_DEFAULTS (ROWS - 2)
#define ROW_CLOSE (ROWS - 1)
#define ROW_KEYS (ROWS_ALL - 2)
#define ROW_BACK (ROWS_ALL - 1)

#define LETTER 1.5f             /* size of a letter, times 8 */

static bool pageOpen, closing;      /* closing: until all keys are up, so that the game does not see the last one */
static int row;
static bool changed[ROWS_ALL];
static bool splitOpen;          /* the page for split screen: the same as the first one with other rows */
static bool waiting;            /* until all keys are up, before the page looks at them again */

/* The second page: rows of actions, columns for the keys of both players and for the gamepad. */
#define COLUMNS 3
#define SLIDERS 4               /* rows below the actions */
#define GRID_DEFAULTS (ACTIONS + SLIDERS)
#define GRID_BACK (GRID_DEFAULTS + 1)
#define GRID_ROWS (GRID_DEFAULTS + 2)
#define GRID_TOP 84
#define GRID_LEFT 174
#define COLUMN_W 131
#define CELL_LETTERS 15
static const char *const gridLabels[GRID_ROWS] = {"Gas", "Brake", "Left", "Right", "Push", "Camera", "Stick dead zone", "Stick sensitivity",
                                                   "Mouse sensitivity", "Rumble strength", "Defaults", "Back"};
static const struct {
    const char *name, *help;
    int from, to, step, first;
} sliders[SLIDERS] = {
    {"dead-zone", "Raise it if the car drifts by itself.", 0, 90, 5, 25},
    {"stick-steering", "How far the wheels turn with the stick.", 10, 300, 10, 100},
    {"mouse-steering", "How far the wheels turn with the mouse.", 10, 300, 10, 100},
    {"rumble-strength", "Rumble has to be on, see the previous page.", 0, 100, 10, 100}
};
static bool gridOpen;
static bool netOpen;            /* the page of netpage.cpp */
static int gridFirst;           /* the player in the first column */

/* The third page: the replays. */
#define LIST_ROWS 20
#define LIST_TOP 64
static bool listOpen;
static int listRow, listTop;
static std::string listText;    /* what became of the last key */
static int gridRow, gridColumn;
static bool capturing;
static std::set<std::string> controlsChanged;
static bool saveFailed;
static std::string exportText, exportFolder;    /* what became of the export or import */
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
    else if (!strcmp(name, "players"))
        menuTwoFill();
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
    splitOpen = false;
    gridOpen = false;
    listOpen = false;
    closing = true;
    menuSound(0);
    pageSave();
}

static void splitShow(bool open)
{
    splitOpen = open;
    row = open ? ROWS : ROW_SPLIT;
    menuSound(0);
    if (!open)
        pageSave();
}

static void gridShow(int first)
{
    gridOpen = true;
    gridFirst = first;
    gridRow = 0;
    menuSound(0);
}

static void rowPress(int r)
{
    int i;

    if (r == ROW_CLOSE) {
        pageClose();
    } else if (r == ROW_CONTROLS) {
        gridShow(0);
    } else if (r == ROW_KEYS) {
        gridShow(MENU_PLAYERS);
    } else if (r == ROW_SPLIT || r == ROW_BACK) {
        splitShow(r == ROW_SPLIT);
    } else if (r == ROW_REPLAYS) {
        listOpen = true;
        listRow = listTop = 0;
        listText.clear();
        replaysFind();
        menuSound(0);
    } else if (r == ROW_EXPORT) {
        int count = texturesExport(&exportFolder);

        exportText = count < 0 ? "Could not write to this folder:" : std::to_string(count) + " files are now in this folder:";
        menuSound(0);
    } else if (r == ROW_MUSIC) {
        exportFolder.clear();
        exportText = setupMusic();
        for (size_t at; (at = exportText.find('\n')) != std::string::npos;)
            exportText[at] = ' ';
        cdPlayer.Again();
        waiting = true;
    } else if (r == ROW_DEFAULTS) {
        for (i = 0; i < ROWS_ALL; i++)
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
    for (i = 0; i < ROWS_ALL; i++) {
        if (changed[i]) {
            changed[i] = !optionSave(rows[i].name, valueNow(i).c_str());
            saveFailed = saveFailed || changed[i];
        }
    }
    for (auto name = controlsChanged.begin(); name != controlsChanged.end();) {
        if (optionSave(name->c_str(), optionGet(name->c_str()).c_str()))
            name = controlsChanged.erase(name);
        else {
            saveFailed = true;
            ++name;
        }
    }
}

/* As controls.cpp counts them. */
static int columnOf(int column)
{
    return column == 2 ? CONTROL_PAD : gridFirst + column;
}

static bool steersAlways(int r, int column)
{
    return column == 2 && (r == ACTION_LEFT || r == ACTION_RIGHT);
}

/* Do something to the keys and buttons, and remember which options are others now. */
template <class Change> static void controlsChange(Change change)
{
    std::string before[CONTROL_PAD + 1][ACTIONS];
    int i, j;

    for (i = 0; i <= CONTROL_PAD; i++)
        for (j = 0; j < ACTIONS; j++)
            before[i][j] = controlGet(controlName(i, j).c_str());
    change();
    for (i = 0; i <= CONTROL_PAD; i++)
        for (j = 0; j < ACTIONS; j++)
            if (controlGet(controlName(i, j).c_str()) != before[i][j])
                controlsChanged.insert(controlName(i, j));
}

static void sliderSet(int i, int value)
{
    std::string text = std::to_string(SDL_clamp(value, sliders[i].from, sliders[i].to));

    if (optionGet(sliders[i].name) == text)
        return;
    optionSet(sliders[i].name, text.c_str());
    controlsChanged.insert(sliders[i].name);
}

static bool isSlider(int r)
{
    return r >= ACTIONS && r < ACTIONS + SLIDERS;
}

static void sliderStep(int r, int way)
{
    int i = r - ACTIONS, step = sliders[i].step;

    sliderSet(i, (atoi(optionGet(sliders[i].name).c_str()) + way * step) / step * step);
    if (!strcmp(sliders[i].name, "rumble-strength"))
        rumbleTry();
    menuSound(3);
}

static void gridClose(void)
{
    gridOpen = false;
    menuSound(0);
    pageSave();
}

static void gridPress(void)
{
    if (gridRow == GRID_BACK) {
        gridClose();
    } else if (gridRow == GRID_DEFAULTS) {
        controlsChange(controlsReset);
        for (int i = 0; i < SLIDERS; i++)
            sliderSet(i, sliders[i].first);
        menuSound(0);
    } else if (isSlider(gridRow)) {
        sliderStep(gridRow, 1);
    } else if (!steersAlways(gridRow, gridColumn) && (gridColumn < 2 || joystickCount)) {
        capturing = true;
        captureStart(gridColumn == 2 ? CAPTURE_BUTTON : CAPTURE_KEY);
        menuSound(0);
    }
}

static void gridClear(void)
{
    static const Buttons none = {0, 0};

    if (gridRow >= ACTIONS || steersAlways(gridRow, gridColumn))
        return;
    controlsChange([] {
        if (gridColumn == 2)
            buttonAssign(gridRow, none);
        else
            keyAssign(columnOf(gridColumn), gridRow, KEY_NONE);
    });
    menuSound(3);
}

/* While the page waits for the new key. Escape, Start and the mouse stop that. */
static void gridCapture(void)
{
    Buttons buttons;
    int key;
    bool done = captured(&key, &buttons);

    if (done && key != DIK_ESCAPE) {
        controlsChange([&] {
            if (gridColumn == 2)
                buttonAssign(gridRow, buttons);
            else
                keyAssign(columnOf(gridColumn), gridRow, key);
        });
    } else if (!done && !keysPressed[DIK_ESCAPE] && !(mouseLeft && !leftBefore) && !(mouseRight && !rightBefore))
        return;
    captureStart(CAPTURE_NONE);
    capturing = false;
    waiting = true;             /* the same press is also one for the menu */
    menuSound(3);
}

static void gridKeys(void)
{
    int over;

    if (capturing) {
        gridCapture();
        return;
    }
    if (keysPressed[DIK_F1]) {
        pageClose();
        return;
    }
    if (keysPressed[DIK_ESCAPE] || keysPressed[DIK_BACK]) {
        gridClose();
        return;
    }
    if (keysPressed[DIK_UP] || keysPressed[DIK_DOWN]) {
        gridRow = (gridRow + (keysPressed[DIK_UP] ? GRID_ROWS - 1 : 1)) % GRID_ROWS;
        menuSound(1);
    }
    if (gridRow < ACTIONS && (keysPressed[DIK_LEFT] || keysPressed[DIK_RIGHT])) {
        gridColumn = (gridColumn + (keysPressed[DIK_LEFT] ? COLUMNS - 1 : 1)) % COLUMNS;
        menuSound(1);
    }
    if (isSlider(gridRow) && (keysPressed[DIK_LEFT] || keysPressed[DIK_RIGHT]))
        sliderStep(gridRow, keysPressed[DIK_LEFT] ? -1 : 1);
    if (keysPressed[DIK_DELETE])
        gridClear();
    if (keysPressed[DIK_RETURN] || keysPressed[DIK_NUMPADENTER]) {
        gridPress();
        return;
    }
    over = mouseX >= LEFT && mouseX < RIGHT && mouseY >= GRID_TOP ? (mouseY - GRID_TOP) / ROW_H : -1;
    if (over < 0 || over >= GRID_ROWS || (over < ACTIONS && mouseX < GRID_LEFT))
        return;
    if (mouseX != hoverX || mouseY != hoverY || (mouseLeft && !leftBefore) || (mouseRight && !rightBefore)) {
        gridRow = over;
        if (over < ACTIONS)
            gridColumn = SDL_min((mouseX - GRID_LEFT) / COLUMN_W, COLUMNS - 1);
    }
    if (mouseLeft && !leftBefore)
        gridPress();
    else if (mouseRight && !rightBefore && isSlider(gridRow))
        sliderStep(gridRow, -1);
    else if (mouseRight && !rightBefore)
        gridClear();
}

static void listKeys(void)
{
    static int deleteRow = -1;
    int over, count = replayCount(), page = 0, before = listRow;

    if (keysPressed[DIK_F1]) {
        pageClose();
        return;
    }
    if (keysPressed[DIK_ESCAPE] || keysPressed[DIK_BACK]) {
        listOpen = false;
        menuSound(0);
        return;
    }
    if (!count)
        return;
    if (keysPressed[DIK_UP] || keysPressed[DIK_DOWN]) {
        listRow = (listRow + (keysPressed[DIK_UP] ? count - 1 : 1)) % count;
        menuSound(1);
    }
    if (keysPressed[DIK_PRIOR] || keysPressed[DIK_NEXT])
        page = keysPressed[DIK_PRIOR] ? -LIST_ROWS : LIST_ROWS;
    listRow = SDL_clamp(listRow + page, 0, count - 1);
    listTop = SDL_clamp(listTop, listRow - LIST_ROWS + 1, listRow);
    over = mouseX >= LEFT && mouseX < RIGHT && mouseY >= LIST_TOP ? (mouseY - LIST_TOP) / ROW_H : -1;
    if (over >= LIST_ROWS || over >= count - listTop)
        over = -1;
    if (over >= 0 && (mouseX != hoverX || mouseY != hoverY || (mouseLeft && !leftBefore)))
        listRow = listTop + over;
    if (listRow != before)
        listText.clear();
    if (listText.empty())
        deleteRow = -1;
    if (keysPressed[DIK_RETURN] || keysPressed[DIK_NUMPADENTER] || (over >= 0 && mouseLeft && !leftBefore)) {
        listText.clear();
        replayBegin(listRow);
        mainFunc = menuReplay;
        menuSound(0);
    } else if (keysPressed[DIK_LEFT] || keysPressed[DIK_RIGHT] || keysPressed[DIK_S]) {
        deleteRow = -1;
        if (replaySaved(listRow))
            listText = "It is already saved.";
        else
            listText = replaySave(listRow) ? "Saved in the folder " + userFolder("replays") : "Could not write to the folder " + userFolder("replays");
        menuSound(3);
    } else if (keysPressed[DIK_DELETE]) {
        if (replaySaved(listRow) && deleteRow != listRow) {
            deleteRow = listRow;
            listText = "Press Delete again to delete the file.";
            return;
        }
        listText = replayDelete(listRow) ? "Deleted." : "Could not delete it.";
        deleteRow = -1;
        listRow = SDL_clamp(listRow, 0, SDL_max(replayCount() - 1, 0));
        menuSound(3);
    }
}

static void pageKeys(void)
{
    int over, first = splitOpen ? ROWS : 0, count = splitOpen ? SPLIT_ROWS : ROWS;

    if (splitOpen && (keysPressed[DIK_ESCAPE] || keysPressed[DIK_BACK])) {
        splitShow(false);
        return;
    }
    if (keysPressed[DIK_ESCAPE] || keysPressed[DIK_BACK] || keysPressed[DIK_F1]) {
        pageClose();
        return;
    }
    if (keysPressed[DIK_UP] || keysPressed[DIK_DOWN]) {
        row = first + (row - first + (keysPressed[DIK_UP] ? count - 1 : 1)) % count;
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
    if (over < 0 || over >= count)
        return;
    over += first;
    if (mouseX != hoverX || mouseY != hoverY)
        row = over;
    if (mouseLeft && !leftBefore)
        rowPress(over);
    else if (mouseRight && !rightBefore)
        valueStep(over, -1);
}

static void netKeys(void)
{
    if (netPageKeys(mouseLeft && !leftBefore, mouseRight && !rightBefore, mouseX != hoverX || mouseY != hoverY))
        return;
    netOpen = false;
    pageOpen = false;
    closing = true;
}

void pageNetwork(void)
{
    pageOpen = netOpen = true;
    waiting = true;             /* until the key that opened it is up */
}

void pageInput(void)
{
    bool held = mouseLeft || mouseRight;
    int i;

    hidden = false;
    if (mainFunc != menuRun)
        return;
    if (netStarting()) {
        settings.twoPlayers = 0;        /* one at this computer, for the gamepads */
        mainFunc = menuReplay;
        return;
    }
    if (netOn() && !netOpen)
        netPageOpen();
    for (i = 0; i < 256; i++)
        held = held || keys[i];
    closing = closing && held;
    waiting = waiting && held;
    if (pageOpen) {
        if (waiting)
            ;
        else if (netOpen)
            netKeys();
        else if (gridOpen)
            gridKeys();
        else if (listOpen)
            listKeys();
        else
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

void text(SDL_Renderer *renderer, float x, float y, const char *line)
{
    SDL_SetRenderScale(renderer, LETTER, LETTER);
    SDL_RenderDebugText(renderer, x / LETTER, y / LETTER, line);
    SDL_SetRenderScale(renderer, 1, 1);
}

float textWidth(const char *line)
{
    return SDL_utf8strlen(line) * SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE * LETTER;
}

static void hintDraw(SDL_Renderer *renderer)
{
    std::string all = joystickCount ? "F1 or " + gamepadText(SDL_GAMEPAD_BUTTON_BACK) + " button: more options" : "F1: more options";
    const char *line = all.c_str();
    float x = 632 - textWidth(line);

    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    text(renderer, x + 1, 463, line);
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    text(renderer, x, 462, line);
}

/* Below the car that is chosen, if there are more than two players. */
static void labelDraw(SDL_Renderer *renderer, const std::string &line)
{
    float x = 320 - textWidth(line.c_str());

    SDL_SetRenderScale(renderer, 2 * LETTER, 2 * LETTER);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderDebugText(renderer, (x + 2) / (2 * LETTER), 442 / (2 * LETTER), line.c_str());
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderDebugText(renderer, x / (2 * LETTER), 440 / (2 * LETTER), line.c_str());
    SDL_SetRenderScale(renderer, 1, 1);
}

void small(SDL_Renderer *renderer, float x, float y, const std::string &line)
{
    SDL_RenderDebugText(renderer, x, y, line.c_str());
}

/* The first letters; one of them can be two bytes. */
static std::string shortened(const std::string &line)
{
    if (SDL_utf8strlen(line.c_str()) <= CELL_LETTERS)
        return line;
    return line.substr(0, CELL_LETTERS - 2) + "..";
}

static void gridDraw(SDL_Renderer *renderer)
{
    const char *const titles[COLUMNS] = {gridFirst ? "Player 3" : "Player 1", gridFirst ? "Player 4" : "Player 2", "Gamepads"};
    std::string help;
    int i, j;

    text(renderer, LEFT + 14, TOP + 14, "CONTROLS");
    for (j = 0; j < COLUMNS; j++)
        small(renderer, GRID_LEFT + j * COLUMN_W + 4, GRID_TOP - 14, titles[j]);
    for (i = 0; i < GRID_ROWS; i++) {
        float y = GRID_TOP + i * ROW_H;

        if (i == gridRow) {
            SDL_FRect bar = {LEFT + 6, y, RIGHT - LEFT - 12, ROW_H - 1};

            if (i < ACTIONS) {
                bar.x = (float)(GRID_LEFT + gridColumn * COLUMN_W);
                bar.w = COLUMN_W - 3;
            }
            SDL_SetRenderDrawColor(renderer, 200, 40, 30, 255);
            SDL_RenderFillRect(renderer, &bar);
        }
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        text(renderer, LEFT + 14, y + 2, gridLabels[i]);
        if (isSlider(i)) {
            const char *name = sliders[i - ACTIONS].name;
            std::string value = "< " + optionGet(name) + " %" + (optionFixed(name) ? " *" : "") + " >";

            text(renderer, RIGHT - 14 - textWidth(value.c_str()), y + 2, value.c_str());
        }
        for (j = 0; i < ACTIONS && j < COLUMNS; j++) {
            std::string value = steersAlways(i, j) ? "Stick, D-pad" : j == 2 ? buttonText(i) : keyText(settings.controls[columnOf(j)].keys[i]);

            if (capturing && i == gridRow && j == gridColumn)
                value = "...";
            else if (optionFixed(controlName(columnOf(j), i).c_str()))
                value += " *";
            small(renderer, (float)(GRID_LEFT + j * COLUMN_W + 4), y + 4, shortened(value));
        }
    }
    if (saveFailed)
        help = "Could not write hwmr.ini.";
    else if (capturing)
        help = gridColumn == 2 ? "Press a button. Start or Esc to cancel." : "Press a key. Esc to cancel.";
    else if (gridRow < ACTIONS && steersAlways(gridRow, gridColumn))
        help = "The left stick and D-pad always steer.";
    else if (gridRow < ACTIONS && optionFixed(controlName(columnOf(gridColumn), gridRow).c_str()))
        help = "* Set on the command line, so it comes back next time.";
    else if (gridRow < ACTIONS && gridColumn == 2 && !joystickCount)
        help = "Connect a gamepad to change its buttons.";
    else if (gridRow < ACTIONS)
        help = "If it is already in use, the two are swapped.";
    else if (isSlider(gridRow))
        help = optionFixed(sliders[gridRow - ACTIONS].name) ? "* Set on the command line, so it comes back next time." : sliders[gridRow - ACTIONS].help;
    else if (gridRow == GRID_DEFAULTS)
        help = "Resets everything on this page.";
    SDL_SetRenderDrawColor(renderer, 255, 190, 40, 255);
    small(renderer, LEFT + 14, GRID_TOP + GRID_ROWS * ROW_H + 14, help);
    SDL_SetRenderDrawColor(renderer, 180, 190, 220, 255);
    small(renderer, LEFT + 14, GRID_TOP + GRID_ROWS * ROW_H + 32, "In single player you can also use the mouse: left is gas,");
    small(renderer, LEFT + 14, GRID_TOP + GRID_ROWS * ROW_H + 44, "right is brake, both is push, middle is camera.");
    small(renderer, LEFT + 14, BOTTOM - 18, joystickCount ? "D-pad: select   " + gamepadText(SDL_GAMEPAD_BUTTON_SOUTH) + ": change   " +
          gamepadText(SDL_GAMEPAD_BUTTON_EAST) + ": back   Del: clear" : "Arrows: select   Enter: change   Delete: clear   Esc: back");
}

static void listDraw(SDL_Renderer *renderer)
{
    const size_t most = (RIGHT - LEFT - 28) / SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE;
    int i, count = replayCount();
    std::string line;

    text(renderer, LEFT + 14, TOP + 14, "REPLAYS");
    if (!count)
        small(renderer, LEFT + 14, LIST_TOP + 5, "Nothing here yet. Your last 5 races will show up here.");
    for (i = listTop; i < count && i < listTop + LIST_ROWS; i++) {
        float y = (float)(LIST_TOP + (i - listTop) * ROW_H);

        if (i == listRow) {
            SDL_FRect bar = {LEFT + 6, y, RIGHT - LEFT - 12, ROW_H - 1};

            SDL_SetRenderDrawColor(renderer, 200, 40, 30, 255);
            SDL_RenderFillRect(renderer, &bar);
        }
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        small(renderer, LEFT + 14, y + 4, replayText(i) + (replaySaved(i) ? "" : " *"));
    }
    line = !listText.empty() ? listText : replayWentWrong() ? "That replay is off. It may be from another version or other game files." :
           count && !replaySaved(listRow) ? "* Not saved, gone when you quit the game." : "";
    if (line.size() > most)
        line = ".." + line.substr(line.size() - most + 2);
    SDL_SetRenderDrawColor(renderer, 255, 190, 40, 255);
    small(renderer, LEFT + 14, LIST_TOP + LIST_ROWS * ROW_H + 12, line);
    SDL_SetRenderDrawColor(renderer, 180, 190, 220, 255);
    small(renderer, LEFT + 14, BOTTOM - 18, joystickCount ? gamepadText(SDL_GAMEPAD_BUTTON_SOUTH) + ": watch   D-pad left/right: save   " +
          gamepadText(SDL_GAMEPAD_BUTTON_EAST) + ": back   Del: delete" : "Enter: watch   S: save   Delete: delete   Esc: back");
}

void pageDraw(SDL_Renderer *renderer)
{
    static const SDL_FRect whole = {0, 0, 640, 480}, page = {LEFT, TOP, RIGHT - LEFT, BOTTOM - TOP};
    const char *help;
    int i, j, first = splitOpen ? ROWS : 0, count = splitOpen ? SPLIT_ROWS : ROWS;

    if (mainFunc != menuRun)
        return;
    if (!pageOpen) {
        if (menu == &menuOptions)
            hintDraw(renderer);
        if (menuPlayer() >= 0)
            labelDraw(renderer, "Player " + std::to_string(menuPlayer() + 1));
        else if (dynamic_cast<NetworkItem *>(item))
            labelDraw(renderer, "Network");
        return;
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 110);
    SDL_RenderFillRect(renderer, &whole);
    SDL_SetRenderDrawColor(renderer, 16, 22, 48, 235);
    SDL_RenderFillRect(renderer, &page);
    SDL_SetRenderDrawColor(renderer, 255, 190, 40, 255);
    SDL_RenderRect(renderer, &page);
    if (netOpen) {
        netPageDraw(renderer);
        return;
    }
    if (gridOpen) {
        gridDraw(renderer);
        return;
    }
    if (listOpen) {
        listDraw(renderer);
        return;
    }
    text(renderer, LEFT + 14, TOP + 14, splitOpen ? "SPLIT SCREEN" : "MORE OPTIONS");
    for (i = first; i < first + count; i++) {
        float y = FIRST_ROW + (i - first) * ROW_H;
        std::string value;

        if (i == row) {
            SDL_FRect bar = {LEFT + 6, y, RIGHT - LEFT - 12, ROW_H - 1};

            SDL_SetRenderDrawColor(renderer, 200, 40, 30, 255);
            SDL_RenderFillRect(renderer, &bar);
        }
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        text(renderer, LEFT + 14, y + 2, rows[i].label);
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
        text(renderer, RIGHT - 14 - textWidth(value.c_str()), y + 2, value.c_str());
    }
    if (row != ROW_EXPORT && row != ROW_MUSIC)
        exportText.clear();
    help = !exportText.empty() ? exportText.c_str() : saveFailed ? "Could not write hwmr.ini." :
           rows[row].name && optionFixed(rows[row].name) ? "* Set on the command line, so it comes back next time." : rows[row].help;
    SDL_SetRenderDrawColor(renderer, 255, 190, 40, 255);
    SDL_SetRenderScale(renderer, 1, 1);
    SDL_RenderDebugText(renderer, LEFT + 14, FIRST_ROW + count * ROW_H + 8, help);
    SDL_SetRenderDrawColor(renderer, 180, 190, 220, 255);
    if (!exportText.empty() && !exportFolder.empty()) {
        size_t most = (RIGHT - LEFT - 28) / SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE;

        small(renderer, LEFT + 14, BOTTOM - 18, exportFolder.size() <= most ? exportFolder : ".." + exportFolder.substr(exportFolder.size() - most + 2));
        return;
    }
    small(renderer, LEFT + 14, BOTTOM - 18, joystickCount ? "D-pad: select, change   " + gamepadText(SDL_GAMEPAD_BUTTON_SOUTH) + ": next   " +
          gamepadText(SDL_GAMEPAD_BUTTON_EAST) + (splitOpen ? ": back" : ": close") :
          std::string("Arrows: select, change   Enter: next   Esc: ") + (splitOpen ? "back" : "close"));
}
