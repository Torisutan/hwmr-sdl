/* The page with the options of the port, over the menu of the game. Of the port, not of the original. */
#ifndef PAGE_H
#define PAGE_H

#include <SDL3/SDL.h>
#include <string>

void pageInput(void);           /* before the game's function: while the page is open the game gets no keys */
void pageInputEnd(void);        /* after it */
void pageDraw(SDL_Renderer *renderer);
void pageSave(void);            /* what was changed, to hwmr.ini */

void pageNetwork(void);        /* opens it with the page of netpage.cpp */

/* Of the page, in points of the menu's picture. */
#define LEFT 70
#define RIGHT 570
#define TOP 12
#define BOTTOM 456
#define FIRST_ROW 44
#define ROW_H 15

void text(SDL_Renderer *renderer, float x, float y, const char *line);
void small(SDL_Renderer *renderer, float x, float y, const std::string &line);
float textWidth(const char *line);      /* of text */

#endif
