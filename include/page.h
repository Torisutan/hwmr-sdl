/* The page with the options of the port, over the menu of the game. Of the port, not of the original. */
#ifndef PAGE_H
#define PAGE_H

#include <SDL3/SDL.h>

void pageInput(void);           /* before the game's function: while the page is open the game gets no keys */
void pageInputEnd(void);        /* after it */
void pageDraw(SDL_Renderer *renderer);
void pageSave(void);            /* what was changed, to hwmr.ini */

#endif
