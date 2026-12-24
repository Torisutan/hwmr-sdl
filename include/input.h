/* Keyboard, mouse and joysticks, read once per frame and turned into PlayStation pad buttons. */
#ifndef INPUT_H
#define INPUT_H

#include "libgpu.h"
#include "settings.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Buttons of a pad, as in PsyQ's libetc.h. */
#define PADLup      (1 << 12)
#define PADLdown    (1 << 14)
#define PADRup      (1 << 4)
#define PADRdown    (1 << 6)
#define PADRleft    (1 << 7)
#define PADRright   (1 << 5)

#define PAD_CLOSED 2    /* values of Pad.state */
#define PAD_OPEN 3

typedef struct {
    short state;
    int buttons;            /* 04 PADRup and so on */
    short x;                /* 08 axes, -32768 to 32767, or the movement of the mouse */
    short y;
    struct InputDevice *device;     /* 0c joystick */
} Pad;

typedef struct {
    short x, y;
} MousePos;

extern Pad pads[PLAYERS];
extern u_char keys[256];
extern u_char keysPressed[256];
extern int joystickCount;

int inputInit(void);
int joysticksFind(void);
int joystickOpen(int joystick, int pad);
int joystickClose(int pad);
void mouseNextFrame(void);
int inputRead(void);
int inputExit(void);
void padRumble(int pad, int strength, int time);      /* 0 to 255, and ms; with the option "rumble" */

extern short mouseX, mouseY;
extern MousePos mousePosBefore, mouseMove;
extern int mouseLeft, mouseLeftBefore;
extern int mouseRight, mouseRightBefore;

/* What happens on the devices, from the main loop or from a script. */
union SDL_Event;
void inputEvent(const union SDL_Event *event);
void inputKey(int key, int down);           /* DIK_ code */
void inputMouse(int x, int y, int moveX, int moveY);
void inputButton(int button, int down);     /* 0 = left, 1 = right, 2 = middle */
void inputRelease(void);                    /* everything, when the window is left */

#ifdef __cplusplus
}
#endif

#endif
