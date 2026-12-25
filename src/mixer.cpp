/* Mixes the sounds and the music for SDL. In the original DirectSound did this. */
#include <SDL3/SDL.h>
#include <math.h>
#include "options.h"
#include "sound.h"

#define RATE 44100

static SDL_AudioStream *stream;
static SoundBuffer *buffers;

/* Gain of a volume of DirectSound. */
static float gainOf(int volume)
{
    return volume <= -10000 ? 0.0f : powf(10.0f, volume / 2000.0f);
}

void soundLock(void)
{
    if (stream)
        SDL_LockAudioStream(stream);
}

void soundUnlock(void)
{
    if (stream)
        SDL_UnlockAudioStream(stream);
}

static void mix(float *out, int frames)
{
    SoundBuffer *buffer;

    memset(out, 0, frames * 2 * sizeof(float));
    for (buffer = buffers; buffer; buffer = buffer->next)
        buffer->Mix(out, frames, soundMuted ? 0 : options.soundVolume / 100.0f);
    musicMix(out, frames);
}

static void SDLCALL callback(void *data, SDL_AudioStream *to, int needed, int total)
{
    float out[512 * 2];
    int frames;

    while (needed > 0) {
        frames = SDL_min(needed / (int)(2 * sizeof(float)) + 1, 512);
        mix(out, frames);
        SDL_PutAudioStreamData(to, out, frames * 2 * sizeof(float));
        needed -= frames * 2 * sizeof(float);
    }
}

void soundOpen(void)
{
    SDL_AudioSpec spec = {SDL_AUDIO_F32, 2, RATE};

    if (options.headless)
        return;
    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, callback, NULL);
    if (stream)
        SDL_ResumeAudioStreamDevice(stream);
    else
        SDL_Log("No sound: %s", SDL_GetError());
}

void soundClose(void)
{
    if (stream)
        SDL_DestroyAudioStream(stream);
    stream = NULL;
}

/* Without a sound card nothing asks for samples; sounds must end all the same. */
void soundAdvance(int frames)
{
    float out[512 * 2];

    if (stream)
        return;
    for (; frames > 0; frames -= 512)
        mix(out, SDL_min(frames, 512));
}

/* Read a WAV file. */
SoundData *soundRead(const char *file)
{
    char *path = portPath(file, 0);
    SDL_AudioSpec spec, wanted;
    Uint8 *bytes = NULL, *converted = NULL;
    Uint32 size = 0;
    int convertedSize = 0;
    SoundData *data = NULL;
    bool ok;
    int i;

    ok = path && SDL_LoadWAV(path, &spec, &bytes, &size);
    free(path);
    if (!ok)
        return NULL;
    wanted.format = SDL_AUDIO_S16;
    wanted.channels = spec.channels > 1 ? 2 : 1;
    wanted.freq = spec.freq;
    if (SDL_ConvertAudioSamples(&spec, bytes, size, &wanted, &converted, &convertedSize)) {
        short *samples = (short *)converted;

        data = new SoundData;
        data->users = 0;
        data->rate = spec.freq;
        data->count = convertedSize / 2 / wanted.channels;
        data->left = new short[data->count + 1];
        data->right = wanted.channels == 2 ? new short[data->count + 1] : data->left;
        for (i = 0; i < data->count; i++) {
            data->left[i] = samples[i * wanted.channels];
            data->right[i] = samples[i * wanted.channels + wanted.channels - 1];
        }
        data->left[data->count] = data->right[data->count] = 0;
    }
    SDL_free(converted);
    SDL_free(bytes);
    return data;
}

SoundBuffer::SoundBuffer(SoundData *data)
{
    this->data = data;
    data->users++;
    playing = false;
    looping = false;
    position = 0;
    rate = data->rate;
    volume = 0;
    pan = 0;
    Gains();
    soundLock();
    next = buffers;
    buffers = this;
    soundUnlock();
}

SoundBuffer::~SoundBuffer()
{
    if (--data->users == 0) {
        if (data->right != data->left)
            delete[] data->right;
        delete[] data->left;
        delete data;
    }
}

void SoundBuffer::Release()
{
    SoundBuffer **link;

    soundLock();
    for (link = &buffers; *link; link = &(*link)->next) {
        if (*link == this) {
            *link = next;
            break;
        }
    }
    soundUnlock();
    delete this;
}

/* The side the sound is turned away from gets quieter, the other one stays. */
void SoundBuffer::Gains()
{
    gainLeft = gainOf(volume) * (pan > 0 ? gainOf(-pan) : 1.0f);
    gainRight = gainOf(volume) * (pan < 0 ? gainOf(pan) : 1.0f);
}

void SoundBuffer::Play(bool loop)
{
    soundLock();
    looping = loop;
    playing = data->count > 0;
    soundUnlock();
}

void SoundBuffer::Stop()
{
    soundLock();
    playing = false;
    soundUnlock();
}

void SoundBuffer::SetVolume(int volume)
{
    soundLock();
    this->volume = volume;
    Gains();
    soundUnlock();
}

void SoundBuffer::SetPan(int pan)
{
    soundLock();
    this->pan = pan;
    Gains();
    soundUnlock();
}

/* DirectSound took 100 to 100000; other rates left it as it was. */
void SoundBuffer::SetFrequency(int rate)
{
    soundLock();
    if (rate == 0)
        this->rate = data->rate;
    else if (rate >= 100 && rate <= 100000)
        this->rate = rate;
    soundUnlock();
}

void SoundBuffer::SetCurrentPosition(int sample)
{
    soundLock();
    position = sample;
    soundUnlock();
}

void SoundBuffer::GetStatus(uint32_t *status)
{
    *status = playing ? SOUND_PLAYING : 0;
}

void SoundBuffer::Mix(float *out, int frames, float master)
{
    double step = (double)rate / RATE;
    float left = gainLeft * master / 32768.0f, right = gainRight * master / 32768.0f;
    int i, at, after;
    float part;

    if (!playing)
        return;
    for (i = 0; i < frames; i++) {
        if (position >= data->count) {
            if (!looping) {
                playing = false;
                position = 0;
                return;
            }
            position = fmod(position, data->count);
        }
        at = (int)position;
        part = (float)(position - at);
        after = at + 1 < data->count || !looping ? at + 1 : 0;
        out[i * 2] += (data->left[at] + (data->left[after] - data->left[at]) * part) * left;
        out[i * 2 + 1] += (data->right[at] + (data->right[after] - data->right[at]) * part) * right;
        position += step;
    }
}
