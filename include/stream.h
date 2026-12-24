/* The game keeps its settings and records as text with C++ streams. */
#ifndef STREAM_H
#define STREAM_H

#include <fstream>
#include "port.h"

inline void streamOpen(std::ifstream &file, const char *name)
{
    char *path = portPath(name, 0);

    if (path)
        file.open(path);
    else
        file.setstate(std::ios::failbit);
    free(path);
}

inline void streamOpen(std::ofstream &file, const char *name)
{
    char *path = portPath(name, 1);

    file.open(path);
    free(path);
}

#endif
