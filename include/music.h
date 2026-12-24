/* Reading music files piece by piece. */
#ifndef MUSIC_H
#define MUSIC_H

class MusicFile {
public:
    virtual ~MusicFile() {}
    virtual int Read(short *samples, int frames) = 0;       /* two channels; returns the frames, 0 at the end */

    int rate;
};

bool musicKnows(const char *type);          /* ".ogg" and so on */
MusicFile *musicOpen(const char *path);     /* 0 = it can not be read */

#endif
