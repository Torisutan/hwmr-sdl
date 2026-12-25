/* The screen: four pictures in memory, one of which is shown with SDL. In the original they were DirectDraw surfaces. */
#include <SDL3/SDL.h>
#include "dd.h"
#include "options.h"
#include "page.h"
#include "replay.h"
#include "net.h"

extern "C" void logPrint(const char *title, const char *text);

DDraw::DDraw()
{
    d3d = 0;
    front = 0;
    backBuffer = 0;
    offscreen = 0;
    temporary = 0;
    active = false;
    hardware = false;
    locked = false;
    drawing = false;
    ready = false;
    presented = false;
    pixels = 0;
    temporaryPixels = 0;
    height = 0;
    width = 0;
    pitch = 0;
    temporaryPitch = 0;
    format.dwRGBBitCount = 0;
    memset(palette, 0, sizeof(palette));
    memset(shownPalette, 0, sizeof(shownPalette));
    blackIndex = 0;
    window = 0;
    renderer = 0;
    picture = 0;
}

DDraw::~DDraw()
{
}

/* Open the window. */
void DDraw::Init()
{
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;

    if (options.headless) {
        active = true;
        return;
    }
    if (!options.window)
        flags |= SDL_WINDOW_FULLSCREEN;
    if (options.renderer[0])
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, options.renderer);
    window = SDL_CreateWindow("Hot Wheels Micro Racers", options.windowWidth, options.windowHeight, flags);
    if (window)
        renderer = SDL_CreateRenderer(window, NULL);
    if (!renderer)
        portFatal("Hot Wheels Micro Racers", SDL_GetError());
    SDL_SetRenderVSync(renderer, options.vsync || options.smooth);
    logPrint("Renderer", SDL_GetRendererName(renderer));
    active = true;
}

bool DDraw::Create(bool hardware)
{
    this->hardware = hardware;
    if (hardware) {
        d3d = new D3d(this);
        if (!d3d->Create()) {
            delete d3d;
            d3d = 0;
            return false;
        }
    }
    ready = true;
    return true;
}

void DDraw::Release()
{
    ready = false;
    ReleaseSurfaces();
    delete d3d;
    d3d = 0;
}

void DDraw::ReleaseSurfaces()
{
    if (hardware && d3d)
        d3d->ReleaseDevice();
    if (picture)
        SDL_DestroyTexture(picture);
    picture = 0;
    free(front);
    free(backBuffer);
    free(offscreen);
    free(temporary);
    front = 0;
    backBuffer = 0;
    offscreen = 0;
    temporary = 0;
}

/* The mode for a size of the settings, 0 if it does not exist. */
VideoMode *DDraw::FindMode(int size, bool hardware)
{
    static VideoMode modes[2][3] = {
        {{{320, 240, {8}}}, {{640, 480, {8}}}, {{800, 600, {8}}}},
        {{{320, 240, {32}}}, {{640, 480, {32}}}, {{800, 600, {32}}}}
    };

    if (hardware || this->hardware) {
        if (options.headless)
            return 0;
        return &modes[1][size];
    }
    return &modes[0][size];
}

int DDraw::RaceWidth(VideoMode *mode)
{
    float aspect = options.aspect;
    int w, h;

    if (aspect == ASPECT_ORIGINAL)
        return mode->desc.dwWidth;
    if (aspect == ASPECT_SCREEN) {
        w = options.windowWidth;
        h = options.windowHeight;
        if (window)
            SDL_GetWindowSizeInPixels(window, &w, &h);
        aspect = (float)w / SDL_max(h, 1);
    }
    aspect = SDL_clamp(aspect, 4.0f / 3, 2.4f);
    return SDL_max((int)(mode->desc.dwHeight * aspect + 0.01f) & ~1, mode->desc.dwWidth);
}

/* The picture in the middle of the window. A width like 426 for 16:9 is rounded: then it fills the window, without thin black strips. */
void DDraw::PlacePicture()
{
    SDL_RendererLogicalPresentation way = SDL_LOGICAL_PRESENTATION_LETTERBOX;
    int w, h;

    SDL_SetRenderTarget(renderer, NULL);
    if (SDL_GetRenderOutputSize(renderer, &w, &h) && w > 0 && h > 0 && SDL_fabsf((float)width * h / ((float)height * w) - 1) < 0.01f)
        way = SDL_LOGICAL_PRESENTATION_STRETCH;
    SDL_SetRenderLogicalPresentation(renderer, width, height, way);
}

bool DDraw::SetMode(u_short w, u_short h, char bpp)
{
    if (offscreen && temporary && w == width && h == height && bpp == format.dwRGBBitCount) {
        Clear();
        Show();
        Show();
        return true;
    }
    ReleaseSurfaces();
    width = w;
    height = h;
    format.dwRGBBitCount = bpp;
    pitch = w * (bpp >> 3);
    temporaryPitch = pitch;
    front = (u_char *)calloc(h, pitch);
    backBuffer = (u_char *)calloc(h, pitch);
    offscreen = (u_char *)calloc(h, pitch);
    temporary = (u_char *)calloc(h, pitch);
    if (renderer) {
        PlacePicture();
        if (!hardware) {
            picture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
            if (!picture)
                return false;
            SDL_SetTextureScaleMode(picture, options.scaleMode);
        }
    }
    if (hardware && d3d && !d3d->CreateDevice())
        return false;
    Clear();
    Show();
    Show();
    if (!hardware) {
        ClearPalette();
        SetPalette();
    }
    return true;
}

/* As on a screen with 256 colours, this changes the picture that is shown already. */
bool DDraw::SetPalette()
{
    memcpy(shownPalette, palette, sizeof(palette));
    return true;
}

void DDraw::ClearPalette()
{
    int i;

    for (i = 0; i < 256; i++)
        palette[i].r = palette[i].g = palette[i].b = 0;
}

/* Get at the pixels of the off-screen and the temporary picture. */
bool DDraw::Lock()
{
    if (locked)
        return true;
    if (!offscreen || !temporary)
        return false;
    pixels = offscreen;
    temporaryPixels = temporary;
    locked = true;
    return true;
}

bool DDraw::Unlock()
{
    locked = false;
    temporaryPixels = 0;
    pixels = 0;
    return true;
}

bool DDraw::BeginDraw()
{
    if (drawing)
        return true;
    if (hardware && d3d)
        return d3d->Clear() && (drawing = d3d->BeginScene());
    if (!locked) {
        if (!Lock())
            return false;
        locked = false;
    }
    drawing = true;
    return true;
}

bool DDraw::EndDraw()
{
    if (drawing) {
        drawing = false;
        if (hardware && d3d)
            return d3d->EndScene();
        if (locked)
            return true;
        return Unlock();
    }
    return true;
}

/* Show the front picture, letterboxed. */
void DDraw::Present()
{
    presented = true;
    if (!renderer || !front)
        return;
    SDL_SetRenderTarget(renderer, NULL);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    if (hardware) {
        if (d3d && d3d->target)
            SDL_RenderTexture(renderer, d3d->Shown(), NULL, NULL);
    } else if (picture) {
        uint32_t colors[256];
        void *data;
        int dataPitch;
        int x, y;

        for (x = 0; x < 256; x++)
            colors[x] = 0xff000000 | shownPalette[x].r << 16 | shownPalette[x].g << 8 | shownPalette[x].b;
        if (SDL_LockTexture(picture, NULL, &data, &dataPitch)) {
            for (y = 0; y < height; y++) {
                u_char *src = front + y * pitch;
                uint32_t *dst = (uint32_t *)((u_char *)data + y * dataPitch);

                for (x = 0; x < width; x++)
                    dst[x] = colors[src[x]];
            }
            SDL_UnlockTexture(picture);
        }
        SDL_RenderTexture(renderer, picture, NULL, NULL);
    }
    pageDraw(renderer);
    replayDraw(renderer);
    netDraw(renderer);
    if (!screenFile.empty()) {
        SDL_Surface *surface = SDL_RenderReadPixels(renderer, NULL);

        if (!surface || !SDL_SaveBMP(surface, screenFile.c_str()))
            SDL_Log("%s: %s", screenFile.c_str(), SDL_GetError());
        SDL_DestroySurface(surface);
        screenFile.clear();
    }
    SDL_RenderPresent(renderer);
}

/* The shortest time between two pictures in ns: a little less than the screen's, so that the wait for the screen decides if there is one. */
uint64_t DDraw::PictureTime()
{
    const SDL_DisplayMode *mode = window ? SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window)) : 0;
    float rate = mode && mode->refresh_rate >= 30 ? mode->refresh_rate : 60;

    return (uint64_t)(0.95e9 / rate);
}

/* Screens then showed at least 60 pictures a second, and the fades and the menu count pictures. */
bool DDraw::WaitBlank()
{
    static uint64_t last;
    uint64_t now;
    const uint64_t frame = 1000000000 / 60;

    Present();
    if (options.scripted)
        return true;
    now = SDL_GetTicksNS();
    if (now - last < frame) {
        SDL_DelayPrecise(frame - (now - last));
        last += frame;
    } else {
        last = now;
    }
    return true;
}

void DDraw::Flip()
{
    u_char *shown;

    if (active || netOn()) {
        shown = front;
        front = backBuffer;
        backBuffer = shown;
        if (replaySkip())
            presented = true;
        else
            WaitBlank();
    }
}

void DDraw::FrameEnd()
{
    if (!presented)
        WaitBlank();
    presented = false;
}

static bool copyPicture(u_char *dst, u_char *src, int size)
{
    if (!dst || !src)
        return false;
    memcpy(dst, src, size);
    return true;
}

bool DDraw::OffscreenToBack()
{
    if (hardware && d3d)
        return d3d->Clear();        /* the off-screen picture is always black then */
    return copyPicture(backBuffer, offscreen, height * pitch);
}

bool DDraw::TemporaryToBack()
{
    return copyPicture(backBuffer, temporary, height * pitch);
}

/* What the hardware renderer has drawn, in its own resolution; NULL in the other mode. */
SDL_Surface *DDraw::HardwarePicture()
{
    SDL_Surface *read;

    if (!hardware || !d3d || !d3d->target)
        return NULL;
    SDL_SetRenderTarget(renderer, d3d->Shown());
    read = SDL_RenderReadPixels(renderer, NULL);
    SDL_SetRenderTarget(renderer, NULL);
    return read;
}

/* For pictures of the screen. */
bool DDraw::BackToOffscreen()
{
    if (hardware && d3d) {
        SDL_Surface *read, *surface;
        bool ok;

        read = HardwarePicture();
        if (!read)
            return false;
        surface = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_XRGB8888, offscreen, pitch);
        ok = SDL_BlitSurfaceScaled(read, NULL, surface, NULL, SDL_SCALEMODE_LINEAR);
        SDL_DestroySurface(read);
        SDL_DestroySurface(surface);
        return ok;
    }
    return copyPicture(offscreen, backBuffer, height * pitch);
}

bool DDraw::TemporaryToOffscreen()
{
    return copyPicture(offscreen, temporary, height * pitch);
}

/* Make the off-screen picture black. */
void DDraw::Clear()
{
    if (offscreen)
        memset(offscreen, 0, height * pitch);
}
