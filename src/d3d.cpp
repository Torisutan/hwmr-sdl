/* The hardware renderer: the primitives of the game as triangles, drawn by SDL. It draws the same as the original did with Direct3D:
   flat textures without perspective (unless the option of that name is on) and without the shades of the corners, and four ways of blending. */
#include <SDL3/SDL.h>
#include "dd.h"
#include "libgpu.h"
#include "options.h"

extern "C" void logPrint(char *title, char *text);

#define BLEND_NONE 3

D3d::D3d(DDraw *owner)
{
    this->owner = owner;
    target = 0;
    memset(textures, 0, sizeof(textures));
    maxPolyW = 2048;
    maxPolyH = 900;
    scale = 1;
}

D3d::~D3d()
{
    int i;

    for (i = 0; i < MAX_TEXTURES; i++)
        FreeTexture(i);
    ReleaseDevice();
}

/* Find out whether the renderer can do it: SDL's own software renderer can not blend in these ways. */
bool D3d::Create()
{
    SDL_Texture *test;
    bool ok = true;
    int i;

    if (!owner->renderer)
        return false;
    blendModes[0] = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_DST_COLOR, SDL_BLENDFACTOR_SRC_COLOR, SDL_BLENDOPERATION_ADD,
                                               SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
    blendModes[1] = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE_MINUS_DST_COLOR, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD,
                                               SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
    blendModes[2] = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE_MINUS_SRC_COLOR, SDL_BLENDOPERATION_ADD,
                                               SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
    blendModes[3] = SDL_BLENDMODE_BLEND;
    test = SDL_CreateTexture(owner->renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 16, 16);
    for (i = 0; i < 4; i++)
        ok = ok && test && SDL_SetTextureBlendMode(test, blendModes[i]);
    SDL_DestroyTexture(test);
    return ok;
}

bool D3d::CreateDevice()
{
    int w, h;

    scale = options.scale;
    if (scale <= 0) {
        SDL_GetCurrentRenderOutputSize(owner->renderer, &w, &h);
        scale = SDL_min(w / owner->width, h / owner->height);
        scale = SDL_clamp(scale, 1, 8);
    }
    target = SDL_CreateTexture(owner->renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_TARGET, owner->width * scale, owner->height * scale);
    if (!target) {
        logPrint("Hardware renderer", (char *)SDL_GetError());
        return false;
    }
    SDL_SetTextureBlendMode(target, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(target, SDL_SCALEMODE_LINEAR);
    return Clear();
}

void D3d::ReleaseDevice()
{
    if (target)
        SDL_DestroyTexture(target);
    target = 0;
}

bool D3d::Clear()
{
    if (!target)
        return false;
    SDL_SetRenderTarget(owner->renderer, target);
    SDL_SetRenderClipRect(owner->renderer, NULL);
    SDL_SetRenderDrawColor(owner->renderer, 0, 0, 0, 255);
    SDL_RenderClear(owner->renderer);
    SDL_SetRenderTarget(owner->renderer, NULL);
    return true;
}

bool D3d::BeginScene()
{
    if (!SDL_SetRenderTarget(owner->renderer, target))
        return false;
    SDL_SetRenderScale(owner->renderer, (float)scale, (float)scale);
    return true;
}

bool D3d::EndScene()
{
    SDL_SetRenderClipRect(owner->renderer, NULL);
    return SDL_SetRenderTarget(owner->renderer, NULL);
}

bool D3d::SetTexture(int id, D3dTexture *tex)
{
    if (id < 0 || id >= MAX_TEXTURES)
        return false;
    delete textures[id];
    textures[id] = tex;
    return true;
}

D3dTexture *D3d::GetTexture(int id)
{
    return textures[id & (MAX_TEXTURES - 1)];
}

bool D3d::FreeTexture(int id)
{
    return SetTexture(id, 0);
}

/* Extent covered by 0, a and b. */
static int Span(int a, int b)
{
    return SDL_max(0, SDL_max(a, b)) - SDL_min(0, SDL_min(a, b));
}

#define MAX_CUTS 16

/* A triangle with the right perspective. SDL draws only flat ones, so it is cut into cuts * cuts of them. cuts is a power of two: all corners then
   are at exact places, and neighbours that are cut differently leave no gaps. */
static void DrawCut(SDL_Renderer *renderer, SDL_Texture *texture, const SDL_Vertex *a, const SDL_Vertex *b, const SDL_Vertex *c,
                    float za, float zb, float zc, int cuts)
{
    static SDL_Vertex v[(MAX_CUTS + 1) * (MAX_CUTS + 2) / 2];
    static int index[MAX_CUTS * MAX_CUTS * 3];
    int count = 0, used = 0;
    int row, i;

    for (row = 0; row <= cuts; row++) {
        for (i = 0; i <= row; i++) {
            float pa = (float)(cuts - row), pb = (float)(row - i), pc = (float)i;
            float wa = pa / za, wb = pb / zb, wc = pc / zc;
            float w = 1.0f / (wa + wb + wc);

            v[count] = *a;
            v[count].position.x = (pa * a->position.x + pb * b->position.x + pc * c->position.x) / cuts;
            v[count].position.y = (pa * a->position.y + pb * b->position.y + pc * c->position.y) / cuts;
            v[count].tex_coord.x = (wa * a->tex_coord.x + wb * b->tex_coord.x + wc * c->tex_coord.x) * w;
            v[count].tex_coord.y = (wa * a->tex_coord.y + wb * b->tex_coord.y + wc * c->tex_coord.y) * w;
            if (row < cuts) {
                index[used++] = count;
                index[used++] = count + row + 1;
                index[used++] = count + row + 2;
                if (i < row) {
                    index[used++] = count;
                    index[used++] = count + row + 2;
                    index[used++] = count + 1;
                }
            }
            count++;
        }
    }
    SDL_RenderGeometry(renderer, texture, v, count, index, used);
}

/* How far a flat triangle would show the texture beside its place along an edge, at most, in texels. */
static float EdgeError(const SDL_Vertex *a, const SDL_Vertex *b, int za, int zb)
{
    float length = SDL_max(SDL_fabsf(a->tex_coord.x - b->tex_coord.x), SDL_fabsf(a->tex_coord.y - b->tex_coord.y)) * 255;
    float ratio = SDL_sqrtf((float)SDL_max(za, zb) / SDL_min(za, zb));

    return length * (ratio - 1) / (ratio + 1);
}

/* Draw one primitive. The texture coordinates of corners 0 and 2 are swapped, like in the software renderer. */
void D3d::DrawPrim(void *prim)
{
    static const int corners[6] = {2, 0, 1, 0, 1, 3};
    SDL_Vertex v[4];
    short x[4], y[4];
    u_char s[4], t[4];
    int count;
    u_char code = ((P_TAG *)prim)->code;
    u_short tpage;
    D3dTexture *tex;
    u_short *z = PrimDepthsOf(prim);
    int i;

#define CORNER(n, uvFrom) \
    x[n] = p->x##n; \
    y[n] = p->y##n; \
    s[n] = p->u##uvFrom; \
    t[n] = p->v##uvFrom

#define CORNERS3 \
    CORNER(0, 2); \
    CORNER(1, 1); \
    CORNER(2, 0); \
    tpage = p->tpage

    switch (code) {
    case 0x0f: {
        DR_AREA *p = (DR_AREA *)prim;
        SDL_Rect rect;

        rect.x = (p->code[0] >> 12) & 0xfff;
        rect.y = p->code[0] & 0xfff;
        rect.w = (p->code[1] >> 12) & 0xfff;
        rect.h = p->code[1] & 0xfff;
        maxPolyW = rect.w * 2100 / 320;
        maxPolyH = rect.h * (fixBugs ? 2100 : 1000) / 240;
        SDL_SetRenderClipRect(owner->renderer, &rect);
        return;
    }
    case 0x24:
    case 0x26: {
        POLY_FT3 *p = (POLY_FT3 *)prim;

        count = 3;
        CORNERS3;
        break;
    }
    case 0x34:
    case 0x36: {
        POLY_GT3 *p = (POLY_GT3 *)prim;

        count = 3;
        CORNERS3;
        break;
    }
    case 0x2c:
    case 0x2e: {
        POLY_FT4 *p = (POLY_FT4 *)prim;

        count = 4;
        CORNERS3;
        CORNER(3, 3);
        break;
    }
    case 0x3c:
    case 0x3e: {
        POLY_GT4 *p = (POLY_GT4 *)prim;

        count = 4;
        CORNERS3;
        CORNER(3, 3);
        break;
    }
    default:
        return;
    }

    for (i = 2; i < count; i++) {
        if (Span(x[0] - x[1], x[0] - x[i]) > maxPolyW || Span(y[0] - y[1], y[0] - y[i]) > maxPolyH)
            return;
    }
    tex = GetTexture(tpage & 0x1f);
    if (!tex || !tex->ready)
        return;
    for (i = 0; i < count; i++) {
        if (abs(x[i]) > 0x1000 || abs(y[i]) > 0x1000)
            return;
        /* Direct3D had the middle of a pixel at whole numbers */
        v[i].position.x = x[i] + 0.5f;
        v[i].position.y = y[i] + 0.5f;
        v[i].color.r = v[i].color.g = v[i].color.b = v[i].color.a = 1.0f;
        v[i].tex_coord.x = s[i] * (1.0f / 255);
        v[i].tex_coord.y = t[i] * (1.0f / 255);
    }
    SDL_SetTextureBlendMode(tex->texture, blendModes[code & 2 ? (tpage >> 5) & 3 : BLEND_NONE]);
    if (z && z[0] && z[1] && z[2] && (count == 3 || z[3])) {
        float error = 0;
        int cuts = 1;

        for (i = 0; i < (count == 3 ? 3 : 6); i++) {
            int from = corners[i], to = corners[i % 3 == 2 ? i - 2 : i + 1];

            error = SDL_max(error, EdgeError(&v[from], &v[to], z[from], z[to]));
        }
        while (cuts < MAX_CUTS && error > 0.1f * cuts * cuts)
            cuts *= 2;
        if (cuts > 1) {
            for (i = 0; i < (count == 3 ? 3 : 6); i += 3) {
                int a = corners[i], b = corners[i + 1], c = corners[i + 2];

                DrawCut(owner->renderer, tex->texture, &v[a], &v[b], &v[c], z[a], z[b], z[c], cuts);
            }
            return;
        }
    }
    SDL_RenderGeometry(owner->renderer, tex->texture, v, count, corners, count == 3 ? 3 : 6);
}

/* Copy a texture page to the hardware. Green is see-through if that is wanted, otherwise black is. */
D3dTexture::D3dTexture(DDraw *owner, Texture *tex, Color *colors, bool transparent)
{
    uint32_t table[256];
    uint32_t *data;
    int i;

    for (i = 0; i < 256; i++) {
        u_char r = colors[i].r, g = colors[i].g, b = colors[i].b;

        if (transparent ? r < 0x20 && g > 0xfa && b < 0x20 : !r && !g && !b)
            table[i] = 0;
        else
            table[i] = 0xff000000 | r << 16 | g << 8 | b;
    }
    ready = false;
    texture = SDL_CreateTexture(owner->renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 256, 256);
    data = (uint32_t *)malloc(PAGE_SIZE * sizeof(uint32_t));
    if (texture && data) {
        for (i = 0; i < PAGE_SIZE; i++)
            data[i] = table[tex->pixels[i]];
        ready = SDL_UpdateTexture(texture, NULL, data, 256 * sizeof(uint32_t));
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
    }
    free(data);
}

D3dTexture::~D3dTexture()
{
    if (texture)
        SDL_DestroyTexture(texture);
}
