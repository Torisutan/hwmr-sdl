/* Races over the network. See net.cpp and netpage.cpp. */
#ifndef NET_H
#define NET_H

#include <string>
#include <vector>
#include "settings.h"

struct SDL_Renderer;

#define NET_PORT 27515
#define NET_NAME 15             /* letters */

typedef struct {
    bool used;
    std::string name;           /* never empty */
    int kind;                   /* of car */
    int ping;                   /* ms */
    bool racing;                /* not back from the race yet */
} NetPlayer;

typedef struct {
    NetPlayer players[PLAYERS]; /* the first one is the host */
    int slot;                   /* ours */
    int world, level, mode, opponents;  /* as in Settings, with the world as the menu has it */
    int tries;                  /* left in the championship */
    bool running;               /* a race */
} NetLobby;

typedef struct {
    std::string name, address;
    int players;
    bool running, other;        /* other: of another version */
    unsigned id;                /* one game can be found at more than one address */
} NetGame;

enum { NET_OFF, NET_SEARCH, NET_JOIN, NET_LOBBY };

int netState(void);
bool netOn(void);               /* NET_JOIN or NET_LOBBY: the game has to go on without the focus */
bool netHosting(void);
void netPoll(void);             /* as often as possible */
void netSearch(void);           /* looks for games in the local network until something else is begun */
const std::vector<NetGame> &netGames(void);
void netHost(void);
void netJoin(const char *address);
void netClose(void);
extern std::string netMessage;  /* what went wrong, for the page */
std::string netName(const std::string &name);           /* without letters that can not be shown, and not too long */

/* The lobby. All but the car only for the host. */
const NetLobby &netLobby(void);
void netKindStep(int way);
void netLevelStep(int way);
void netWorldStep(int way);
void netModeStep(int way);
void netOpponentsStep(int way);
int netMissing(void);           /* why the race can not start: 0 = it can, 1 = nobody else is there, 2 = somebody is not back yet */
void netStart(void);
bool netStarting(void);         /* the menu has to be left for the race */

/* For the game. A car is meant by its index, which changes when others are knocked out. */
bool netRace(void);
void netRaceInit(void);         /* before anything of the race is loaded */
void netRaceExit(void);         /* after all of it is gone */
bool netHold(void);             /* before each step: true = what the others do is not known yet, so nothing happens */
void netStep(void);             /* puts the pads of all players in the place of ours */
int netWait(void);              /* how long the step is to be shown, 163840 = one second */
int netView(void);              /* the car that is seen on this computer */
bool netGone(int car);          /* its player has left, the computer drives */
bool netAnyGone(void);
void netPlayerOut(int car);     /* before the cars behind it move up */
int netOpponents(void);
void netDraw(struct SDL_Renderer *renderer);

/* The page, from page.cpp. */
void netPageOpen(void);
bool netPageKeys(bool click, bool rightClick, bool moved);      /* false = it is closed */
void netPageDraw(struct SDL_Renderer *renderer);
void netPageText(const char *text);     /* typed */

#endif
