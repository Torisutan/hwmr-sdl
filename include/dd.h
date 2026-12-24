/* The screen. The original's classes wrapped DirectDraw and Direct3D; here they keep their pictures in memory and show them with SDL. */
#ifndef DD_H
#define DD_H

#include <SDL3/SDL.h>
#include <string>
#include "texture.h"


class DDraw;

/* Hardware copy of a texture page. */
class D3dTexture {
public:
    D3dTexture(DDraw *owner, Texture *tex, Color *palette, bool transparent);
    ~D3dTexture();
    void Levels(SDL_Renderer *renderer, uint32_t *data, int times);
    SDL_Texture *Level(float texels);       /* the one to use if a pixel covers so many texels of the original */

    bool ready;
    SDL_Texture *texture;
    SDL_Texture *levels[5];         /* with textures of the user: the page in several sizes, the largest first */
    int levelCount;                 /* 0 = only the original */
};

/* The hardware renderer, for the settings where the original used Direct3D. */
class D3d {
public:
    D3d(DDraw *owner);
    ~D3d();
    bool Create();
    bool CreateDevice();            /* the picture that is drawn into */
    void ReleaseDevice();
    void WantedSize(int *w, int *h);        /* what the window needs, without "antialias" */
    SDL_Texture *Shown();           /* the finished picture */
    bool BeginScene();
    bool EndScene();
    bool Clear();
    bool SetTexture(int id, D3dTexture *tex);
    D3dTexture *GetTexture(int id);
    bool FreeTexture(int id);
    void DrawPrim(void *p);
    void DrawExact(D3dTexture *tex, const ExactCorners *exact, const SDL_Vertex *v, int a, int b, int c, bool solid, SDL_BlendMode blend);
    float Texels(const SDL_FPoint *p, float u0, float v0, float u1, float v1, float u2, float v2);

    DDraw *owner;
    SDL_Texture *target;
    SDL_Texture *smaller[2];        /* with "antialias": half of the size each time */
    D3dTexture *textures[MAX_TEXTURES];
    unsigned blendModes[4];         /* by the semi-transparency rate; the last is for none */
    SDL_Rect view;                  /* the part of the picture that is drawn */
    int maxPolyW;                   /* larger polygons are not drawn */
    int maxPolyH;
    int shownW, shownH;             /* pixels of the finished picture */
    int samples;                    /* the target has so many times more in each direction: 1, 2 or 4 */
    int wantedSamples;
    float overlap;                  /* see DrawExact */
};

typedef struct {
    int dwRGBBitCount;
} PixelFormat;

/* A screen mode. */
class VideoMode {
public:
    struct {
        int dwWidth, dwHeight;
        PixelFormat ddpfPixelFormat;
    } desc;
};

class DDraw {
public:
    DDraw();
    ~DDraw();
    void Init();
    bool Create(bool hardware);
    void Release();
    void ReleaseSurfaces();
    VideoMode *FindMode(int size, bool hardware);
    int RaceWidth(VideoMode *mode);  /* its width in a race, by the option "aspect"; the menu is always 4:3 */
    void PlacePicture();
    bool SetMode(u_short w, u_short h, char bpp);
    bool SetPalette();
    void ClearPalette();
    bool Lock();
    bool Unlock();
    bool BeginDraw();
    bool EndDraw();
    bool WaitBlank();
    uint64_t PictureTime();
    void Flip();
    void Show() { OffscreenToBack(); Flip(); }
    bool OffscreenToBack();
    bool TemporaryToBack();
    SDL_Surface *HardwarePicture();
    bool BackToOffscreen();
    bool TemporaryToOffscreen();
    void Clear();
    void UseSoftware() { Release(); Create(false); SetMode(width, height, 8); }
    void Present();                 /* shows the front picture in the window */
    void FrameEnd();                /* after each round of the main loop: shows it if nothing else did */

    D3d *d3d;
    bool hardware;          /* the hardware renderer is in use, else the software renderer */
    bool active;            /* the window is in front; only then Flip shows a picture */
    bool ready;
    bool locked;
    bool drawing;           /* between BeginDraw and EndDraw */
    u_char *pixels;         /* of the locked off-screen picture */
    u_char *temporaryPixels;
    int width;
    int height;
    int pitch;
    int temporaryPitch;
    PixelFormat format;     /* of the screen: 8 bits, or 32 with the hardware renderer */
    Color palette[256];
    Color shownPalette[256];
    u_char blackIndex;      /* last palette entry that is 0, 0, 0 */
    u_char *front;          /* what the window shows */
    u_char *backBuffer;
    u_char *offscreen;
    u_char *temporary;
    bool presented;         /* in this round of the main loop */
    SDL_Window *window;     /* 0 = the game runs without one */
    SDL_Renderer *renderer;
    SDL_Texture *picture;   /* the front picture for the renderer */
    std::string screenFile; /* where to write what the window shows next; for tests */
};

extern DDraw dd;

#endif
