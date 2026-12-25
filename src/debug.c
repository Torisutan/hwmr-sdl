/* Messages for the developers; everything is empty in the finished game. Names inferred. */
#include <stdio.h>
#include <string.h>
#include "port.h"

int fixBugs;

/* The option "view-distance". */
int viewAll;
int debugLog;       /* not in the original: the option --log */

// FUNCTION: HOTWHEELS 0x004484e0
void debugOpen(char *file)
{
}

// FUNCTION: HOTWHEELS 0x004484f0
void debugReady(void)
{
}

// FUNCTION: HOTWHEELS 0x00448510
void logPrint(const char *title, const char *text)
{
    if (debugLog)
        fprintf(stderr, "%s: %s\n", title ? title : "", text ? text : "");
    if (!title || strcmp(title, "gameUpdate"))      /* that comes several times in every frame */
        portLog(title ? title : "", text ? text : "");
}

// FUNCTION: HOTWHEELS 0x00448520
void debugClose(void)
{
}

/* Called once in every frame, before clockStep; the result is not used. */
// FUNCTION: HOTWHEELS 0x00448530
double debugTime(void)
{
    return 0.0;
}
