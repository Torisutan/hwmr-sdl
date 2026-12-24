/* Getting the files and the music of the game, see setup.cpp. */
#ifndef SETUP_H
#define SETUP_H

#include <string>

std::string dataMissing(const std::string &folder);     /* the first file that the game can't do without; empty = all are there */
std::string setupFolder(void);                  /* where the files are copied to */
bool setupImage(const std::string &path, std::string *error);   /* copies them from an image, without asking anything */
bool setupAsk(const std::string &why);          /* asks the player where they are; ends the program if they do not want to; false = no question can be shown */
std::string setupMusic(void);                   /* asks for the music only; returns what became of it, for the options page */

#endif
