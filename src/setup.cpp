/* The first start: the player shows us their copy of the game, and its files are copied to the user's folder. The music is only on the CD, as
   audio tracks, which become track02.wav to track05.wav. */
#include <algorithm>
#include <deque>
#include <memory>
#include "dd.h"
#include "disc.h"
#include "options.h"
#include "setup.h"

#define TITLE "Hot Wheels Micro Racers"
#define FIRST_TRACK 2
#define LAST_TRACK 5
#define DEPTH_MAX 4             /* how far below the chosen folder the files are looked for */
#define FOLDERS_MAX 3000
#define FILE_MAX_SIZE (256 << 20)

typedef struct {
    int files, tracks;
    bool cancelled;
    std::string error;
} Result;

/* Without one of these the game would end or show nothing. */
static const char *const needed[] = {
    "acc.dat", "shock.bin", "sinus.sin", "intro/intro.tga", "intro/mattel.tga", "intro/uds.tga", "loading/objects.sfp", "loading/office.tga",
    "loading/slumber.tga", "loading/wave.tga", "loading/split_office.tga", "loading/split_slumber.tga", "loading/split_wave.tga", "menu/cars.sfp",
    "menu/objects.sfp", "menu/mainmenu.tga", "menu/sprites.tga", "menu/curtain_normal.tga", "menu/curtain_shadow.tga", "menu/physics.dat",
    "menu/shade.tab", "office/ai.dat", "office/hud_high.tga", "office/hud_low.tga", "office/hw_medium.txt", "office/hw_small.txt",
    "office/office.sfp", "office/shade.tab", "office/vehicles.sfp", "slumber/ai.dat", "slumber/hud_high.tga", "slumber/hud_low.tga",
    "slumber/hw_medium.txt", "slumber/hw_small.txt", "slumber/slumber.sfp", "slumber/shade.tab", "slumber/vehicles.sfp", "wave/ai.dat",
    "wave/hud_high.tga", "wave/hud_low.tga", "wave/hw_medium.txt", "wave/hw_small.txt", "wave/wave.sfp", "wave/shade.tab", "wave/vehicles.sfp"
};

std::string dataMissing(const std::string &folder)
{
    for (size_t i = 0; i < SDL_arraysize(needed); i++) {
        std::string name = std::string("data/") + needed[i];

        if (!fileBelow(folder, name.c_str()))
            return name;
    }
    return "";
}

static std::string userPath(const char *name)
{
    std::string path = options.user;

    if (!path.empty() && path[path.size() - 1] != '/' && path[path.size() - 1] != '\\')
        path += "/";
    return path + name;
}

std::string setupFolder(void)
{
    return userPath("game");
}

/* ---- progress ---- */

static SDL_Window *window;
static SDL_Renderer *renderer;
static bool cancelled;
static uint64_t drawn;

static void progressBegin(void)
{
    cancelled = false;
    drawn = 0;
    if (dd.renderer || options.headless || launched)
        return;
    if (!SDL_CreateWindowAndRenderer(TITLE, 640, 160, 0, &window, &renderer))
        SDL_Log("No window: %s", SDL_GetError());
}

static void progressEnd(void)
{
    if (renderer)
        SDL_DestroyRenderer(renderer);
    if (window)
        SDL_DestroyWindow(window);
    renderer = NULL;
    window = NULL;
}

/* Returns false if the player wants to stop. "part" is from 0 to 1. */
static bool progress(const std::string &line, float part)
{
    SDL_Renderer *to = dd.renderer ? dd.renderer : renderer;
    float middle = dd.renderer ? dd.height / 2.0f : 80, left = (dd.renderer ? dd.width : 640) / 2.0f - 260;
    SDL_FRect box = {left - 20, middle - 60, 560, 120}, frame = {left, middle, 520, 18}, bar = {left + 3, middle + 3, 514 * SDL_clamp(part, 0.0f, 1.0f), 12};
    SDL_Event event;

    if (!to || cancelled || SDL_GetTicks() - drawn < 40)
        return !cancelled;
    drawn = SDL_GetTicks();
    SDL_PumpEvents();
    while (SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_DOWN) > 0)
        cancelled = cancelled || event.key.scancode == SDL_SCANCODE_ESCAPE;
    if (window)
        while (SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_EVENT_WINDOW_CLOSE_REQUESTED, SDL_EVENT_WINDOW_CLOSE_REQUESTED) > 0)
            cancelled = true;
    if (SDL_HasEvent(SDL_EVENT_QUIT))
        cancelled = true;
    if (window) {
        SDL_SetRenderDrawColor(to, 16, 22, 48, 255);
        SDL_RenderClear(to);
        SDL_FlushEvent(SDL_EVENT_QUIT);
    }
    SDL_SetRenderDrawColor(to, 16, 22, 48, 255);
    SDL_RenderFillRect(to, &box);
    SDL_SetRenderDrawColor(to, 255, 255, 255, 255);
    SDL_RenderDebugText(to, left, middle - 30, line.c_str());
    SDL_RenderRect(to, &frame);
    SDL_RenderDebugText(to, left, middle + 34, "Esc: cancel");
    SDL_SetRenderDrawColor(to, 200, 40, 30, 255);
    SDL_RenderFillRect(to, &bar);
    SDL_RenderPresent(to);
    return !cancelled;
}

/* ---- copying ---- */

/* A name from a CD becomes one on the computer. */
static bool nameGood(const std::string &name)
{
    if (name.empty() || name == "." || name == ".." || name.size() > 100)
        return false;
    for (size_t i = 0; i < name.size(); i++)
        if ((uint8_t)name[i] < 32 || strchr("/\\:*?\"<>|", name[i]))
            return false;
    return true;
}

static bool isNamed(const Item &item, const char *name)
{
    return !SDL_strcasecmp(item.name.c_str(), name);
}

/* Find the folder DATA, below "top" or that itself. */
static bool dataLocate(Source *source, const Item &top, int depth, Item *found)
{
    std::deque<std::pair<Item, int>> folders;
    int count;

    folders.push_back(std::make_pair(top, 0));
    for (count = 0; !folders.empty() && count < FOLDERS_MAX; count++) {
        std::pair<Item, int> next = folders.front();
        std::vector<Item> items;
        bool sinus = false, menu = false;

        folders.pop_front();
        source->List(next.first, &items);
        for (size_t i = 0; i < items.size(); i++) {
            sinus = sinus || (!items[i].folder && isNamed(items[i], "sinus.sin"));
            menu = menu || (items[i].folder && isNamed(items[i], "menu"));
            if (items[i].folder && next.second < depth)
                folders.push_back(std::make_pair(items[i], next.second + 1));
        }
        if (sinus && menu) {
            *found = next.first;
            return true;
        }
    }
    return false;
}

typedef struct {
    Item item;
    std::string to;
} Copy;

/* Everything in a folder. The file that the others are recognised by comes last, so that half a copy is not taken for a whole one. */
static void copyList(Source *source, const Item &folder, const std::string &to, int depth, std::vector<Copy> *copies)
{
    std::vector<Item> items;

    source->List(folder, &items);
    for (size_t i = 0; i < items.size(); i++) {
        Copy copy = {items[i], to};

        if (!nameGood(items[i].name) || copies->size() > 5000)
            continue;
        copy.to += "/";
        for (size_t j = 0; j < items[i].name.size(); j++)
            copy.to += (char)SDL_tolower((uint8_t)items[i].name[j]);
        if (!items[i].folder)
            copies->push_back(copy);
        else if (depth < DEPTH_MAX)
            copyList(source, items[i], copy.to, depth + 1, copies);
    }
    if (!depth)
        std::stable_partition(copies->begin(), copies->end(), [](const Copy &copy) { return !isNamed(copy.item, "sinus.sin"); });
}

static std::string writeError(const std::string &path)
{
    return "Could not write " + path + ". Is the disk full?";
}

static bool moveInto(SDL_IOStream *io, const std::string &path, bool good)
{
    std::string part = path + ".part";

    good = SDL_CloseIO(io) && good;
    if (good && SDL_RenamePath(part.c_str(), path.c_str()))
        return true;
    SDL_RemovePath(part.c_str());
    return false;
}

static bool fileCopy(Source *source, const Copy &copy, const std::string &line, float from, float to, Result *result)
{
    std::vector<char> data(1 << 16);
    std::string folder = copy.to.substr(0, copy.to.find_last_of('/'));
    SDL_IOStream *io;
    int64_t at;
    bool good = true;

    if (copy.item.size > FILE_MAX_SIZE) {
        result->error = copy.item.name + " is too large, so this can't be the game.";
        return false;
    }
    SDL_CreateDirectory(folder.c_str());
    io = SDL_IOFromFile((copy.to + ".part").c_str(), "wb");
    if (!io) {
        result->error = writeError(copy.to);
        return false;
    }
    for (at = 0; at < copy.item.size && good; at += data.size()) {
        int size = (int)std::min<int64_t>(data.size(), copy.item.size - at);

        if (!progress(line, from + (to - from) * at / copy.item.size)) {
            result->cancelled = true;
            good = false;
        } else if (!source->Read(copy.item, at, data.data(), size)) {
            result->error = "Could not read " + copy.item.name + ". The disc or the image may be damaged.";
            good = false;
        } else if (SDL_WriteIO(io, data.data(), size) != (size_t)size) {
            result->error = writeError(copy.to);
            good = false;
        }
    }
    if (moveInto(io, copy.to, good))
        return true;
    if (good)
        result->error = writeError(copy.to);
    return false;
}

static bool wavHead(SDL_IOStream *io, int rate, uint32_t bytes)
{
    return SDL_WriteU32LE(io, 0x46464952) && SDL_WriteU32LE(io, bytes + 36) && SDL_WriteU32LE(io, 0x45564157) && SDL_WriteU32LE(io, 0x20746d66) &&
           SDL_WriteU32LE(io, 16) && SDL_WriteU16LE(io, 1) && SDL_WriteU16LE(io, 2) && SDL_WriteU32LE(io, rate) && SDL_WriteU32LE(io, rate * 4) &&
           SDL_WriteU16LE(io, 4) && SDL_WriteU16LE(io, 16) && SDL_WriteU32LE(io, 0x61746164) && SDL_WriteU32LE(io, bytes);
}

static bool trackCopy(Source *source, int number, Result *result)
{
    std::unique_ptr<MusicFile> music(source->Track(number));
    std::vector<short> samples(4096 * 2);
    std::string path = userPath("music/track0") + std::to_string(number) + ".wav";
    uint32_t bytes = 0;
    SDL_IOStream *io;
    bool good;
    int got = 0;

    if (!music) {
        result->error = "Track " + std::to_string(number) + " can not be read.";
        return false;
    }
    SDL_CreateDirectory(userPath("music").c_str());
    io = SDL_IOFromFile((path + ".part").c_str(), "wb");
    if (!io) {
        result->error = writeError(path);
        return false;
    }
    good = wavHead(io, music->rate, 0);
    while (good && bytes < 0x40000000 && (got = music->Read(samples.data(), 4096)) > 0) {
        char line[80];
        int seconds = bytes / 4 / music->rate;

        SDL_snprintf(line, sizeof(line), "Copying music: track %d of %d, %d:%02d", number, LAST_TRACK, seconds / 60, seconds % 60);
        if (!progress(line, (number - FIRST_TRACK) / (float)(LAST_TRACK - FIRST_TRACK + 1))) {
            result->cancelled = true;
            break;
        }
        for (int i = 0; SDL_BYTEORDER == SDL_BIG_ENDIAN && i < got * 2; i++)
            samples[i] = SDL_Swap16(samples[i]);
        good = SDL_WriteIO(io, samples.data(), got * 4) == (size_t)got * 4;
        bytes += got * 4;
    }
    good = good && SDL_SeekIO(io, 0, SDL_IO_SEEK_SET) == 0 && wavHead(io, music->rate, bytes);
    if (good && !result->cancelled && !bytes) {
        result->error = "Track " + std::to_string(number) + " can not be read.";
        moveInto(io, path, false);
        return false;
    }
    if (moveInto(io, path, good && !result->cancelled))
        return true;
    if (!result->cancelled)
        result->error = writeError(path);
    return false;
}

static void tracksCopy(Source *source, Result *result)
{
    for (int i = FIRST_TRACK; i <= LAST_TRACK; i++) {
        if (!source->HasTrack(i))
            continue;
        if (!trackCopy(source, i, result))
            return;
        result->tracks++;
    }
}

/* Music files in a folder: those that the game would play. */
static void musicCopy(Source *source, const Item &folder, Result *result)
{
    std::vector<Item> items;

    source->List(folder, &items);
    for (size_t i = 0; i < items.size(); i++) {
        const std::string &name = items[i].name;
        Copy copy = {items[i], userPath("music/")};
        int number;

        if (items[i].folder || name.size() < 8 || SDL_strncasecmp(name.c_str(), "track0", 6) || !musicKnows(name.c_str() + 7))
            continue;
        number = name[6] - '0';
        if (number < FIRST_TRACK || number > LAST_TRACK)
            continue;
        for (size_t j = 0; j < name.size(); j++)
            copy.to += (char)SDL_tolower((uint8_t)name[j]);
        if (!fileCopy(source, copy, "Copying music: " + name, 0, 1, result))
            return;
        result->tracks++;
    }
}

static bool gameCopy(Source *source, const Item &data, Result *result)
{
    std::vector<Copy> copies;

    copyList(source, data, setupFolder() + "/data", 0, &copies);
    for (size_t i = 0; i < copies.size(); i++) {
        if (!fileCopy(source, copies[i], "Copying the game: " + copies[i].item.name, i / (float)copies.size(), (i + 1) / (float)copies.size(), result))
            return false;
        result->files++;
    }
    return true;
}

static std::string parentOf(const std::string &path)
{
    std::string folder = path;
    size_t at;

    while (folder.size() > 1 && (folder[folder.size() - 1] == '/' || folder[folder.size() - 1] == '\\'))
        folder.erase(folder.size() - 1);
    at = folder.find_last_of("/\\");
    return at == std::string::npos ? "" : folder.substr(0, at + 1);
}

/* An image in a folder without the game; one with a list of tracks is the better one. */
static std::string imageIn(Source *source, const Item &top)
{
    std::vector<Item> items;
    std::string found;

    source->List(top, &items);
    for (size_t i = 0; i < items.size(); i++) {
        const std::string &name = items[i].name;
        const char *end = name.size() > 4 ? name.c_str() + name.size() - 4 : "";

        if (items[i].folder || !isImage(name))
            continue;
        if (!SDL_strcasecmp(end, ".cue") || !SDL_strcasecmp(end, ".ccd"))
            return items[i].path;
        if (found.empty())
            found = items[i].path;
    }
    return found;
}

/* Take what is wanted from a file or folder of the player. */
static void import(const std::string &path, bool game, bool music, Result *result)
{
    std::unique_ptr<Source> source, drive;
    Item top, data, sub;
    bool found = false;

    portLog("Import", path.c_str());
    if (!isFolder(path)) {
        if (!SDL_GetPathInfo(path.c_str(), NULL)) {
            result->error = path + " was not found.";
            return;
        }
        source.reset(imageOpen(path, &result->error));
        if (!source)
            return;
        if (game) {
            if (!source->Root(&top) || !dataLocate(source.get(), top, DEPTH_MAX, &data)) {
                result->error = "The game's DATA folder is not on this disc image.\nIf it only has an installer on it, install the game first "
                                "and choose the folder it was installed to.";
                return;
            }
            if (!gameCopy(source.get(), data, result))
                return;
        }
        if (music)
            tracksCopy(source.get(), result);
        return;
    }
    source.reset(folderOpen(path));
    source->Root(&top);
    if (game) {
        found = dataLocate(source.get(), top, DEPTH_MAX, &data);
        if (!found) {           /* a folder inside of DATA */
            Item above = top;

            above.path = parentOf(path);
            found = !above.path.empty() && dataLocate(source.get(), above, 0, &data);
        }
    }
    if (!found && imageIn(source.get(), top) != "") {
        import(imageIn(source.get(), top), game, music, result);
        return;
    }
    if (game && !found) {
        result->error = "The game's DATA folder is not in\n" + path + "\n\nChoose the folder the game was installed to. It has HotWheels.exe and DATA in it.";
        return;
    }
    if (game && !gameCopy(source.get(), data, result))
        return;
    if (!music)
        return;
    drive.reset(driveOpen(path));
    if (drive)
        tracksCopy(drive.get(), result);
    if (result->tracks || result->cancelled || !result->error.empty())
        return;
    musicCopy(source.get(), top, result);
    sub = top;
    sub.path = (found ? parentOf(data.path) : path + "/") + "music";
    if (!result->tracks && result->error.empty() && isFolder(sub.path))
        musicCopy(source.get(), sub, result);
    if (!result->tracks && result->error.empty() && isFolder(sub.path = (found ? parentOf(data.path) : path + "/") + "MUSIC"))
        musicCopy(source.get(), sub, result);
}

static Result importShown(const std::string &path, bool game, bool music)
{
    Result result = {0, 0, false, ""};

    progressBegin();
    import(path, game, music, &result);
    progressEnd();
    if (result.cancelled)
        result.error = "Cancelled.";
    if (game && result.error.empty()) {
        std::string missing = dataMissing(setupFolder());

        if (!missing.empty())
            result.error = "This copy of the game is not complete: " + missing + " is missing.";
    }
    portLog("Import", ("files " + std::to_string(result.files) + ", tracks " + std::to_string(result.tracks) + " " + result.error).c_str());
    return result;
}

bool setupImage(const std::string &path, std::string *error)
{
    Result result = importShown(path, true, options.music[0] == 0);

    /* The music is not needed. */
    if (!result.error.empty() && !dataMissing(setupFolder()).empty()) {
        *error = result.error;
        return false;
    }
    return true;
}

/* ---- questions ---- */

enum { ANSWER_NONE, ANSWER_FOLDER, ANSWER_IMAGE, ANSWER_FAILED };

static int ask(const std::string &text, const char *no)
{
    const SDL_MessageBoxButtonData buttons[] = {
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, ANSWER_FOLDER, "Folder or CD"},
        {0, ANSWER_IMAGE, "Disc image"},
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, ANSWER_NONE, no}
    };
    SDL_MessageBoxData data = {SDL_MESSAGEBOX_INFORMATION, dd.window, TITLE, text.c_str(), SDL_arraysize(buttons), buttons, NULL};
    int answer = ANSWER_NONE;

    if (!SDL_ShowMessageBox(&data, &answer)) {
        SDL_Log("No message box: %s", SDL_GetError());
        return ANSWER_FAILED;
    }
    return answer < 0 ? ANSWER_NONE : answer;
}

typedef struct {
    SDL_AtomicInt done;
    std::string path, error;
} SetupChoice;

static void SDLCALL chosen(void *data, const char *const *files, int filter)
{
    SetupChoice *choice = (SetupChoice *)data;

    if (!files)
        choice->error = SDL_GetError();
    else if (files[0])
        choice->path = files[0];
    SDL_SetAtomicInt(&choice->done, 1);
}

/* The dialog of the system. Empty = none was chosen. */
static std::string choose(bool folder, std::string *error)
{
    static const SDL_DialogFileFilter filters[] = {{"Disc images", "cue;ccd;iso;bin;img;mdf;CUE;CCD;ISO;BIN;IMG;MDF"}, {"All files", "*"}};
    SetupChoice choice;

    SDL_SetAtomicInt(&choice.done, 0);
    if (folder)
        SDL_ShowOpenFolderDialog(chosen, &choice, dd.window, NULL, false);
    else
        SDL_ShowOpenFileDialog(chosen, &choice, dd.window, filters, SDL_arraysize(filters), NULL, false);
    while (!SDL_GetAtomicInt(&choice.done)) {
        SDL_PumpEvents();
        SDL_Delay(10);
    }
    if (!choice.error.empty())
        *error = "The dialog for choosing files does not work here (" + choice.error + ").";
    return choice.path;
}

bool setupAsk(const std::string &why)
{
    std::string text = why + "\n\nChoose the folder where the game is installed, the CD, or a disc image (.cue, .ccd or .iso).\n"
                       "The files are copied. Nothing is changed in your copy.";
    Result result;

    for (;;) {
        std::string error, path;
        int answer = ask(text, "Quit");

        if (answer == ANSWER_NONE) {
            SDL_Quit();
            _Exit(0);           /* not exit: that would save high scores, and those would hide the ones of a copy that is chosen later */
        }
        if (answer == ANSWER_FAILED)
            return false;
        path = choose(answer == ANSWER_FOLDER, &error);
        if (!error.empty())
            text = error + "\n\nYou can also start the game with --data=FOLDER, the folder with DATA in it, or --data=IMAGE.cue.";
        if (path.empty())
            continue;
        result = importShown(path, true, true);
        if (dataMissing(setupFolder()).empty() && result.files)
            break;
        text = result.error + "\n\nPlease choose again.";
    }
    text = result.error.empty() ? "" : "The game is ready, but not all of the music: " + result.error + "\n\n";
    if (text.empty() && result.tracks)
        return true;
    if (text.empty())
        text = "The game is ready, but no music was found there. The music is only on the CD, as audio tracks.\n"
               "An installed copy and an .iso don't have it.\n\n";
    text += "You can add it now from the CD or from a .cue or .ccd image,\nor later with F1 in the menu.";
    for (;;) {
        std::string error, path;
        int answer = ask(text, "Skip");

        if (answer == ANSWER_NONE || answer == ANSWER_FAILED)
            return true;
        path = choose(answer == ANSWER_FOLDER, &error);
        if (path.empty()) {
            text = error.empty() ? text : error;
            continue;
        }
        result = importShown(path, false, true);
        if (result.tracks && result.error.empty())
            return true;
        text = (result.error.empty() ? "There is no music in " + path + "." : result.error) + "\n\nPlease choose again, or play without music.";
    }
}

std::string setupMusic(void)
{
    std::string error, path;
    Result result = {0, 0, false, ""};
    int answer = ask("Where is the music? It is on the game's CD, as audio tracks.\nChoose the CD, a .cue or .ccd image of it, or a folder with "
                     "track02 to track05 as .ogg or .wav.", "Cancel");

    if (answer == ANSWER_NONE || answer == ANSWER_FAILED)
        return "";
    path = choose(answer == ANSWER_FOLDER, &error);
    if (path.empty() && error.empty())
        return "";
    if (error.empty()) {
        result = importShown(path, false, true);
        error = result.cancelled || result.tracks ? result.error : !result.error.empty() ? result.error : "There is no music in\n" + path;
    }
    if (!error.empty() && !result.cancelled)
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, TITLE, error.c_str(), dd.window);
    return !error.empty() ? "" : std::to_string(result.tracks) + (result.tracks == 1 ? " track" : " tracks") + " added.";
}
