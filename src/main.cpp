/* The main program. initHotWheels is the original's name (log text), the others are inferred. */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <time.h>
#include "options.h"
#include "replace.h"
#include "dd.h"
#include "sound.h"
extern "C" {
#include "car.h"
#include "file.h"
#include "mem.h"
#include "object.h"
#include "libsn.h"
}
#include "input.h"
#include "race.h"
#include "menu.h"
#include "page.h"
#include "controls.h"
#include "net.h"

extern "C" void logPrint(const char *title, const char *text);
extern "C" short *sinTable;

// GLOBAL: HOTWHEELS 0x004738c8
static Sound *silence;
// GLOBAL: HOTWHEELS 0x004739d0
static int sineHeap;
// GLOBAL: HOTWHEELS 0x00473c90
DDraw dd;
// GLOBAL: HOTWHEELS 0x00475104
int (*mainExit)(void);
// GLOBAL: HOTWHEELS 0x00475108
int (*mainFunc)(void);

/* Without the arrow the mouse is caught, so that it can steer a car. */
// FUNCTION: HOTWHEELS 0x00450130
void cursorHide()
{
    if (dd.window && !SDL_GetWindowRelativeMouseMode(dd.window))
        SDL_SetWindowRelativeMouseMode(dd.window, true);
}

// FUNCTION: HOTWHEELS 0x00450150
void cursorShow()
{
    if (dd.window && SDL_GetWindowRelativeMouseMode(dd.window))
        SDL_SetWindowRelativeMouseMode(dd.window, false);
}

// FUNCTION: HOTWHEELS 0x00450170
void initHotWheels()
{
    optionsDefault();
    optionsLoad();
    controlsApply();
    if (options.hardware >= 0)
        settings.direct3d = options.hardware;
    soundPlayer.Init();
    silence = soundPlayer.Load("data\\sound\\silence.wav");
    if (silence)
        silence->Buffer()->Play(true);
    portSrand((unsigned)time(NULL));
    memInit();
    PCinit();
    sineHeap = memHeapCreate("SINUS");
    sinTable = (short *)fileLoad(sineHeap, "data\\sinus.sin");
    logPrint("initHotWheels", "srand,memInit,fileInit,sinMemH");
    inputInit();
    joysticksFind();
    joystickClose(0);
    joystickClose(1);
    logPrint("initHotWheels", "inpX");
    cdPlayer.Open();
    logPrint("initHotWheels", "cdAudio");
    dd.Init();
    pictureWriter.Init();
    logPrint("initHotWheels", "dd.Init");
    mainFunc = menuInit;
    mainExit = NULL;
}

// FUNCTION: HOTWHEELS 0x004502a0
void exitHotWheels()
{
    netClose();
    if (mainExit)
        mainExit();
    dd.Release();
    memHeapDestroy(sineHeap);
    cdPlayer.Close();
    inputExit();
    memExit();
    if (silence) {
        silence->Buffer()->Stop();
        silence->Buffer()->Release();
    }
    soundPlayer.Release();
    optionsSave();
    pageSave();
    records.Save();
}

/* Returns false when the program is to end. */
static bool eventHandle(const SDL_Event *event)
{
    switch (event->type) {
    case SDL_EVENT_QUIT:
        return false;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        if (dd.active) {
            dd.active = false;
            inputRelease();
            cdPlayer.Pause();
        }
        break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
        if (!dd.active) {
            dd.active = true;
            cdPlayer.Play(-1);
        }
        break;
    case SDL_EVENT_WINDOW_EXPOSED:
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        if (dd.renderer && dd.width)
            dd.PlacePicture();
        if (!dd.active)
            dd.Present();
        break;
    case SDL_EVENT_KEY_DOWN:
        if (event->key.scancode == SDL_SCANCODE_RETURN && event->key.mod & SDL_KMOD_ALT) {
            if (!event->key.repeat)
                SDL_SetWindowFullscreen(dd.window, !(SDL_GetWindowFlags(dd.window) & SDL_WINDOW_FULLSCREEN));
            break;
        }
        inputEvent(event);
        break;
    case SDL_EVENT_TEXT_INPUT:
        netPageText(event->text.text);
        break;
    default:
        inputEvent(event);
    }
    return true;
}

// FUNCTION: HOTWHEELS 0x00450320
void mainLoop()
{
    SDL_Event event;

    for (;;) {
        if (dd.active || netOn()) {     /* the others can not wait until the window is used again */
            netPoll();
            portFrameBegin();
            while (SDL_PollEvent(&event))
                if (!eventHandle(&event))
                    return;
            inputRead();
            if (!mainFunc)
                return;
            pageInput();
            mainFunc();
            pageInputEnd();
            mouseNextFrame();
            dd.FrameEnd();
            if (options.headless)
                soundAdvance(44100 * options.step / 163840);
            if (!portFrameEnd())
                return;
        } else if (SDL_WaitEvent(&event)) {
            if (!eventHandle(&event))
                return;
        }
    }
}

int main(int argc, char **argv)
{
    optionsRead(argc, argv);
    if (!SDL_Init(options.headless ? 0 : SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD))
        portFatal("Hot Wheels Micro Racers", SDL_GetError());
    portStart();
    if (options.exportTextures) {
        std::string folder;
        int count = texturesExport(&folder);

        if (count < 0)
            portFatal("Hot Wheels Micro Racers", ("Could not write the textures to\n" + folder).c_str());
        printf("%d textures in %s\n", count, folder.c_str());
        portStop();
        SDL_Quit();
        return 0;
    }
    initHotWheels();
    mainLoop();
    exitHotWheels();
    portStop();
    SDL_Quit();
    return 0;
}
