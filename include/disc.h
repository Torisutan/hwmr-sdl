/* Where the files and the music of the game can come from: a folder, an image of the CD, or the CD itself. */
#ifndef DISC_H
#define DISC_H

#include <SDL3/SDL.h>
#include <string>
#include <vector>
#include "music.h"

/* A file or folder in one of these. */
typedef struct {
    std::string name;
    bool folder;
    int64_t size;
    uint32_t sector;            /* on a CD */
    std::string path;           /* on the computer */
} Item;

class Source {
public:
    virtual ~Source() {}
    virtual bool Root(Item *item) = 0;                  /* false = there is no file system that we know */
    virtual void List(const Item &folder, std::vector<Item> *items) = 0;
    virtual bool Read(const Item &file, int64_t at, void *data, int size) = 0;
    virtual bool HasTrack(int number) { return false; }         /* audio, by the numbers of the CD */
    virtual MusicFile *Track(int number) { return NULL; }       /* must be deleted before the source */
    virtual bool HasTracks() { return false; }          /* it is known which tracks there are, even if none has audio */
};

bool isFolder(const std::string &path);
bool isImage(const std::string &path);          /* by the end of its name */
Source *imageOpen(const std::string &path, std::string *error);         /* .cue, .ccd, .iso, .bin, .img, .mdf */
Source *folderOpen(const std::string &path);
Source *driveOpen(const std::string &path);     /* the audio tracks of the CD that this folder belongs to; 0 = it is not on one */

#endif
