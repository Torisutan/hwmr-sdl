/* Music. The original played the audio tracks of its CD; here they are files called track02 to track05, as the CD numbers them. */
#include <SDL3/SDL.h>
#include <math.h>
#include <string>
#include "options.h"
#include "sound.h"
extern "C" {
#include "car.h"
#include "object.h"
#include "camera.h"
#include "texture.h"
}
#include "race.h"
#include "music.h"
#include "disc.h"

// GLOBAL: HOTWHEELS 0x004739d8
CdPlayer cdPlayer;

static MusicFile *music;            /* the open track */
static SDL_AudioStream *convert;    /* from its rate to that of the mixer */
static bool playing;
static bool ended;

static std::string trackPath(int number)
{
    static const char *const types[] = {".ogg", ".wav", ".flac", ".mp3"};
    std::string folders[4];
    char name[32];
    size_t i, j;

    if (options.music[0])
        folders[0] = options.music;
    folders[1] = std::string(options.user) + "/music";
    folders[2] = std::string(options.data) + "/music";
    folders[3] = std::string(options.data) + "/MUSIC";
    SDL_snprintf(name, sizeof(name), "/track%02d", number);
    for (i = 0; i < 4; i++) {
        for (j = 0; j < SDL_arraysize(types) && !folders[i].empty(); j++) {
            std::string path = folders[i] + name + types[j];

            if (musicKnows(types[j]) && SDL_GetPathInfo(path.c_str(), NULL))
                return path;
        }
    }
    return "";
}

/* The option "music" can also name an image of the CD. It is played from there. */
static MusicFile *trackOpen(int number)
{
    static Source *image;
    static bool tried;
    std::string path, error;

    if (options.music[0] && isImage(options.music) && !isFolder(options.music)) {
        if (!tried) {
            image = imageOpen(options.music, &error);
            if (!image)
                SDL_Log("%s", error.c_str());
        }
        tried = true;
        if (image && image->HasTrack(number))
            return image->Track(number);
    }
    path = trackPath(number);
    return path.empty() ? NULL : musicOpen(path.c_str());
}

static void trackClose(void)
{
    MusicFile *old;
    SDL_AudioStream *oldConvert;

    soundLock();
    old = music;
    oldConvert = convert;
    music = NULL;
    convert = NULL;
    playing = false;
    ended = false;
    soundUnlock();
    delete old;
    if (oldConvert)
        SDL_DestroyAudioStream(oldConvert);
}

// FUNCTION: HOTWHEELS 0x0044e690
bool CdPlayer::Open()
{
    track = -1;
    paused = false;
    time = 0;
    return true;
}

// FUNCTION: HOTWHEELS 0x0044e710
bool CdPlayer::Close()
{
    trackClose();
    return true;
}

/* There is new music. */
void CdPlayer::Again()
{
    if (track != -1)
        Play(track);
}

/* -1 = go on after a pause. */
// FUNCTION: HOTWHEELS 0x0044e750
bool CdPlayer::Play(short number)
{
    if (number != -1)
        track = number;
    if (track == -1)
        return false;
    if (number == -1) {
        paused = false;
        soundLock();
        playing = music != NULL;
        soundUnlock();
        return true;
    }
    paused = false;
    trackClose();
    if (!options.headless) {
        MusicFile *file = trackOpen(track + 1);

        if (file) {
            SDL_AudioSpec from = {SDL_AUDIO_S16, 2, file->rate}, to = {SDL_AUDIO_F32, 2, 44100};
            SDL_AudioStream *stream = SDL_CreateAudioStream(&from, &to);

            soundLock();
            music = file;
            convert = stream;
            playing = true;
            soundUnlock();
        }
    }
    return true;
}

// FUNCTION: HOTWHEELS 0x0044e8d0
bool CdPlayer::Pause()
{
    soundLock();
    playing = false;
    soundUnlock();
    paused = true;
    return true;
}

// FUNCTION: HOTWHEELS 0x0044e900
bool CdPlayer::Stop()
{
    trackClose();
    paused = false;
    return true;
}

/* Three seconds after the last time: start the track again when it has ended. */
// FUNCTION: HOTWHEELS 0x0044e930
bool CdPlayer::Step(int step)
{
    time += step;
    if (time < 0x78000)
        return false;
    time = 0;
    if (ended)
        Play(track);
    return true;
}

/* Called by the mixer. */
void musicMix(float *out, int frames)
{
    float volume = options.musicVolume / 100.0f;
    float part[512 * 2];
    int i, got, bytes;

    if (!playing || !music || !convert)
        return;
    while (frames > 0) {
        bytes = SDL_min(frames, 512) * 2 * (int)sizeof(float);
        while (SDL_GetAudioStreamAvailable(convert) < bytes && !ended) {
            short samples[1024 * 2];

            got = music->Read(samples, 1024);
            if (got > 0) {
                SDL_PutAudioStreamData(convert, samples, got * 2 * sizeof(short));
            } else {
                SDL_FlushAudioStream(convert);
                ended = true;
            }
        }
        got = SDL_GetAudioStreamData(convert, part, bytes) / (int)sizeof(float);
        if (got <= 0) {
            playing = false;
            return;
        }
        for (i = 0; i < got; i++)
            out[i] += part[i] * volume;
        out += got;
        frames -= got / 2;
    }
}
