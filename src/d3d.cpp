/* The hardware renderer: the primitives of the game as triangles, drawn by SDL. It draws the same as the original did with Direct3D:
   flat textures without perspective (unless exact corners are there) and without the shades of the corners, and four ways of blending. */
#include <SDL3/SDL.h>
#include "dd.h"
#include "libgpu.h"
#include "options.h"
#include "replace.h"

extern "C" void logPrint(char *title, char *text);

#define BLEND_NONE 3

D3d::D3d(DDraw *owner)
{
    this->owner = owner;
    target = 0;
    memset(textures, 0, sizeof(textures));
    maxPolyW = 2048;
    maxPolyH = 900;
    smaller[0] = smaller[1] = 0;
    shownW = shownH = 0;
    samples = wantedSamples = 1;
    overlap = 0;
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

void D3d::WantedSize(int *w, int *h)
{
    int most = (int)SDL_GetNumberProperty(SDL_GetRendererProperties(owner->renderer), SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 0);
    SDL_FRect place;

    if (most <= 0)
        most = 8192;
    if (options.scale > 0) {
        *w = owner->width * options.scale;
        *h = owner->height * options.scale;
    } else {
        /* each pixel of the window is one of the picture, so that nothing is blurred */
        SDL_SetRenderTarget(owner->renderer, NULL);
        SDL_GetRenderLogicalPresentationRect(owner->renderer, &place);
        *w = SDL_max((int)SDL_roundf(place.w), owner->width);
        *h = SDL_max((int)SDL_roundf(place.h), owner->height);
    }
    if (*w > most || *h > most) {
        float less = SDL_min((float)most / *w, (float)most / *h);

        *w = (int)(*w * less);
        *h = (int)(*h * less);
    }
}

static SDL_Texture *createTarget(SDL_Renderer *renderer, int w, int h)
{
    SDL_Texture *texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_TARGET, w, h);

    if (texture) {
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
    }
    return texture;
}

#define PIXELS_MAX (1 << 26)    /* 256 MB; more samples than fit are not taken */

bool D3d::CreateDevice()
{
    int most = (int)SDL_GetNumberProperty(SDL_GetRendererProperties(owner->renderer), SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 8192);
    int i, n;
    bool ok;

    ReleaseDevice();
    WantedSize(&shownW, &shownH);
    wantedSamples = SDL_max(options.antialias, 1);
    for (samples = wantedSamples; samples >= 1; samples /= 2) {
        if (samples > 1 && (shownW * samples > most || shownH * samples > most || (double)shownW * shownH * samples * samples > PIXELS_MAX))
            continue;
        target = createTarget(owner->renderer, shownW * samples, shownH * samples);
        ok = target != 0;
        for (i = 0, n = samples / 2; n >= 1; i++, n /= 2)
            ok = ok && (smaller[i] = createTarget(owner->renderer, shownW * n, shownH * n));
        if (ok)
            break;
        logPrint("Hardware renderer", (char *)SDL_GetError());
        ReleaseDevice();
    }
    if (!target)
        return false;
    overlap = SDL_min(0.5f, (float)owner->height / shownH);         /* less than a pixel would show gaps */
    return Clear();
}

SDL_Texture *D3d::Shown()
{
    return smaller[1] ? smaller[1] : smaller[0] ? smaller[0] : target;
}

void D3d::ReleaseDevice()
{
    if (target)
        SDL_DestroyTexture(target);
    target = 0;
    for (int i = 0; i < 2; i++) {
        if (smaller[i])
            SDL_DestroyTexture(smaller[i]);
        smaller[i] = 0;
    }
}

bool D3d::Clear()
{
    SDL_Texture *all[3] = {target, smaller[0], smaller[1]};
    int w, h, i;

    if (!target)
        return false;
    WantedSize(&w, &h);
    if (w != shownW || h != shownH || SDL_max(options.antialias, 1) != wantedSamples)
        return CreateDevice();          /* the window has another size now */
    for (i = 0; i < 3 && all[i]; i++) {
        SDL_SetRenderTarget(owner->renderer, all[i]);
        SDL_SetRenderClipRect(owner->renderer, NULL);
        SDL_SetRenderDrawColor(owner->renderer, 0, 0, 0, 255);
        SDL_RenderClear(owner->renderer);
    }
    SDL_SetRenderTarget(owner->renderer, NULL);
    return true;
}

bool D3d::BeginScene()
{
    if (!SDL_SetRenderTarget(owner->renderer, target))
        return false;
    SDL_SetRenderScale(owner->renderer, (float)(shownW * samples) / owner->width, (float)(shownH * samples) / owner->height);
    return true;
}

bool D3d::EndScene()
{
    SDL_Texture *from = target;

    SDL_SetRenderClipRect(owner->renderer, NULL);
    for (int i = 0; i < 2 && smaller[i]; i++) {     /* each pixel is the middle of four */
        SDL_SetRenderTarget(owner->renderer, smaller[i]);
        SDL_RenderTexture(owner->renderer, from, NULL, NULL);
        from = smaller[i];
    }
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

/* ---- primitives with exact corners ---- */

#define MAX_CUTS 32

typedef struct {
    float x, y, z;          /* before the division by z */
    float u, v;
} Corner;

/* A triangle with the right perspective. SDL draws only flat ones, so it is cut into cuts * cuts of them. */
static void DrawCut(SDL_Renderer *renderer, SDL_Texture *texture, const Corner *a, const Corner *b, const Corner *c, const SDL_FPoint *p, int cuts)
{
    static SDL_Vertex v[(MAX_CUTS + 1) * (MAX_CUTS + 2) / 2];
    static int index[MAX_CUTS * MAX_CUTS * 3];
    int count = 0, used = 0;
    int row, i;

    for (row = 0; row <= cuts; row++) {
        for (i = 0; i <= row; i++) {
            float pa = (float)(cuts - row) / cuts, pb = (float)(row - i) / cuts, pc = (float)i / cuts;
            float wa = pa / a->z, wb = pb / b->z, wc = pc / c->z;
            float w = 1.0f / (wa + wb + wc);

            v[count].position.x = pa * p[0].x + pb * p[1].x + pc * p[2].x;
            v[count].position.y = pa * p[0].y + pb * p[1].y + pc * p[2].y;
            v[count].color.r = v[count].color.g = v[count].color.b = v[count].color.a = 1.0f;
            v[count].tex_coord.x = (wa * a->u + wb * b->u + wc * c->u) * w;
            v[count].tex_coord.y = (wa * a->v + wb * b->v + wc * c->v) * w;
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
static float EdgeError(const Corner *a, const Corner *b)
{
    float length = SDL_max(SDL_fabsf(a->u - b->u), SDL_fabsf(a->v - b->v)) * 255;
    float ratio = SDL_sqrtf(SDL_max(a->z, b->z) / SDL_min(a->z, b->z));

    return length * (ratio - 1) / (ratio + 1);
}

/* Move the edges of a triangle outwards. */
static void Grow(SDL_FPoint *p, float by)
{
    SDL_FPoint out[3], n[3];
    float area = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y);
    int i;

    for (i = 0; i < 3; i++) {       /* directions away from the edges i, i + 1 */
        const SDL_FPoint *a = &p[i], *b = &p[(i + 1) % 3];
        float dx = b->x - a->x, dy = b->y - a->y, length = SDL_sqrtf(dx * dx + dy * dy);

        if (length < 0.001f)
            return;
        if (area < 0)
            length = -length;
        n[i].x = dy / length;
        n[i].y = -dx / length;
    }
    for (i = 0; i < 3; i++) {
        const SDL_FPoint *a = &n[(i + 2) % 3], *b = &n[i];
        float scale = by / SDL_max(1 + a->x * b->x + a->y * b->y, 0.25f);      /* sharp corners do not become long */

        out[i].x = p[i].x + (a->x + b->x) * scale;
        out[i].y = p[i].y + (a->y + b->y) * scale;
    }
    for (i = 0; i < 3; i++)
        p[i] = out[i];
}

/* What is left of a polygon on the inner side of a plane. */
static int CutPlane(Corner *to, const Corner *from, int count, float px, float py, float pz, float pw)
{
    int i, n = 0;

    for (i = 0; i < count; i++) {
        const Corner *a = &from[i], *b = &from[(i + 1) % count];
        float da = px * a->x + py * a->y + pz * a->z + pw, db = px * b->x + py * b->y + pz * b->z + pw;

        if (da >= 0)
            to[n++] = *a;
        if ((da >= 0) != (db >= 0)) {
            float t = da / (da - db);

            to[n].x = a->x + (b->x - a->x) * t;
            to[n].y = a->y + (b->y - a->y) * t;
            to[n].z = a->z + (b->z - a->z) * t;
            to[n].u = a->u + (b->u - a->u) * t;
            to[n].v = a->v + (b->v - a->v) * t;
            n++;
        }
    }
    return n;
}

/* How many texels of the original a pixel of the picture covers in a triangle, in each direction. */
float D3d::Texels(const SDL_FPoint *p, float u0, float v0, float u1, float v1, float u2, float v2)
{
    float shown = SDL_fabsf((p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y));
    float area = SDL_fabsf((u1 - u0) * (v2 - v0) - (u2 - u0) * (v1 - v0)) * PAGE_SIZE;

    return SDL_sqrtf(area / SDL_max(shown, 0.01f)) * owner->height / (shownH * samples);
}

/* Draw a triangle, cut off at the camera and a little outside of the view. Solid ones are a pixel larger, so that no gaps are seen between them. */
void D3d::DrawExact(D3dTexture *tex, const ExactCorners *exact, const SDL_Vertex *v, int a, int b, int c, bool solid, SDL_BlendMode blend)
{
    SDL_Texture *texture = tex->texture;
    const float border = 4;
    int numbers[3] = {a, b, c};
    Corner one[10], two[10];
    float left = view.x - border - exact->middleX, right = view.x + view.w + border - exact->middleX;
    float top = view.y - border - exact->middleY, bottom = view.y + view.h + border - exact->middleY;
    int i, j, count, cuts;

    for (i = 0; i < 3; i++) {
        one[i].x = exact->x[numbers[i]];
        one[i].y = exact->y[numbers[i]];
        one[i].z = exact->z[numbers[i]];
        one[i].u = v[numbers[i]].tex_coord.x;
        one[i].v = v[numbers[i]].tex_coord.y;
    }
    count = CutPlane(two, one, 3, 0, 0, 1, -exact->nearZ);
    count = CutPlane(one, two, count, 1, 0, -left, 0);
    count = CutPlane(two, one, count, -1, 0, right, 0);
    count = CutPlane(one, two, count, 0, 1, -top, 0);
    count = CutPlane(two, one, count, 0, -1, bottom, 0);
    for (i = 2; i < count; i++) {
        const Corner *corner[3] = {&two[0], &two[i - 1], &two[i]};
        SDL_FPoint p[3];
        float error = 0;

        for (j = 0; j < 3; j++) {
            p[j].x = corner[j]->x / corner[j]->z + exact->middleX + 0.5f;
            p[j].y = corner[j]->y / corner[j]->z + exact->middleY + 0.5f;
            error = SDL_max(error, EdgeError(corner[j], corner[(j + 1) % 3]));
        }
        if (solid)
            Grow(p, overlap);
        if (tex->levelCount) {
            float least = SDL_min(corner[0]->z, SDL_min(corner[1]->z, corner[2]->z)), most = SDL_max(corner[0]->z, SDL_max(corner[1]->z, corner[2]->z));

            /* as sharp as its closest part needs */
            texture = tex->Level(Texels(p, corner[0]->u, corner[0]->v, corner[1]->u, corner[1]->v, corner[2]->u, corner[2]->v) * least / most);
            SDL_SetTextureBlendMode(texture, blend);
        }
        for (cuts = 1; cuts < MAX_CUTS && error > 0.1f * cuts * cuts; cuts *= 2)
            ;
        DrawCut(owner->renderer, texture, corner[0], corner[1], corner[2], p, cuts);
    }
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
    SDL_Texture *texture;
    SDL_BlendMode blend;
    ExactCorners *exact = PrimCornersOf(prim);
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
        if (fixBugs && rect.x + rect.w == owner->width - 1)     /* the cameras end one pixel too early */
            rect.w++;
        if (fixBugs && rect.y + rect.h == owner->height - 1)
            rect.h++;
        view = rect;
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

    if (exact && !exact->used)
        exact = 0;
    for (i = 2; i < count && !exact; i++) {
        if (Span(x[0] - x[1], x[0] - x[i]) > maxPolyW || Span(y[0] - y[1], y[0] - y[i]) > maxPolyH)
            return;
    }
    tex = GetTexture(tpage & 0x1f);
    if (!tex || !tex->ready)
        return;
    for (i = 0; i < count; i++) {
        if (!exact && (abs(x[i]) > 0x1000 || abs(y[i]) > 0x1000))
            return;
        /* Direct3D had the middle of a pixel at whole numbers */
        v[i].position.x = x[i] + 0.5f;
        v[i].position.y = y[i] + 0.5f;
        v[i].color.r = v[i].color.g = v[i].color.b = v[i].color.a = 1.0f;
        v[i].tex_coord.x = s[i] * (1.0f / 255);
        v[i].tex_coord.y = t[i] * (1.0f / 255);
    }
    blend = blendModes[code & 2 ? (tpage >> 5) & 3 : BLEND_NONE];
    SDL_SetTextureBlendMode(tex->texture, blend);
    if (exact) {
        for (i = 0; i < (count == 3 ? 3 : 6); i += 3)
            DrawExact(tex, exact, v, corners[i], corners[i + 1], corners[i + 2], !(code & 2), blend);
        return;
    }
    texture = tex->texture;
    if (tex->levelCount) {
        SDL_FPoint p[3] = {v[0].position, v[1].position, v[2].position};

        texture = tex->Level(Texels(p, v[0].tex_coord.x, v[0].tex_coord.y, v[1].tex_coord.x, v[1].tex_coord.y, v[2].tex_coord.x, v[2].tex_coord.y));
        SDL_SetTextureBlendMode(texture, blend);
    }
    SDL_RenderGeometry(owner->renderer, texture, v, count, corners, count == 3 ? 3 : 6);
}

/* Copy a texture page to the hardware. Green is see-through if that is wanted, otherwise black is. */
D3dTexture::D3dTexture(DDraw *owner, Texture *tex, Color *colors, bool transparent)
{
    uint32_t table[256];
    uint32_t *data;
    uint32_t *large;
    int i;

    colorTable(colors, transparent, table);
    ready = false;
    levelCount = 0;
    texture = SDL_CreateTexture(owner->renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 256, 256);
    data = (uint32_t *)malloc(PAGE_SIZE * sizeof(uint32_t));
    if (texture && data) {
        for (i = 0; i < PAGE_SIZE; i++)
            data[i] = table[tex->pixels[i]];
        ready = SDL_UpdateTexture(texture, NULL, data, 256 * sizeof(uint32_t));
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
        i = (int)SDL_GetNumberProperty(SDL_GetRendererProperties(owner->renderer), SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 2048);
        i = replacePage(tex->id, data, i, &large);
        if (i) {
            Levels(owner->renderer, large, i);
            free(large);
        }
    }
    free(data);
}

/* Make textures from a page that is "times" larger, each half as large as the one before. SDL has no mipmaps. */
void D3dTexture::Levels(SDL_Renderer *renderer, uint32_t *data, int times)
{
    SDL_Texture *made;
    int x, y, i, size;

    for (;; times /= 2) {
        size = 256 * times;
        made = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, size, size);
        if (made && SDL_UpdateTexture(made, NULL, data, size * sizeof(uint32_t))) {
            SDL_SetTextureScaleMode(made, SDL_SCALEMODE_LINEAR);
            levels[levelCount++] = made;
        } else {                /* no memory: go on with a smaller one */
            logPrint("Texture", (char *)SDL_GetError());
            SDL_DestroyTexture(made);
            for (i = 0; i < levelCount; i++)
                SDL_DestroyTexture(levels[i]);
            levelCount = 0;
        }
        if (times == 1)
            break;
        for (y = 0; y < size / 2; y++) {
            const uint32_t *a = data + 2 * y * size, *b = a + size;

            for (x = 0; x < size; x += 2) {
                uint32_t mix = 0;

                for (i = 0; i < 32; i += 8)
                    mix |= ((a[x] >> i & 255) + (a[x + 1] >> i & 255) + (b[x] >> i & 255) + (b[x + 1] >> i & 255) + 2) >> 2 << i;
                data[y * (size / 2) + x / 2] = mix;
            }
        }
    }
}

SDL_Texture *D3dTexture::Level(float texels)
{
    float covered = texels * (1 << (levelCount - 1));
    int i;

    for (i = 0; i < levelCount - 1 && covered > 1.5f; i++)
        covered /= 2;
    return levels[i];
}

D3dTexture::~D3dTexture()
{
    for (int i = 0; i < levelCount; i++)
        SDL_DestroyTexture(levels[i]);
    if (texture)
        SDL_DestroyTexture(texture);
}
