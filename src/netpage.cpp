/* The page behind "Network" in the main menu: finding a game, and the lobby before a race. Of the port, not of the original. */
#include <SDL3/SDL.h>
#include <string>
#include <vector>
#include "dd.h"
#include "options.h"
extern "C" {
#include "car.h"
#include "object.h"
#include "camera.h"
#include "texture.h"
}
#include "input.h"
#include "race.h"
#include "menu.h"
#include "page.h"
#include "controls.h"
#include "replay.h"
#include "net.h"

#define GAMES_MAX 12            /* that are shown */
#define ADDRESS_MAX 60          /* letters */
#define PLAYERS_TOP (FIRST_ROW + 6)
#define LOBBY_TOP (PLAYERS_TOP + 6 * ROW_H)

enum { ROW_NAME, ROW_HOST, ROW_ADDRESS, ROW_GAME, ROW_BACK, ROW_CAR, ROW_MODE, ROW_TRACK, ROW_LEVEL, ROW_OPPONENTS, ROW_START, ROW_LEAVE };

typedef struct {
    int what, number;           /* number: of a game */
    std::string label, value;
    const char *help;
    bool steps;                 /* left and right change it */
} NetRow;

static const char *const modeNames[3] = {"Championship", "Single race", "Pursuit"};
static int row;
static int editing = -1;        /* ROW_NAME or ROW_ADDRESS */
static std::string typed;

static std::vector<NetRow> rowsNow(void)
{
    const NetLobby &lobby = netLobby();
    std::vector<NetRow> rows;
    size_t i;

    if (netState() == NET_LOBBY) {
        bool sets = netHosting() && !lobby.running;

        rows.push_back({ROW_CAR, 0, "Car", carNames[lobby.players[lobby.slot].kind], "Everyone needs a different car.", !lobby.running});
        rows.push_back({ROW_MODE, 0, "Race", modeNames[lobby.mode], "Pursuit: the last car is out after each lap.", sets});
        rows.push_back({ROW_TRACK, 0, "Track", trackNames[lobby.world], "In a championship you drive all three in order.", sets && lobby.mode});
        rows.push_back({ROW_LEVEL, 0, "Difficulty", levelNames[lobby.level], "You unlock harder ones by winning championships.", sets});
        if (lobby.mode == 1)
            rows.push_back({ROW_OPPONENTS, 0, "Computer cars", lobby.opponents ? std::to_string(lobby.opponents) : "None",
                            "At most. There are never more than 4 cars.", sets});
        if (netHosting())
            rows.push_back({ROW_START, 0, "Start the race", "", "", false});
        rows.push_back({ROW_LEAVE, 0, netHosting() ? "Close the game" : "Leave the game", "", "", false});
        return rows;
    }
    if (netState() == NET_JOIN) {
        rows.push_back({ROW_LEAVE, 0, "Cancel", "", "", false});
        return rows;
    }
    rows.push_back({ROW_NAME, 0, "Your name", options.name.empty() ? "-" : options.name, "Enter: change it.", false});
    rows.push_back({ROW_HOST, 0, "Host a game", "", "Over the internet, your router has to forward the port.", false});
    rows.push_back({ROW_ADDRESS, 0, "Join by address", options.address, "The host's IP address. Add :port if it isn't the usual one.", false});
    for (i = 0; i < netGames().size() && i < GAMES_MAX; i++) {
        const NetGame &game = netGames()[i];

        rows.push_back({ROW_GAME, (int)i, game.name, game.other ? "other version" : std::to_string(game.players) + "/4" + (game.running ? " racing" : ""),
                        "Enter: join.", false});
    }
    rows.push_back({ROW_BACK, 0, "Back", "", "", false});
    return rows;
}

void NetworkItem::Press()
{
    netPageOpen();
}

void netPageOpen()
{
    row = 0;
    editing = -1;
    if (netState() == NET_OFF)
        netSearch();
    pageNetwork();
}

/* ---- typing ---- */

static void editBegin(int what)
{
    editing = what;
    typed = what == ROW_NAME ? options.name : options.address;
    if (dd.window)
        SDL_StartTextInput(dd.window);
    menuSound(0);
}

static void editEnd(bool keep)
{
    int what = editing;

    editing = -1;
    if (dd.window)
        SDL_StopTextInput(dd.window);
    menuSound(0);
    if (!keep)
        return;
    if (what == ROW_NAME) {
        options.name = netName(typed);
        optionSave("name", options.name.c_str());
        return;
    }
    typed.erase(0, typed.find_first_not_of(' '));
    typed.erase(typed.find_last_not_of(' ') + 1);
    options.address = typed;
    if (typed.empty())
        return;
    optionSave("address", typed.c_str());
    netJoin(typed.c_str());
    row = 0;
}

void netPageText(const char *text)
{
    if (editing < 0)
        return;
    if (editing == ROW_NAME) {
        typed += text;
        if (SDL_utf8strlen(typed.c_str()) > NET_NAME)
            typed = netName(typed);
        return;
    }
    for (; *text && typed.size() < ADDRESS_MAX; text++)
        if (*text > 32 && *text < 127)
            typed += *text;
}

static void editKeys(void)
{
    if (keysPressed[DIK_RETURN] || keysPressed[DIK_NUMPADENTER])
        editEnd(true);
    else if (keysPressed[DIK_ESCAPE])
        editEnd(false);
    else if (keysPressed[DIK_BACK]) {
        while (!typed.empty() && (typed[typed.size() - 1] & 0xc0) == 0x80)      /* a letter can be more than one byte */
            typed.erase(typed.size() - 1);
        if (!typed.empty())
            typed.erase(typed.size() - 1);
    } else if (keysPressed[DIK_V] && (keys[DIK_LCONTROL] || keys[DIK_RCONTROL])) {
        char *text = SDL_GetClipboardText();

        if (text)
            netPageText(text);
        SDL_free(text);
    }
}

/* ---- the rows ---- */

static void rowStep(const NetRow &r, int way)
{
    if (!r.steps)
        return;
    if (r.what == ROW_CAR)
        netKindStep(way);
    else if (r.what == ROW_MODE)
        netModeStep(way);
    else if (r.what == ROW_TRACK)
        netWorldStep(way);
    else if (r.what == ROW_LEVEL)
        netLevelStep(way);
    else if (r.what == ROW_OPPONENTS)
        netOpponentsStep(way);
    menuSound(3);
}

/* False = the page is to be closed. */
static bool rowPress(const NetRow &r)
{
    switch (r.what) {
    case ROW_NAME:
    case ROW_ADDRESS:
        editBegin(r.what);
        break;
    case ROW_HOST:
        netHost();
        row = 0;
        menuSound(0);
        break;
    case ROW_GAME:
        netJoin(netGames()[r.number].address.c_str());
        row = 0;
        menuSound(0);
        break;
    case ROW_BACK:
        netClose();
        netMessage.clear();
        menuSound(0);
        return false;
    case ROW_LEAVE:
        netClose();
        netMessage.clear();
        netSearch();
        row = 0;
        menuSound(0);
        break;
    case ROW_START:
        if (netMissing())
            menuSound(4);
        else {
            netMessage.clear();
            netStart();
            menuSound(0);
        }
        break;
    default:
        rowStep(r, 1);
    }
    return true;
}

bool netPageKeys(bool click, bool rightClick, bool moved)
{
    static int stateBefore;
    std::vector<NetRow> rows;
    int over, top, count;

    if (netState() == NET_OFF)
        netSearch();            /* the game that we were in is gone */
    if (netState() != stateBefore) {
        stateBefore = netState();
        row = 0;
        if (editing >= 0)
            editEnd(false);
    }
    if (editing >= 0) {
        editKeys();
        return true;
    }
    rows = rowsNow();
    count = (int)rows.size();
    row = SDL_clamp(row, 0, count - 1);
    if (keysPressed[DIK_ESCAPE] || keysPressed[DIK_BACK])
        return rowPress(rows[count - 1]);
    if (keysPressed[DIK_UP] || keysPressed[DIK_DOWN]) {
        row = (row + (keysPressed[DIK_UP] ? count - 1 : 1)) % count;
        menuSound(1);
    }
    if (keysPressed[DIK_LEFT] || keysPressed[DIK_RIGHT])
        rowStep(rows[row], keysPressed[DIK_LEFT] ? -1 : 1);
    if (keysPressed[DIK_RETURN] || keysPressed[DIK_NUMPADENTER])
        return rowPress(rows[row]);
    top = netState() == NET_LOBBY ? LOBBY_TOP : FIRST_ROW;
    over = mouseX >= LEFT && mouseX < RIGHT && mouseY >= top ? (mouseY - top) / ROW_H : -1;
    if (over < 0 || over >= count)
        return true;
    if (moved || click || rightClick)
        row = over;
    if (click)
        return rowPress(rows[over]);
    if (rightClick)
        rowStep(rows[over], -1);
    return true;
}

/* ---- the picture ---- */

static void playersDraw(SDL_Renderer *renderer)
{
    const NetLobby &lobby = netLobby();
    int i;

    for (i = 0; i < PLAYERS; i++) {
        const NetPlayer &p = lobby.players[i];
        float y = (float)(PLAYERS_TOP + i * ROW_H);
        std::string line;

        if (!p.used) {
            SDL_SetRenderDrawColor(renderer, 110, 120, 150, 255);
            text(renderer, LEFT + 14, y, "-");
            continue;
        }
        if (i == lobby.slot)
            SDL_SetRenderDrawColor(renderer, 255, 190, 40, 255);
        else
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        text(renderer, LEFT + 14, y, p.name.c_str());
        text(renderer, LEFT + 14 + 17 * 12, y, carNames[p.kind]);
        line = p.racing ? "racing" : i == 0 ? "host" : std::to_string(p.ping) + " ms";
        small(renderer, (float)(RIGHT - 14 - (int)line.size() * SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE), y + 2, line);
    }
}

static std::string status(void)
{
    const NetLobby &lobby = netLobby();
    std::string line;

    if (!netMessage.empty())
        return netMessage;
    if (netState() == NET_JOIN)
        return "Connecting ...";
    if (netState() == NET_SEARCH)
        return netGames().empty() ? "Looking for games in your network ..." : "";
    if (netState() != NET_LOBBY)
        return "";
    if (lobby.mode == 0)
        line = "Race " + std::to_string(lobby.world + 1) + " of 3, " + std::to_string(lobby.tries) + (lobby.tries == 1 ? " try left. " : " tries left. ");
    if (lobby.running)
        return line + "The race is still running.";
    if (!netHosting())
        return line + "The host starts the race.";
    if (netMissing() == 1)
        return line + "Waiting for other players.";
    return line + (netMissing() ? "Somebody isn't back from the last race yet." : "Ready.");
}

void netPageDraw(SDL_Renderer *renderer)
{
    std::vector<NetRow> rows = rowsNow();
    bool inLobby = netState() == NET_LOBBY;
    int i, count = (int)rows.size(), top = inLobby ? LOBBY_TOP : FIRST_ROW, at = SDL_clamp(row, 0, count - 1);
    std::string help;

    text(renderer, LEFT + 14, TOP + 14, "NETWORK GAME");
    if (inLobby)
        playersDraw(renderer);
    for (i = 0; i < count; i++) {
        const NetRow &r = rows[i];
        float y = (float)(top + i * ROW_H);
        std::string value = r.value;

        if (i == at) {
            SDL_FRect bar = {LEFT + 6, y, RIGHT - LEFT - 12, ROW_H - 1};

            SDL_SetRenderDrawColor(renderer, 200, 40, 30, 255);
            SDL_RenderFillRect(renderer, &bar);
        }
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        text(renderer, LEFT + 14, y + 2, r.label.c_str());
        if (editing == r.what)
            value = typed + "_";
        else if (r.steps)
            value = "< " + value + " >";
        if (textWidth(value.c_str()) > 280)         /* a long address */
            small(renderer, RIGHT - 14 - textWidth(value.c_str()) * 2 / 3, y + 4, value);
        else
            text(renderer, RIGHT - 14 - textWidth(value.c_str()), y + 2, value.c_str());
    }
    SDL_SetRenderDrawColor(renderer, 255, 190, 40, 255);
    small(renderer, LEFT + 14, (float)(top + count * ROW_H + 10), status());
    SDL_SetRenderDrawColor(renderer, 180, 190, 220, 255);
    help = editing >= 0 ? "Enter: OK   Esc: cancel   Ctrl+V: paste" : rows[at].help;
    small(renderer, LEFT + 14, (float)(top + count * ROW_H + 26), help);
    if (netHosting())
        small(renderer, LEFT + 14, (float)(top + count * ROW_H + 42), "Port " + std::to_string(options.port) + " (UDP). Shows up by itself in your network.");
    small(renderer, LEFT + 14, BOTTOM - 18, joystickCount ? "D-pad: select, change   " + gamepadText(SDL_GAMEPAD_BUTTON_SOUTH) + ": next   " +
          gamepadText(SDL_GAMEPAD_BUTTON_EAST) + ": back" : "Arrows: select, change   Enter: next   Esc: back");
}
