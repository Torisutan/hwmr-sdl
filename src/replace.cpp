/* Textures of the user, for the hardware renderer. The game has pages of 256 x 256; one from a model file is a texture for us, and so is each
   picture that is put on a page (the instruments, the letters). A file is found by the number in its name, which is made from the original's
   pixels and colours, so it does not matter how else the file is called or in which subfolder it is. */
#include <algorithm>
#include <map>
#include <vector>
#include "dd.h"
#include "options.h"
#include "replace.h"

#define PAGE_W 256
#define TIMES_MAX 16            /* pages of 4096 x 4096 */
#define HAVE_PNG SDL_VERSION_ATLEAST(3, 4, 0)

typedef struct {
    int x, y, w, h;
    SDL_Surface *picture;       /* 0 = the original */
} Piece;

static std::vector<Piece> pieces[MAX_TEXTURES];
static std::map<uint32_t, std::string> files;

void colorTable(const Color *colors, bool transparent, uint32_t *table)
{
    for (int i = 0; i < 256; i++) {
        u_char r = colors[i].r, g = colors[i].g, b = colors[i].b;

        if (transparent ? r < 0x20 && g > 0xfa && b < 0x20 : !r && !g && !b)
            table[i] = 0;
        else
            table[i] = 0xff000000 | r << 16 | g << 8 | b;
    }
}

static uint32_t textureNumber(const std::vector<uint32_t> &data, int w, int h)
{
    uint32_t number = 2166136261u;

    number = (number ^ w) * 16777619u;
    number = (number ^ h) * 16777619u;
    for (uint32_t pixel : data)
        for (int i = 0; i < 32; i += 8)
            number = (number ^ (pixel >> i & 0xff)) * 16777619u;
    return number;
}

/* The number in a file name: 8 hexadecimal digits that stand alone. The last ones count, before anything an image editor added. */
static bool numberInName(const std::string &path, uint32_t *number)
{
    size_t from = path.find_last_of("/\\"), i, run = 0;
    bool found = false;

    for (i = from == std::string::npos ? 0 : from + 1; i <= path.size(); i++) {
        if (i < path.size() && SDL_isalnum((u_char)path[i])) {
            run++;
            continue;
        }
        if (run == 8) {
            std::string word = path.substr(i - 8, 8);

            if (word.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos) {
                *number = SDL_strtoul(word.c_str(), NULL, 16);
                found = true;
            }
        }
        run = 0;
    }
    return found;
}

static std::string below(const char *folder)
{
    std::string path = options.user[0] ? options.user : ".";

    if (path[path.size() - 1] != '/' && path[path.size() - 1] != '\\')
        path += "/";
    return path + folder;
}

static void filesFind(void)
{
    std::string folder = below("textures");
    std::vector<std::string> names;
    char **found;
    uint32_t number;
    int i, count = 0;

    files.clear();
    if (!SDL_GetPathInfo(folder.c_str(), NULL))
        return;
    found = SDL_GlobDirectory(folder.c_str(), NULL, 0, &count);
    for (i = 0; found && i < count; i++) {
        size_t length = strlen(found[i]);

        if (length > 4 && !SDL_strcasecmp(found[i] + length - 4, ".png"))
            names.push_back(found[i]);
    }
    SDL_free(found);
    std::sort(names.begin(), names.end());
#if !HAVE_PNG
    if (!names.empty())
        portLog("Textures", "PNG files need SDL 3.4 or newer");
    return;
#endif
    for (const std::string &name : names) {
        if (!numberInName(name, &number))
            portLog("Textures: no number in the name", name.c_str());
        else if (!files.insert(std::make_pair(number, folder + "/" + name)).second)
            portLog("Textures: there is another file for the same texture", name.c_str());
    }
    portLog("Textures", (std::to_string(files.size()) + " files").c_str());
}

/* ARGB with straight alpha, as large as the original or larger. "original" is ARGB too. */
static SDL_Surface *pictureLoad(const std::string &path, SDL_Surface *original)
{
#if HAVE_PNG
    SDL_Surface *file = SDL_LoadPNG(path.c_str()), *picture, *mask = 0;
    bool alpha;
    int x, y;

    if (!file) {
        portLog(path.c_str(), SDL_GetError());
        return 0;
    }
    alpha = SDL_ISPIXELFORMAT_ALPHA(file->format) || SDL_SurfaceHasColorKey(file);
    if (SDL_Palette *palette = SDL_GetSurfacePalette(file))
        for (x = 0; x < palette->ncolors; x++)
            alpha = alpha || palette->colors[x].a < 255;
    picture = SDL_ConvertSurface(file, SDL_PIXELFORMAT_ARGB8888);
    SDL_DestroySurface(file);
    if (picture && !alpha)              /* the program that made it has lost what is see-through: as in the original */
        mask = SDL_ScaleSurface(original, picture->w, picture->h, SDL_SCALEMODE_LINEAR);
    for (y = 0; picture && y < picture->h; y++) {
        uint32_t *row = (uint32_t *)((u_char *)picture->pixels + y * picture->pitch);

        for (x = 0; x < picture->w; x++) {
            if (mask)
                row[x] = (row[x] & 0xffffff) | (((uint32_t *)((u_char *)mask->pixels + y * mask->pitch))[x] & 0xff000000);
            if (!(row[x] >> 24))
                row[x] = 0;             /* some ways of blending look only at the colour */
        }
    }
    SDL_DestroySurface(mask);
    if (!picture)
        portLog(path.c_str(), SDL_GetError());
    return picture;
#else
    return 0;
#endif
}

void replaceNewPage(int id)
{
    for (Piece &piece : pieces[id])
        SDL_DestroySurface(piece.picture);
    pieces[id].clear();
}

void replaceAdd(int id, const u_char *pixels, const Color *colors, bool transparent, int x, int y, int w, int h)
{
    uint32_t table[256];
    std::vector<uint32_t> data(w * h);
    Piece piece = {x, y, w, h, 0};
    int i, used = 0;

    for (i = 0; i < MAX_TEXTURES; i++)
        used += !pieces[i].empty();
    if (!used)                          /* the first one of a race or of the menu: see what is there now */
        filesFind();
    if (options.textures && !files.empty()) {
        colorTable(colors, transparent, table);
        for (i = 0; i < w * h; i++)
            data[i] = table[pixels[(y + i / w) * PAGE_W + x + i % w]];
        auto file = files.find(textureNumber(data, w, h));
        if (file != files.end()) {
            SDL_Surface *original = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_ARGB8888, data.data(), w * 4);

            if (original)
                piece.picture = pictureLoad(file->second, original);
            SDL_DestroySurface(original);
        }
    }
    pieces[id].push_back(piece);
}

/* The page enlarged as the graphics card does it. */
static void enlarge(const uint32_t *page, int times, uint32_t *to)
{
    int x, y, i, size = PAGE_W * times;

    for (y = 0; y < size; y++) {
        int fy = (2 * y + 1) * 128 / times - 128, y0 = SDL_max(fy, 0) >> 8, y1 = SDL_min(y0 + 1, PAGE_W - 1);

        fy = SDL_max(fy, 0) & 255;
        for (x = 0; x < size; x++) {
            int fx = (2 * x + 1) * 128 / times - 128, x0 = SDL_max(fx, 0) >> 8, x1 = SDL_min(x0 + 1, PAGE_W - 1);
            uint32_t a = page[y0 * PAGE_W + x0], b = page[y0 * PAGE_W + x1], c = page[y1 * PAGE_W + x0], d = page[y1 * PAGE_W + x1], mix = 0;

            fx = SDL_max(fx, 0) & 255;
            for (i = 0; i < 32; i += 8)
                mix |= (((a >> i & 255) * (256 - fx) + (b >> i & 255) * fx) * (256 - fy) +
                        ((c >> i & 255) * (256 - fx) + (d >> i & 255) * fx) * fy + 0x8000) >> 16 << i;
            to[y * size + x] = mix;
        }
    }
}

int replacePage(int id, const uint32_t *page, int most, uint32_t **data)
{
    int wanted = 0, times, size, y;
    bool whole = pieces[id].size() == 1 && pieces[id][0].w == PAGE_W && pieces[id][0].h == PAGE_W;      /* nothing of the original is left */
    std::vector<uint32_t> plain;
    uint32_t *to;

    for (const Piece &piece : pieces[id])
        if (piece.picture)
            wanted = SDL_max(wanted, SDL_max((piece.picture->w + piece.w - 1) / piece.w, (piece.picture->h + piece.h - 1) / piece.h));
    if (!wanted)
        return 0;
    for (times = 1; times < wanted && times < TIMES_MAX && times * 2 * PAGE_W <= most; times *= 2)
        ;
    size = PAGE_W * times;
    to = (uint32_t *)malloc((size_t)size * size * 4);
    if (!to)
        return 0;
    if (!whole) {
        enlarge(page, times, to);
        plain.assign(to, to + (size_t)size * size);
    }
    for (const Piece &piece : pieces[id]) {     /* later ones can lie on earlier ones */
        int w = piece.w * times, h = piece.h * times;
        bool fits = piece.picture && piece.picture->w == w && piece.picture->h == h;
        SDL_Surface *scaled = !piece.picture || fits ? piece.picture : SDL_ScaleSurface(piece.picture, w, h, SDL_SCALEMODE_LINEAR);

        if (whole && !scaled) {
            free(to);
            return 0;
        }
        for (y = 0; y < h; y++) {
            size_t at = (size_t)(piece.y * times + y) * size + piece.x * times;

            memcpy(to + at, scaled ? (uint32_t *)((u_char *)scaled->pixels + y * scaled->pitch) : &plain[at], w * 4);
        }
        if (!fits)
            SDL_DestroySurface(scaled);
    }
    *data = to;
    return times;
}

/* ---- the textures of the game as files ---- */

static std::string exportFolder;
static int exported;
static bool exportFailed;

static void exportOne(const std::string &name, const std::vector<uint32_t> &data, int w, int h)
{
#if HAVE_PNG
    static std::map<uint32_t, bool> done;
    char number[16];
    SDL_Surface *picture;
    std::string path;

    if (!exported)
        done.clear();
    uint32_t n = textureNumber(data, w, h);
    if (done[n])
        return;                         /* the same is in several files */
    done[n] = true;
    SDL_snprintf(number, sizeof(number), "-%08x.png", (unsigned)n);
    path = exportFolder + "/" + name + number;
    picture = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_ARGB8888, const_cast<uint32_t *>(data.data()), w * 4);
    if (!picture || !SDL_SavePNG(picture, path.c_str())) {
        portLog(path.c_str(), SDL_GetError());
        exportFailed = true;
    }
    SDL_DestroySurface(picture);
    exported++;
#endif
}

static int read32(const u_char *p)
{
    return (int)(p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24);
}

static void exportTga(const std::string &name, const u_char *p, size_t size)
{
    std::vector<uint32_t> data;
    uint32_t table[256];
    Color colors[256];
    size_t at;
    int w, h, i;

    if (size < 18 || p[1] != 1 || p[2] != 1)
        return;
    w = p[12] | p[13] << 8;
    h = p[14] | p[15] << 8;
    at = 18 + p[0];
    if (p[7] != 24 || (p[5] | p[6] << 8) != 256 || w <= 0 || h <= 0 || at + 768 + (size_t)w * h > size)
        return;
    for (i = 0; i < 256; i++) {
        colors[i].b = p[at + i * 3];
        colors[i].g = p[at + i * 3 + 1];
        colors[i].r = p[at + i * 3 + 2];
    }
    colorTable(colors, true, table);
    data.resize(w * h);
    for (i = 0; i < w * h; i++) {
        int row = p[17] & 0x20 ? i / w : h - 1 - i / w;

        data[i] = table[p[at + 768 + row * w + i % w]];
    }
    exportOne(name, data, w, h);
}

/* See modelLoad and fontLoad for the chunks: size, number, data. */
static void exportChunks(const std::string &name, const u_char *p, size_t size, int *count)
{
    while (size >= 8) {
        size_t length = (size_t)read32(p);
        int id = read32(p + 4);

        if (length < 8 || length > size)
            return;
        if (id == 1 || id == 2)
            exportChunks(name, p + 8, length - 8, count);
        else if (id == 3 && length - 8 >= 4 + PAGE_SIZE + 256 * sizeof(Color)) {
            std::vector<uint32_t> data(PAGE_SIZE);
            uint32_t table[256];
            char number[16];

            colorTable((const Color *)(p + 12 + PAGE_SIZE), false, table);
            for (int i = 0; i < PAGE_SIZE; i++)
                data[i] = table[p[12 + i]];
            SDL_snprintf(number, sizeof(number), "-%02d", ++*count);
            exportOne(name + number, data, PAGE_W, PAGE_W);
        } else if (id == 0x14)
            exportTga(name, p + 8, length - 8);
        p += length;
        size -= length;
    }
}

int texturesExport(std::string *folder)
{
    static const char *const names[] = {
        "wave\\wave.sfp", "wave\\vehicles.sfp", "wave\\hud_high.tga", "wave\\hud_low.tga", "wave\\hw_small.txt", "wave\\hw_medium.txt",
        "slumber\\slumber.sfp", "slumber\\vehicles.sfp", "slumber\\hud_high.tga", "slumber\\hud_low.tga", "slumber\\hw_small.txt",
        "slumber\\hw_medium.txt", "office\\office.sfp", "office\\vehicles.sfp", "office\\hud_high.tga", "office\\hud_low.tga",
        "office\\hw_small.txt", "office\\hw_medium.txt"
    };          /* the menus are always drawn by the software renderer, which has no use for ours */

    *folder = exportFolder = below("textures-original");
    exported = 0;
    exportFailed = !HAVE_PNG || !SDL_CreateDirectory(exportFolder.c_str()) || !SDL_CreateDirectory(below("textures").c_str());
    for (const char *file : names) {
        FILE *f = exportFailed ? 0 : portOpen((std::string("data\\") + file).c_str(), "rb");
        std::vector<u_char> data;
        std::string name = file;
        u_char part[0x4000];
        size_t got;
        int count = 0;

        if (!f)
            continue;
        while ((got = fread(part, 1, sizeof(part), f)) > 0)
            data.insert(data.end(), part, part + got);
        fclose(f);
        std::replace(name.begin(), name.end(), '\\', '-');
        name.erase(name.size() - 4);
        if (strstr(file, ".tga"))
            exportTga(name, data.data(), data.size());
        else
            exportChunks(name, data.data(), data.size(), &count);
    }
    return exportFailed ? -1 : exported;
}
