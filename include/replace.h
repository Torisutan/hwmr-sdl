/* Textures of the user in place of those of the game: PNG files in the folder "textures" of the user's folder. */
#ifndef REPLACE_H
#define REPLACE_H

#include <SDL3/SDL.h>
#include <string>
#include "texture.h"

void colorTable(const Color *colors, bool transparent, uint32_t *table);       /* ARGB; alpha is 0 where nothing is drawn */

void replaceNewPage(int id);            /* nothing is on it yet */
void replaceAdd(int id, const u_char *pixels, const Color *colors, bool transparent, int x, int y, int w, int h);      /* what was just put on a page */
int replacePage(int id, const uint32_t *page, int most, uint32_t **data);      /* The page with the user's textures. Returns how many times larger
                                                                                   it is, 0 = there are none; the data is for free() */

int texturesExport(std::string *folder);        /* all textures of the races as PNG files; how many there are, -1 = failed */

#endif
