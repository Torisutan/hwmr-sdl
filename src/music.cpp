/* The formats of music files: WAV always, OGG Vorbis if the library was there when the game was built. */
#include <SDL3/SDL.h>
#include "music.h"
#include "options.h"
#ifdef HAVE_VORBIS
#include <vorbis/vorbisfile.h>
#endif

class WavFile : public MusicFile {
public:
    WavFile() { io = NULL; left = 0; }
    ~WavFile() { if (io) SDL_CloseIO(io); }

    bool Open(const char *path)
    {
        Uint32 id, size;
        Uint16 format = 0, bits = 0, block, count = 0;
        Uint32 samples, bytes;

        io = SDL_IOFromFile(path, "rb");
        if (!io || !SDL_ReadU32LE(io, &id) || id != 0x46464952 || !SDL_ReadU32LE(io, &size) || !SDL_ReadU32LE(io, &id) || id != 0x45564157)
            return false;
        while (SDL_ReadU32LE(io, &id) && SDL_ReadU32LE(io, &size)) {
            if (id == 0x20746d66 && size >= 16) {
                SDL_ReadU16LE(io, &format);
                SDL_ReadU16LE(io, &count);
                SDL_ReadU32LE(io, &samples);
                SDL_ReadU32LE(io, &bytes);
                SDL_ReadU16LE(io, &block);
                SDL_ReadU16LE(io, &bits);
                rate = samples;
                channels = count;
                size -= 16;
            } else if (id == 0x61746164) {
                left = size;
                return (format == 1 || format == 0xfffe) && bits == 16 && (channels == 1 || channels == 2) && rate > 0;
            }
            if (SDL_SeekIO(io, size + (size & 1), SDL_IO_SEEK_CUR) < 0)
                break;
        }
        return false;
    }

    int Read(short *samples, int frames)
    {
        Uint32 bytes = SDL_min((Uint32)frames * 2 * channels, left);
        int got = (int)SDL_ReadIO(io, samples, bytes) / (2 * channels);
        int i;

        left -= got * 2 * channels;
        if (channels == 1)
            for (i = got - 1; i >= 0; i--)
                samples[i * 2] = samples[i * 2 + 1] = samples[i];
#if SDL_BYTEORDER == SDL_BIG_ENDIAN
        for (i = 0; i < got * 2; i++)
            samples[i] = SDL_Swap16LE(samples[i]);
#endif
        return got;
    }

    SDL_IOStream *io;
    int channels;
    Uint32 left;
};

#ifdef HAVE_VORBIS
class OggFile : public MusicFile {
public:
    OggFile() { open = false; }
    ~OggFile() { if (open) ov_clear(&file); }

    bool Open(const char *path)
    {
        FILE *io = pathOpen(path, "rb");

        open = io && ov_open_callbacks(io, &file, NULL, 0, OV_CALLBACKS_DEFAULT) == 0;
        if (io && !open)
            fclose(io);
        if (!open)
            return false;
        rate = (int)ov_info(&file, -1)->rate;
        channels = ov_info(&file, -1)->channels;
        return channels == 1 || channels == 2;
    }

    int Read(short *samples, int frames)
    {
        int section, i;
        long got;

        do
            got = ov_read(&file, (char *)samples, frames * 2 * channels, SDL_BYTEORDER == SDL_BIG_ENDIAN, 2, 1, &section);
        while (got == OV_HOLE);
        if (got <= 0)
            return 0;
        got /= 2 * channels;
        if (channels == 1)
            for (i = (int)got - 1; i >= 0; i--)
                samples[i * 2] = samples[i * 2 + 1] = samples[i];
        return (int)got;
    }

    OggVorbis_File file;
    bool open;
    int channels;
};
#endif

bool musicKnows(const char *type)
{
#ifdef HAVE_VORBIS
    if (!SDL_strcasecmp(type, ".ogg"))
        return true;
#endif
    return !SDL_strcasecmp(type, ".wav");
}

template <class T> static MusicFile *openAs(const char *path)
{
    T *file = new T;

    if (file->Open(path))
        return file;
    delete file;
    SDL_Log("%s can not be played", path);
    return NULL;
}

MusicFile *musicOpen(const char *path)
{
    const char *type = SDL_strrchr(path, '.');

#ifdef HAVE_VORBIS
    if (type && !SDL_strcasecmp(type, ".ogg"))
        return openAs<OggFile>(path);
#endif
    if (type && !SDL_strcasecmp(type, ".wav"))
        return openAs<WavFile>(path);
    return NULL;
}
