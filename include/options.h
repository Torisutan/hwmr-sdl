/* Options of the port: from hwmr.ini in the user's folder, then from the command line. README.md describes them. */
#ifndef OPTIONS_H
#define OPTIONS_H

#include <SDL3/SDL.h>
#include <string>
#include "port.h"

typedef struct {
    bool window;                /* not the whole screen */
    int hardware;               /* which renderer the game begins with: 1 = hardware, 0 = software, -1 = as chosen in the menu */
    int windowWidth, windowHeight;
    int vsync;
    char renderer[32];          /* of SDL; empty = the best one */
    SDL_ScaleMode scaleMode;    /* how the software renderer's picture is enlarged */
    int scale;                  /* pixels for one of the game with the hardware renderer; 0 = as many as fit */
    int antialias;              /* 0, 2 or 4: how many times finer it is drawn in each direction, against jagged edges */
    bool perspective;           /* right perspective of textures with the hardware renderer */
    float aspect;               /* width / height of the picture in a race, or one of these: */
#define ASPECT_ORIGINAL 0
#define ASPECT_SCREEN -1        /* as the window */
    bool textures;              /* those of the user, with the hardware renderer; see replace.cpp */
    bool exportTextures;        /* write those of the game, and end */
    bool smooth;                /* pictures between the steps of a race, with the hardware renderer */
    bool rumble;                /* of gamepads */
    int rumbleStrength;         /* percent, as the next three */
    int deadZone;               /* of a stick: what does not count yet */
    int stickSteering;          /* 100 = the wheels are fully turned when the stick is */
    int mouseSteering;
    int opponents;              /* in a single race: 0 to 3; with two players at most 2 */
    int players;                /* in split screen: 2 to 4 */
    bool gamepads[2];           /* players 3 and 4 have one; their keys work anyway */
    int kinds[2];               /* .. and their cars as chosen in the menu, -1 = not yet */
    bool ghost;                 /* see ghost.cpp */
    bool network;               /* the entry in the main menu */
    std::string name;           /* of the player, for the others */
    std::string address;        /* the last one that was typed */
    int port;
    int host;                   /* begin as a host, 2 to 4: and start the first race when there are so many players */
    std::string join;           /* begin in the game at this address */
    int soundVolume;            /* percent */
    int musicVolume;
    char data[1024];            /* the folder that contains DATA */
    char user[1024];            /* where the game writes */
    char music[1024];           /* folder with the tracks of the CD; empty = music beside DATA or in the user's folder */

    char replay[1024];          /* a file to be shown at the start */

    /* for tests */
    bool headless;              /* no window, no sound */
    bool scripted;              /* the clock goes on by a fixed step in each frame */
    bool paced;                 /* .. but as fast as a real one */
    int step;                   /* of that clock, in units of 1/163840 s */
    unsigned seed;              /* of the random numbers; 0 = from the clock */
    char script[1024];
    char record[1024];
    char hash[1024];            /* a line for each frame */
} Options;

extern Options options;

extern bool soundMuted;         /* while a replay is paused */

#define EXIT_NO_DATA 20         /* the program's result if the files of the game are not there; recomplauncher.json explains it to the player */

extern bool launched;           /* by RecompLauncher or another program that knows recomplauncher.json */

void optionsRead(int argc, char **argv);
bool optionSet(const char *name, const char *value);        /* false if there is no such option */
std::string optionGet(const char *name);                    /* only those of the page, see page.cpp */
bool optionFixed(const char *name);                         /* it stands on the command line, which overrides hwmr.ini */
void kindSave(int player, int kind);                        /* the car of player 3 or 4, from 2 */
bool optionSave(const char *name, const char *value);       /* to hwmr.ini; the rest of the file stays as it is */
bool fileBelow(const std::string &folder, const char *name);      /* in any case */
FILE *pathOpen(const char *path, const char *mode);         /* the path in UTF-8, as all of ours are */
void portStart(void);               /* finds the folders, opens the script */
void portFrameBegin(void);          /* before the input is read */
bool portFrameEnd(void);            /* after the frame; false = the script ends the game */
void portStop(void);

#endif
