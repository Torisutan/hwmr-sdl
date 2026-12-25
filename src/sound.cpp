/* Sounds; louder and more to one side according to the place of the source. All names are inferred. */
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <SDL3/SDL.h>
#include "settings.h"
#include "sound.h"
extern "C" {
#include "object.h"
}

SoundData *soundRead(const char *file);

#define SILENT -10000

/* For each kind of car: the sound when an extra push starts, and the two of the engine. */
// GLOBAL: HOTWHEELS 0x004677d8
short pushSounds[7] = {25, 28, 31, 34, 37, 40, 43};
// GLOBAL: HOTWHEELS 0x004677e8
EngineSounds engineSounds[7] = {
    {23, 24}, {26, 27}, {29, 30}, {32, 33}, {35, 36}, {38, 39}, {41, 42},
};
// GLOBAL: HOTWHEELS 0x004736f8
SoundPlayer soundPlayer;
// GLOBAL: HOTWHEELS 0x00473568
Sound *sounds[100];

// FUNCTION: HOTWHEELS 0x0044efd0
bool SoundPlayer::Init()
{
    soundOpen();
    count = 0;
    ready = true;
    return true;
}

// FUNCTION: HOTWHEELS 0x0044f0d0
void SoundPlayer::Release()
{
    soundClose();
}

// FUNCTION: HOTWHEELS 0x0044f0f0
Sound *SoundPlayer::Load(char *file)
{
    SoundData *data;

    if (!ready)
        return NULL;
    data = soundRead(file);
    if (!data)
        return NULL;
    return new Sound(new SoundBuffer(data));
}

/* The same samples once more, to play them twice at a time. */
// FUNCTION: HOTWHEELS 0x0044f260
Sound *SoundPlayer::Copy(Sound *sound)
{
    if (ready && sound)
        return new Sound(new SoundBuffer(sound->Buffer()->data));
    return NULL;
}

// FUNCTION: HOTWHEELS 0x0044f2d0
void SoundPlayer::StopAll()
{
    int i;

    if (ready) {
        for (i = 0; i < count; i++) {
            if (list[i]) {
                if (list[i]->copy == true)
                    Free(list[i]);
                Remove(i);
            }
        }
    }
}

// FUNCTION: HOTWHEELS 0x0044f390
void SoundPlayer::Free(Sound *sound)
{
    if (ready && sound) {
        sound->Stop();
        delete sound;
    }
}

// FUNCTION: HOTWHEELS 0x0044f3e0
void SoundPlayer::Exit()
{
    if (ready)
        count = 0;
}

/* Take out what has ended, work out how loud the rest is, and start what is new; if there are too many, stop the most quiet. */
// FUNCTION: HOTWHEELS 0x0044f400
void SoundPlayer::Step(short most, Object *const *cameras, int cameraCount)
{
    int i, j, x, y, z, pan;
    Vec3 d;                 /* from the camera to the source */
    short silent;
    Sound *sound;

    if (!ready)
        return;
    for (i = 0; i < count; i++) {
        if (list[i]) {
            list[i]->Buffer()->GetStatus(&list[i]->status);
            if (!(list[i]->status & SOUND_PLAYING) && !list[i]->starting && !list[i]->loop) {
                if (list[i]->copy == true)
                    Free(list[i]);
                Remove(i);
            }
        }
    }
    for (i = 0; cameraCount && i < count; i++) {
        int volumes[PLAYERS], xs[PLAYERS], loudest = SILENT, all = 0;

        if (!list[i] || !list[i]->source)
            continue;
        for (j = 0; j < cameraCount; j++) {
            const short (*rot)[3] = cameras[j]->coord->rot.m;

            d.vx = list[i]->source->coord->pos.vx - cameras[j]->coord->pos.vx;
            d.vy = list[i]->source->coord->pos.vy - cameras[j]->coord->pos.vy;
            d.vz = list[i]->source->coord->pos.vz - cameras[j]->coord->pos.vz;
            x = (rot[0][0] * d.vx + rot[1][0] * d.vy + rot[2][0] * d.vz) >> 14;
            y = (rot[0][1] * d.vx + rot[1][1] * d.vy + rot[2][1] * d.vz) >> 14;
            z = (rot[0][2] * d.vx + rot[1][2] * d.vy + rot[2][2] * d.vz) >> 14;
            volumes[j] = -abs(FTOI(sqrt(z * z + y * y + x * x)));
            if (volumes[j] < SILENT)
                volumes[j] = SILENT;
            xs[j] = x;
            loudest = SDL_max(loudest, volumes[j]);
            volumes[j] += 10000;
            all += volumes[j];
        }
        list[i]->heard = SDL_clamp(list[i]->volume / 2 + loudest, SILENT, 0);
        list[i]->Buffer()->SetVolume(list[i]->heard);
        if (all > 0) {
            pan = 0;
            for (j = 0; j < cameraCount; j++)
                pan += xs[j] * volumes[j] / all;
            list[i]->Buffer()->SetPan(SDL_clamp(pan, -10000, 10000));
        }
    }
    for (i = 0; i < count; i++) {
        for (j = i + 1; j < count; j++) {
            if (list[i]->heard > list[j]->heard) {
                sound = list[i];
                list[i] = list[j];
                list[j] = sound;
            }
        }
    }
    silent = count - most;
    if (silent < 0)
        silent = 0;
    for (i = 0; i < silent; i++) {
        list[i]->Buffer()->Stop();
        if (!list[i]->loop)
            list[i]->playing = false;
    }
    for (i = silent; i < count; i++) {
        if (list[i]->loop == 1 || list[i]->starting == true) {
            list[i]->starting = false;
            list[i]->Start();
        }
    }
}

// FUNCTION: HOTWHEELS 0x0044f990
void SoundPlayer::Stop(Sound *sound)
{
    if (ready && sound)
        sound->Stop();
}

// FUNCTION: HOTWHEELS 0x0044f9d0
extern "C" void soundPlay(Object *source, int number, int volume, int rate, int loop)
{
    soundPlayer.Play(source, sounds[number], volume, rate, loop);
}

// FUNCTION: HOTWHEELS 0x0044fa00
void SoundPlayer::Play(Object *source, Sound *sound, int volume, int rate, char loop)
{
    if (ready && sound && count < MAX_PLAYING) {
        if (sound->playing == true) {
            if (loop == 1)
                return;
            sound = Copy(sound);
            sound->copy = true;
        }
        list[count] = sound;
        count++;
        sound->starting = true;
        sound->playing = true;
        sound->loop = loop;
        sound->source = source;
        sound->Buffer()->SetCurrentPosition(0);
        sound->Buffer()->SetFrequency(rate);
        sound->SetVolume(volume);
        sound->SetPan(0);
    }
}

// FUNCTION: HOTWHEELS 0x0044fb30
void Sound::SetRate(int rate)
{
    if (soundPlayer.ready && buffer)
        buffer->SetFrequency(rate);
}

// FUNCTION: HOTWHEELS 0x0044fb50
void Sound::SetPan(int pan)
{
    if (soundPlayer.ready && buffer)
        buffer->SetPan(pan);
}

/* Without a source it is set at once and 3 dB lower, else with the next step. */
// FUNCTION: HOTWHEELS 0x0044fb70
void Sound::SetVolume(int volume)
{
    if (soundPlayer.ready && buffer) {
        if (!source) {
            volume -= 300;
            if (volume > 0)
                volume = 0;
            else if (volume < SILENT)
                volume = SILENT;
            buffer->SetVolume(volume);
            heard = volume;
        } else {
            if (volume > 0)
                volume = 0;
            else if (volume < SILENT)
                volume = SILENT;
            this->volume = volume;
        }
    }
}

// FUNCTION: HOTWHEELS 0x0044fbf0
SoundBuffer *Sound::Buffer()
{
    if (!soundPlayer.ready)
        return NULL;
    return buffer;
}

// FUNCTION: HOTWHEELS 0x0044fc00
int Sound::Start()
{
    if (!soundPlayer.ready)
        return 0;
    buffer->Play(loop != 0);
    return 0;
}

// FUNCTION: HOTWHEELS 0x0044fc30
SoundPlayer::~SoundPlayer()
{
}

// FUNCTION: HOTWHEELS 0x0044fc40
SoundPlayer::SoundPlayer()
{
    ready = false;
}
