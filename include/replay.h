/* Replays of races, and the ghost of the best one. See replay.cpp and ghost.cpp. */
#ifndef REPLAY_H
#define REPLAY_H

#include <stdint.h>
#include <string>

struct SDL_Renderer;

/* For the game. */
void replayRaceInit(void);              /* before anything of the race is loaded */
void replayRaceEnd(void);               /* while its cars are still there */
void replayRaceExit(void);              /* after all of it is gone */
bool replayHold(void);                  /* before each step: true = the replay is paused, so nothing happens */
void replayStep(void);                  /* when the time of the step and the pads are known: keeps them, or puts others in their place */
void replayWatch(void);                 /* before the cameras move */
int replayWait(void);                   /* how long the step is to be shown, 163840 = one second */
bool replaySkip(void);                  /* a picture that need not be shown, because the replay runs fast */
bool replayOn(void);                    /* a replay is shown */
bool replayOther(void);                 /* .. and seen from behind another car than the player's */
int replayOpponents(void);              /* cars of the computer in a single race, at most */
void replayDraw(struct SDL_Renderer *renderer);

/* For the page with the list: races since the game was started, then the files. */
void replaysFind(void);
int replayCount(void);
std::string replayText(int i);
bool replaySaved(int i);
bool replaySave(int i);
bool replayDelete(int i);
void replayBegin(int i);                /* in place of the next race */
bool replayBeginFile(const char *path);
bool replayWentWrong(void);             /* the last one did not run as it was recorded */

std::string userFolder(const char *name);       /* in the user's folder */
extern const char *const trackNames[3];         /* by Settings.world as the menu has it */
extern const char *const levelNames[3];
extern const char *const carNames[];    /* by kind */

void ghostRaceInit(void);
void ghostStep(void);                   /* after the cars have moved */

#endif
