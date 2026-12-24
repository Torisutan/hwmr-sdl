/* What the game needs from the system, in place of Windows and Visual C++. */
#ifndef PORT_H
#define PORT_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

/* 32 bits everywhere: the files, the primitives and the tables count on it. Some systems have a type of this name that is larger. */
#define u_long uint32_t

/* Visual C++ keeps the low 32 bits of a float that is too large for an int; the C standard leaves it open, and processors differ. */
#ifdef __cplusplus
extern "C"
#else
extern
#endif
int fixBugs;    /* option "fixes": repair bugs of the original; they are listed in BUGS.md */

#ifdef _MSC_VER
#define ALIGNED(n) __declspec(align(n))
#else
#define ALIGNED(n) __attribute__((aligned(n)))
#endif

/* A floating point number as an integer, as the original's compiler did it: the low half of a 64-bit number, 0 if it does not fit there or is
   not a number. Processors differ in what they make of those, so every conversion in the game has to go through here. */
static __inline int FTOI(double x)
{
    return x > -9.2e18 && x < 9.2e18 ? (int)(int64_t)x : 0;
}

#ifdef __cplusplus
extern "C" {
#endif

/* The option "view-distance": scenery is drawn however far away it is, not only up to where the original stopped. */
extern int viewAll;
#define VIEW_ALL_FAR 120000

/* Files. Names are those of the game: relative, with backslashes, in any case. Files are written to the user's folder, and looked for there
   before the folder of the game. */
FILE *portOpen(const char *name, const char *mode);
int portRemove(const char *name);
int portRename(const char *from, const char *to);
int portExists(const char *name);
char *portPath(const char *name, int write);        /* full name, to be given to free(); 0 = there is no such file */

/* Time. It stands still between frames when a script runs the game. */
uint32_t portMillis(void);
int64_t portClock(void);
int64_t portClockRate(void);
void portSleep(void);           /* about a millisecond, in a loop that waits */

/* The random numbers of Visual C++, 0 to 32767. */
int portRand(void);
void portSrand(unsigned seed);
extern uint32_t portRandState;

int portStricmp(const char *a, const char *b);
void portFatal(const char *title, const char *text);    /* shows a message and ends the program */
void portLog(const char *title, const char *text);      /* a line for the log file, if there is one */

#ifdef __cplusplus
}
#endif

/* Codes of the keys: those of DirectInput, which are the scan codes of a PC keyboard. */
enum {
    DIK_ESCAPE = 0x01, DIK_1, DIK_2, DIK_3, DIK_4, DIK_5, DIK_6, DIK_7, DIK_8, DIK_9, DIK_0, DIK_MINUS, DIK_EQUALS, DIK_BACK, DIK_TAB,
    DIK_Q, DIK_W, DIK_E, DIK_R, DIK_T, DIK_Y, DIK_U, DIK_I, DIK_O, DIK_P, DIK_LBRACKET, DIK_RBRACKET, DIK_RETURN, DIK_LCONTROL,
    DIK_A, DIK_S, DIK_D, DIK_F, DIK_G, DIK_H, DIK_J, DIK_K, DIK_L, DIK_SEMICOLON, DIK_APOSTROPHE, DIK_GRAVE, DIK_LSHIFT, DIK_BACKSLASH,
    DIK_Z, DIK_X, DIK_C, DIK_V, DIK_B, DIK_N, DIK_M, DIK_COMMA, DIK_PERIOD, DIK_SLASH, DIK_RSHIFT, DIK_MULTIPLY, DIK_LMENU, DIK_SPACE,
    DIK_CAPITAL, DIK_F1, DIK_F2, DIK_F3, DIK_F4, DIK_F5, DIK_F6, DIK_F7, DIK_F8, DIK_F9, DIK_F10, DIK_NUMLOCK, DIK_SCROLL,
    DIK_NUMPAD7, DIK_NUMPAD8, DIK_NUMPAD9, DIK_SUBTRACT, DIK_NUMPAD4, DIK_NUMPAD5, DIK_NUMPAD6, DIK_ADD, DIK_NUMPAD1, DIK_NUMPAD2,
    DIK_NUMPAD3, DIK_NUMPAD0, DIK_DECIMAL, DIK_OEM_102 = 0x56, DIK_F11, DIK_F12,
    DIK_NUMPADENTER = 0x9c, DIK_RCONTROL = 0x9d, DIK_DIVIDE = 0xb5, DIK_SYSRQ = 0xb7, DIK_RMENU = 0xb8, DIK_PAUSE = 0xc5,
    DIK_HOME = 0xc7, DIK_UP, DIK_PRIOR, DIK_LEFT = 0xcb, DIK_RIGHT = 0xcd, DIK_END = 0xcf, DIK_DOWN, DIK_NEXT, DIK_INSERT, DIK_DELETE,
    DIK_LWIN = 0xdb, DIK_RWIN, DIK_APPS
};

#endif
