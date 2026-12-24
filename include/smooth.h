/* The option "smooth": pictures between the steps of a race. */
#ifndef SMOOTH_H
#define SMOOTH_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

extern int smoothPicture;       /* a picture between two steps is drawn: nothing may move on */

void smoothDisplay(void);
void smoothStep(void);
void viewsFill(void);           /* the ordering tables of all views, after the callbacks */

#ifdef __cplusplus
}

bool smoothOn(void);
void smoothReset(void);
bool smoothWait(int64_t *stepBegan, int64_t length);      /* false: wait as always */
#endif

#endif
