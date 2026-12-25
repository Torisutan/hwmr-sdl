/* The options, files, clock and random numbers of the port, and the scripts for tests. */
#include <SDL3/SDL.h>
#include <string>
#include <set>
#include <vector>
#include "options.h"
#include "disc.h"
#include "setup.h"
#include "dd.h"
#include "input.h"
#include "controls.h"
#include "net.h"

extern "C" int debugLog;
extern "C" uint32_t stateHash(FILE *details);
extern char keyNames[256][20];

Options options;
bool launched;
bool soundMuted;

/* ---- options ---- */

static bool readBool(const char *value)
{
    return !value || !*value || (SDL_strcasecmp(value, "0") && SDL_strcasecmp(value, "no") && SDL_strcasecmp(value, "off") && SDL_strcasecmp(value, "false"));
}

/* The whole screen as in the original, but RecompLauncher's players expect a window unless they came from its full-screen view. */
static bool windowAuto(void)
{
    const char *mode = SDL_getenv("RECOMPLAUNCHER_MODE");

    return launched && mode && !strcmp(mode, "desktop");
}

/* By kind. */
static const char *const carWords[] = {"deora", "track-t", "hauler", "semifast", "tail-dragger", "turbo-flame", "whatta-drag"};

/* Returns false if there is no such option. */
bool optionSet(const char *name, const char *value)
{
    const char *text = value ? value : "";

    if (!strcmp(name, "window"))
        options.window = !SDL_strcasecmp(text, "auto") ? windowAuto() : readBool(value);
    else if (!strcmp(name, "hardware"))
        options.hardware = !SDL_strcasecmp(text, "menu") ? -1 : readBool(value);
    else if (!strcmp(name, "size"))
        sscanf(text, "%dx%d", &options.windowWidth, &options.windowHeight);
    else if (!strcmp(name, "vsync"))
        options.vsync = readBool(value);
    else if (!strcmp(name, "renderer"))
        SDL_strlcpy(options.renderer, text, sizeof(options.renderer));
    else if (!strcmp(name, "filter"))
        options.scaleMode = !SDL_strcasecmp(text, "nearest") ? SDL_SCALEMODE_NEAREST :
#if SDL_VERSION_ATLEAST(3, 4, 0)
                            !SDL_strcasecmp(text, "sharp") ? SDL_SCALEMODE_PIXELART :
#endif
                            SDL_SCALEMODE_LINEAR;
    else if (!strcmp(name, "scale"))
        options.scale = atoi(text);
    else if (!strcmp(name, "antialias"))
        options.antialias = atoi(text) >= 4 ? 4 : atoi(text) >= 2 ? 2 : 0;
    else if (!strcmp(name, "perspective"))
        options.perspective = readBool(value);
    else if (!strcmp(name, "aspect")) {
        float w = 0, h = 0;

        if (!SDL_strcasecmp(text, "auto"))
            options.aspect = ASPECT_SCREEN;
        else if (sscanf(text, "%f:%f", &w, &h) == 2 && w > 0 && h > 0)
            options.aspect = w * 3 == h * 4 ? ASPECT_ORIGINAL : w / h;
        else
            return false;
    } else if (!strcmp(name, "sound-volume"))
        options.soundVolume = atoi(text);
    else if (!strcmp(name, "music-volume"))
        options.musicVolume = atoi(text);
    else if (!strcmp(name, "smooth"))
        options.smooth = readBool(value);
    else if (!strcmp(name, "opponents"))
        options.opponents = SDL_clamp(atoi(text), 0, 3);
    else if (!strcmp(name, "players"))
        options.players = SDL_clamp(atoi(text), 2, 4);
    else if (!strcmp(name, "player3") || !strcmp(name, "player4")) {
        if (SDL_strcasecmp(text, "gamepad") && SDL_strcasecmp(text, "keyboard"))
            return false;
        options.gamepads[name[6] - '3'] = !SDL_strcasecmp(text, "gamepad");
    } else if (!strcmp(name, "car3") || !strcmp(name, "car4")) {
        int i;

        for (i = -1; i < (int)SDL_arraysize(carWords) && SDL_strcasecmp(text, i < 0 ? "random" : carWords[i]); i++)
            ;
        if (i == SDL_arraysize(carWords))
            return false;
        options.kinds[name[3] - '3'] = i;
    } else if (!strcmp(name, "ghost"))
        options.ghost = readBool(value);
    else if (!strcmp(name, "replay"))
        SDL_strlcpy(options.replay, text, sizeof(options.replay));
    else if (!strcmp(name, "rumble"))
        options.rumble = readBool(value);
    else if (!strcmp(name, "rumble-strength"))
        options.rumbleStrength = SDL_clamp(atoi(text), 0, 100);
    else if (!strcmp(name, "dead-zone"))
        options.deadZone = SDL_clamp(atoi(text), 0, 90);
    else if (!strcmp(name, "stick-steering"))
        options.stickSteering = SDL_clamp(atoi(text), 10, 300);
    else if (!strcmp(name, "mouse-steering"))
        options.mouseSteering = SDL_clamp(atoi(text), 10, 300);
    else if (isControl(name))
        return controlSet(name, text);
    else if (!strcmp(name, "data"))
        SDL_strlcpy(options.data, text, sizeof(options.data));
    else if (!strcmp(name, "user"))
        SDL_strlcpy(options.user, text, sizeof(options.user));
    else if (!strcmp(name, "music"))
        SDL_strlcpy(options.music, text, sizeof(options.music));
    else if (!strcmp(name, "log"))
        debugLog = readBool(value);
    else if (!strcmp(name, "fixes"))
        fixBugs = readBool(value);
    else if (!strcmp(name, "textures"))
        options.textures = readBool(value);
    else if (!strcmp(name, "export-textures"))
        options.exportTextures = readBool(value);
    else if (!strcmp(name, "view-distance"))
        viewAll = !SDL_strcasecmp(text, "full");
    else if (!strcmp(name, "network"))
        options.network = readBool(value);
    else if (!strcmp(name, "name"))
        options.name = netName(text);
    else if (!strcmp(name, "address"))
        options.address = text;
    else if (!strcmp(name, "port"))
        options.port = SDL_clamp(atoi(text), 1, 65535);
    else if (!strcmp(name, "host"))
        options.host = value && *value ? SDL_clamp(atoi(text), 0, PLAYERS) : 1;
    else if (!strcmp(name, "join"))
        options.join = text;
    else if (!strcmp(name, "headless"))
        options.headless = options.scripted = readBool(value);
    else if (!strcmp(name, "step"))
        options.step = atoi(text);
    else if (!strcmp(name, "seed"))
        options.seed = strtoul(text, NULL, 0);
    else if (!strcmp(name, "script")) {
        SDL_strlcpy(options.script, text, sizeof(options.script));
        options.scripted = true;
    } else if (!strcmp(name, "record")) {
        SDL_strlcpy(options.record, text, sizeof(options.record));
        options.scripted = options.paced = true;
    } else if (!strcmp(name, "hash"))
        SDL_strlcpy(options.hash, text, sizeof(options.hash));
    else
        return false;
    return true;
}

/* fopen for names in UTF-8, which Windows does not take. */
FILE *pathOpen(const char *path, const char *mode)
{
#ifdef _WIN32
    wchar_t *wide = (wchar_t *)SDL_iconv_string("UTF-16LE", "UTF-8", path, SDL_strlen(path) + 1);
    wchar_t wideMode[8];
    FILE *file;
    int i;

    for (i = 0; i < 7 && mode[i]; i++)
        wideMode[i] = mode[i];
    wideMode[i] = 0;
    file = wide ? _wfopen(wide, wideMode) : NULL;
    SDL_free(wide);
    return file;
#else
    return fopen(path, mode);
#endif
}

/* In the words that optionSet reads. */
std::string optionGet(const char *name)
{
    char text[40];

    if (isControl(name))
        return controlGet(name);
    if (!strcmp(name, "window"))
        return options.window ? "1" : "0";
    if (!strcmp(name, "aspect")) {
        static const char *const known[] = {"16:10", "16:9", "21:9"};

        if (options.aspect == ASPECT_ORIGINAL)
            return "4:3";
        if (options.aspect == ASPECT_SCREEN)
            return "auto";
        for (const char *shape : known) {
            float w, h;

            if (sscanf(shape, "%f:%f", &w, &h) == 2 && SDL_fabsf(options.aspect - w / h) < 0.001f)
                return shape;
        }
        SDL_snprintf(text, sizeof(text), "%g:1", options.aspect);
        return text;
    }
    if (!strcmp(name, "filter"))
        return options.scaleMode == SDL_SCALEMODE_NEAREST ? "nearest" : options.scaleMode == SDL_SCALEMODE_LINEAR ? "linear" : "sharp";
    if (!strcmp(name, "smooth"))
        return options.smooth ? "1" : "0";
    if (!strcmp(name, "perspective"))
        return options.perspective ? "1" : "0";
    if (!strcmp(name, "vsync"))
        return options.vsync ? "1" : "0";
    if (!strcmp(name, "opponents"))
        return std::to_string(options.opponents);
    if (!strcmp(name, "players"))
        return std::to_string(options.players);
    if (!strcmp(name, "player3") || !strcmp(name, "player4"))
        return options.gamepads[name[6] - '3'] ? "gamepad" : "keyboard";
    if (!strcmp(name, "car3") || !strcmp(name, "car4")) {
        int kind = options.kinds[name[3] - '3'];

        return kind < 0 ? "random" : carWords[kind];
    }
    if (!strcmp(name, "name"))
        return options.name;
    if (!strcmp(name, "address"))
        return options.address;
    if (!strcmp(name, "ghost"))
        return options.ghost ? "1" : "0";
    if (!strcmp(name, "rumble"))
        return options.rumble ? "1" : "0";
    if (!strcmp(name, "rumble-strength"))
        return std::to_string(options.rumbleStrength);
    if (!strcmp(name, "dead-zone"))
        return std::to_string(options.deadZone);
    if (!strcmp(name, "stick-steering"))
        return std::to_string(options.stickSteering);
    if (!strcmp(name, "mouse-steering"))
        return std::to_string(options.mouseSteering);
    if (!strcmp(name, "textures"))
        return options.textures ? "1" : "0";
    if (!strcmp(name, "view-distance"))
        return viewAll ? "full" : "normal";
    if (!strcmp(name, "fixes"))
        return fixBugs ? "1" : "0";
    if (!strcmp(name, "antialias"))
        return std::to_string(options.antialias);
    if (!strcmp(name, "scale"))
        return std::to_string(options.scale);
    if (!strcmp(name, "sound-volume"))
        return std::to_string(options.soundVolume);
    if (!strcmp(name, "music-volume"))
        return std::to_string(options.musicVolume);
    return "";
}

static std::set<std::string> commandNames;

void kindSave(int player, int kind)
{
    std::string name = "car" + std::to_string(player + 1);

    if (options.kinds[player - 2] == kind)
        return;
    options.kinds[player - 2] = kind;       /* the next race of a championship starts without the menu */
    if (!optionFixed(name.c_str()))
        optionSave(name.c_str(), optionGet(name.c_str()).c_str());
}

bool optionFixed(const char *name)
{
    return commandNames.count(name) != 0;
}

/* The name in a line of hwmr.ini; empty if it is a remark. */
static std::string iniName(const std::string &line)
{
    const char *space = " \t\r\n";
    size_t from = line.find_first_not_of(space), at = line.find('=');

    if (from == std::string::npos || line[from] == '#' || at == std::string::npos || at <= from)
        return "";
    return line.substr(from, line.find_last_not_of(space, at - 1) + 1 - from);
}

bool optionSave(const char *name, const char *value)
{
    char *path = portPath("hwmr.ini", 0);
    std::string all, line, fresh = std::string(name) + "=" + value + "\n";
    FILE *file;
    bool found = false, ok;
    int c;

    file = path ? pathOpen(path, "r") : NULL;
    if (path && !file) {        /* do not lose what is in it */
        free(path);
        return false;
    }
    free(path);
    while (file) {
        c = fgetc(file);
        if (c != EOF)
            line += (char)c;
        if (c == '\n' || c == EOF) {
            if (iniName(line) == name) {
                line = found ? "" : fresh;
                found = true;
            }
            all += line;
            line.clear();
        }
        if (c == EOF)
            break;
    }
    if (file)
        fclose(file);
    if (!found) {
        if (!all.empty() && all[all.size() - 1] != '\n')
            all += "\n";
        all += fresh;
    }
    file = portOpen("hwmr.ini", "w");
    if (!file)
        return false;
    ok = fwrite(all.data(), 1, all.size(), file) == all.size();
    return fclose(file) == 0 && ok;
}

static void iniRead(void)
{
    char *path = portPath("hwmr.ini", 0);
    char line[1200];
    FILE *file;

    file = path ? pathOpen(path, "r") : NULL;
    free(path);
    if (!file)
        return;
    while (fgets(line, sizeof(line), file)) {
        std::string text(line), name, value;
        size_t at = text.find('=');
        const char *space = " \t\r\n";

        if (text.find_first_not_of(space) == std::string::npos || text[text.find_first_not_of(space)] == '#' || at == std::string::npos)
            continue;
        name = text.substr(0, at);
        value = text.substr(at + 1);
        name.erase(0, name.find_first_not_of(space));
        name.erase(name.find_last_not_of(space) + 1);
        value.erase(0, value.find_first_not_of(space));
        value.erase(value.find_last_not_of(space) + 1);
        if (!optionSet(name.c_str(), value.c_str()))
            SDL_Log("hwmr.ini: unknown option %s", name.c_str());
    }
    fclose(file);
}

static void commandRead(int argc, char **argv)
{
    int i;

    for (i = 1; i < argc; i++) {
        std::string text(argv[i]);
        size_t at = text.find('=');

        if (text.compare(0, 2, "--") || !optionSet(text.substr(2, at == std::string::npos ? at : at - 2).c_str(), at == std::string::npos ? NULL : text.c_str() + at + 1)) {
            fprintf(stderr, "Unknown option %s. Options are given as --name or --name=value; see README.md.\n", argv[i]);
            exit(2);
        }
        commandNames.insert(text.substr(2, at == std::string::npos ? at : at - 2));
    }
}

/* The command line is read twice: it can name the folder of hwmr.ini, and it overrides that file. */
void optionsRead(int argc, char **argv)
{
    const char *data = SDL_getenv("RECOMPLAUNCHER_DATA");

    options.scaleMode = SDL_SCALEMODE_LINEAR;
    options.textures = true;
    options.opponents = 3;
    options.network = true;
    options.port = NET_PORT;
    options.players = 2;
    options.gamepads[0] = options.gamepads[1] = true;
    options.kinds[0] = options.kinds[1] = -1;
    options.soundVolume = 100;
    options.musicVolume = 100;
    options.rumbleStrength = 100;
    options.deadZone = 25;      /* as DirectInput was told by the original */
    options.stickSteering = 100;
    options.mouseSteering = 100;
    options.step = 4096;
    options.hardware = -1;
    launched = data && *data;
    options.window = windowAuto();
    commandRead(argc, argv);
    if (!options.user[0] && launched)
        SDL_strlcpy(options.user, data, sizeof(options.user));
    if (!options.user[0]) {
        char *path = SDL_GetPrefPath(NULL, "hwmr-sdl");

        SDL_strlcpy(options.user, path ? path : "", sizeof(options.user));
        SDL_free(path);
    }
    iniRead();
    commandRead(argc, argv);
    if (options.windowWidth <= 0 || options.windowHeight <= 0) {
        options.windowHeight = 720;
        options.windowWidth = options.aspect == ASPECT_ORIGINAL ? 960 : options.aspect == ASPECT_SCREEN ? 1280 : (int)(720 * options.aspect);
    }
}

/* ---- files ---- */

typedef struct {
    const char *name;
    std::string found;
} Search;

static SDL_EnumerationResult SDLCALL nameCompare(void *data, const char *folder, const char *name)
{
    Search *search = (Search *)data;

    if (SDL_strcasecmp(name, search->name))
        return SDL_ENUM_CONTINUE;
    search->found = name;
    return SDL_ENUM_SUCCESS;
}

/* Find a file below a folder in any case. Empty if it is not there; with "create" the missing part is taken as it is, in small letters. */
static std::string findBelow(std::string folder, const char *name, bool create)
{
    std::string path = folder, part;
    bool missing = false;

    if (path.empty())
        path = ".";
    if (path[path.size() - 1] == '/' || path[path.size() - 1] == '\\')
        path.erase(path.size() - 1);
    while (*name) {
        part.clear();
        while (*name && *name != '\\' && *name != '/')
            part += *name++;
        while (*name == '\\' || *name == '/')
            name++;
        if (part.empty())
            continue;
        if (part == "..")
            return "";
        if (!missing) {
            std::string direct = path + "/" + part;

            if (!SDL_GetPathInfo(direct.c_str(), NULL)) {
                Search search;

                search.name = part.c_str();
                SDL_EnumerateDirectory(path.c_str(), nameCompare, &search);
                if (search.found.empty()) {
                    if (!create)
                        return "";
                    missing = true;
                } else
                    part = search.found;
            }
        }
        if (missing)
            for (size_t i = 0; i < part.size(); i++)
                part[i] = SDL_tolower(part[i]);
        path += "/" + part;
        if (missing && *name)
            SDL_CreateDirectory(path.c_str());
    }
    return path;
}

extern "C" char *portPath(const char *name, int write)
{
    std::string path = findBelow(options.user, name, write != 0);

    if (path.empty() && !write)
        path = findBelow(options.data, name, false);
    return path.empty() ? NULL : strdup(path.c_str());
}

extern "C" FILE *portOpen(const char *name, const char *mode)
{
    char *path = portPath(name, mode[0] != 'r');
    FILE *file = path ? pathOpen(path, mode) : NULL;

    free(path);
    return file;
}

extern "C" int portExists(const char *name)
{
    char *path = portPath(name, 0);

    free(path);
    return path != NULL;
}

/* Only files in the user's folder can be removed. */
extern "C" int portRemove(const char *name)
{
    std::string path = findBelow(options.user, name, false);

    return !path.empty() && SDL_RemovePath(path.c_str()) ? 0 : -1;
}

extern "C" int portRename(const char *from, const char *to)
{
    std::string path = findBelow(options.user, from, false);

    return !path.empty() && SDL_RenamePath(path.c_str(), findBelow(options.user, to, true).c_str()) ? 0 : -1;
}

/* ---- log ---- */

#define LOGS 3              /* files that are kept */
#define LOG_LINES 2000

static FILE *logFile;
static int logLines;

/* A line for logs/hwmr.log in the user's folder. */
extern "C" void portLog(const char *title, const char *text)
{
    if (!logFile || logLines++ >= LOG_LINES)
        return;
    fprintf(logFile, "%s: %s\n", title, text);
    fflush(logFile);
}

static void SDLCALL logSDL(void *data, int category, SDL_LogPriority priority, const char *message)
{
    fprintf(stderr, "%s\n", message);
    portLog("SDL", message);
}

static void logOpen(void)
{
    char name[2][32];
    int i;

    SDL_SetLogOutputFunction(logSDL, NULL);
    if (options.headless)
        return;
    for (i = LOGS - 1; i > 0; i--) {
        SDL_snprintf(name[0], sizeof(name[0]), i > 1 ? "logs/hwmr.%d.log" : "logs/hwmr.log", i - 1);
        SDL_snprintf(name[1], sizeof(name[1]), "logs/hwmr.%d.log", i);
        if (!findBelow(options.user, name[0], false).empty()) {
            portRemove(name[1]);        /* Windows does not rename onto a file */
            portRename(name[0], name[1]);
        }
    }
    logFile = portOpen("logs/hwmr.log", "w");
    portLog("System", SDL_GetPlatform());
    portLog("SDL", SDL_GetRevision());
}

bool fileBelow(const std::string &folder, const char *name)
{
    return !findBelow(folder, name, false).empty();
}

static bool isData(const char *folder)
{
    return !findBelow(folder, "data\\sinus.sin", false).empty();
}

static int fatalResult = 1;

static bool dataUse(const std::string &folder)
{
    if (!isData(folder.c_str()))
        return false;
    SDL_strlcpy(options.data, folder.c_str(), sizeof(options.data));
    portLog("Data", options.data);
    return true;
}

static void dataFind(void)
{
    const char *base = SDL_GetBasePath();
    std::vector<std::string> folders;
    std::string why, missing;
    size_t i;

    if (options.data[0] && !isFolder(options.data) && isImage(options.data)) {
        if (dataMissing(setupFolder()).empty() || setupImage(options.data, &why))
            folders.push_back(setupFolder());
    } else if (options.data[0]) {
        folders.push_back(options.data);
        folders.push_back(std::string(options.data) + "/..");
    } else {
        folders.push_back(".");
        if (base) {
            folders.push_back(base);
            folders.push_back(std::string(base) + "..");
        }
        folders.push_back(setupFolder());
        folders.push_back(options.user);
    }
    for (i = 0; i < folders.size() && !dataUse(folders[i]); i++)
        ;
    if (i < folders.size()) {
        missing = dataMissing(options.data);
        if (missing.empty())
            return;
        why = "The game in\n" + std::string(options.data) + "\nis not complete: " + missing + " is missing.";
    } else if (why.empty())
        why = options.data[0] ? "The game's DATA folder is not in\n" + std::string(options.data) : "The files of the original game were not found.";
    if (!options.headless && !options.scripted && !launched) {
        if (setupAsk(why) && dataUse(setupFolder()))
            return;
    }
    fatalResult = EXIT_NO_DATA;
    portFatal("Hot Wheels Micro Racers", (why + "\n\nStart with --data=FOLDER, the folder that contains DATA, or --data=IMAGE.cue.").c_str());
}

/* ---- clock and random numbers ---- */

/* The clock of a script counts 1/64 of the units of the game, so that clockStep finds the step exactly. */
#define SCRIPT_RATE (163840 * 64)

static int64_t scriptClock;
static bool clockAsked;
static int frame;

extern "C" uint32_t portMillis(void)
{
    if (options.scripted)
        return (uint32_t)(scriptClock * 1000 / SCRIPT_RATE);
    return (uint32_t)SDL_GetTicks();
}

/* A script's clock goes on by itself if it is asked again in the same frame, for loops that wait. */
extern "C" int64_t portClock(void)
{
    if (options.scripted) {
        if (clockAsked)
            scriptClock += options.step * 64;
        clockAsked = true;
        return scriptClock;
    }
    return SDL_GetPerformanceCounter();
}

extern "C" int64_t portClockRate(void)
{
    return options.scripted ? SCRIPT_RATE : (int64_t)SDL_GetPerformanceFrequency();
}

extern "C" void portSleep(void)
{
    netPoll();
    if (!options.scripted)
        SDL_DelayPrecise(200000);
}

extern "C" uint32_t portRandState;
uint32_t portRandState = 1;

extern "C" void portSrand(unsigned seed)
{
    portRandState = options.seed ? options.seed : options.scripted ? 1 : seed;
}

extern "C" int portRand(void)
{
    portRandState = portRandState * 214013 + 2531011;
    return portRandState >> 16 & 0x7fff;
}

extern "C" int portStricmp(const char *a, const char *b)
{
    return SDL_strcasecmp(a, b);
}

extern "C" void portFatal(const char *title, const char *text)
{
    fprintf(stderr, "%s: %s\n", title, text);
    portLog(title, text);
    if (!options.headless && !(launched && fatalResult == EXIT_NO_DATA))     /* the launcher says it itself */
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, text, dd.window);
    if (fatalResult == EXIT_NO_DATA) {          /* nothing to save yet, see setupAsk */
        fflush(NULL);
        _Exit(fatalResult);
    }
    exit(fatalResult);
}

/* ---- scripts ---- */

/* A line of a script is the number of a frame, a word and what belongs to it:
     120 down RETURN        press a key; names as in keyNames, with _ for a space
     122 up RETURN
     130 tap RETURN         press it for two frames
     140 mouse 320 200      the place of the mouse
     141 move -5 0          its movement in the race
     142 type Text          into the field that is open on the network page
     142 button 0 1         the left button is pressed; 1 = the right one, 2 = the middle; 0 = released
     200 shot menu.bmp      write the picture
     200 screen all.bmp     write all that the window shows next
     300 quit */
typedef struct {
    int frame;
    std::string word, name;
    int a, b;
} Command;

static std::vector<Command> commands;
static size_t commandNext;
static FILE *recordFile;
static FILE *hashFile;

static int keyFind(const std::string &name)
{
    int i;

    for (i = 1; i < 256; i++) {
        std::string key(keyNames[i]);

        for (size_t j = 0; j < key.size(); j++)
            if (key[j] == ' ')
                key[j] = '_';
        if (!key.empty() && key == name)
            return i;
    }
    fprintf(stderr, "script: no key %s\n", name.c_str());
    exit(2);
}

static void scriptAdd(const Command &command)
{
    size_t at = commands.size();

    while (at > 0 && commands[at - 1].frame > command.frame)
        at--;
    commands.insert(commands.begin() + at, command);
}

static void scriptRead(void)
{
    FILE *file = pathOpen(options.script, "r");
    char line[1200], word[100], rest[1000];
    Command command;
    int count;

    if (!file) {
        fprintf(stderr, "Cannot open the script %s\n", options.script);
        exit(2);
    }
    while (fgets(line, sizeof(line), file)) {
        count = sscanf(line, "%d %99s %999s", &command.frame, word, rest);
        if (count < 2)
            continue;
        command.word = word;
        command.name = count > 2 ? rest : "";
        command.a = command.b = 0;
        if (command.word == "tap") {
            command.word = "down";
            scriptAdd(command);
            command.word = "up";
            command.frame += 2;
        } else if (command.word == "mouse" || command.word == "move" || command.word == "button")
            sscanf(line, "%*d %*s %d %d", &command.a, &command.b);
        scriptAdd(command);
    }
    fclose(file);
}

static void shotWrite(const char *name)
{
    SDL_Surface *surface;
    int x, y;

    surface = dd.HardwarePicture();
    if (!surface && (!dd.front || dd.hardware))
        return;
    if (!surface)
        surface = SDL_CreateSurface(dd.width, dd.height, SDL_PIXELFORMAT_XRGB8888);
    for (y = 0; !dd.hardware && y < dd.height; y++) {
        uint32_t *to = (uint32_t *)((u_char *)surface->pixels + y * surface->pitch);

        for (x = 0; x < dd.width; x++) {
            Color c = dd.shownPalette[dd.front[y * dd.pitch + x]];

            to[x] = c.r << 16 | c.g << 8 | c.b;
        }
    }
    if (!SDL_SaveBMP(surface, name))
        fprintf(stderr, "%s: %s\n", name, SDL_GetError());
    SDL_DestroySurface(surface);
}

void portStart(void)
{
    logOpen();
    dataFind();
    if (options.script[0])
        scriptRead();
    if (options.record[0])
        recordFile = pathOpen(options.record, "w");
    if (options.hash[0])
        hashFile = pathOpen(options.hash, "w");
}

/* Put the input of a script into the state that the events of SDL change otherwise. */
void portFrameBegin(void)
{
    static uint64_t start;

    if (!options.scripted)
        return;
    clockAsked = false;
    scriptClock += options.step * 64;
    if (options.paced) {
        uint64_t now = SDL_GetTicksNS();
        uint64_t due;

        if (!start)
            start = now;
        due = start + frame * (uint64_t)options.step * 100000 / 16384 * 1000;
        if (due > now)
            SDL_DelayPrecise(due - now);
    }
    for (; commandNext < commands.size() && commands[commandNext].frame <= frame; commandNext++) {
        Command &command = commands[commandNext];

        if (command.word == "down")
            inputKey(keyFind(command.name), true);
        else if (command.word == "up")
            inputKey(keyFind(command.name), false);
        else if (command.word == "mouse")
            inputMouse(command.a, command.b, 0, 0);
        else if (command.word == "move")
            inputMouse(mouseX, mouseY, command.a, command.b);
        else if (command.word == "button")
            inputButton(command.a, command.b != 0);
        else if (command.word == "type")
            netPageText(command.name.c_str());
        else
            break;
    }
}

void portRecord(const char *word, const char *name, int a, int b)
{
    if (!recordFile)
        return;
    if (name) {
        std::string key(name);

        for (size_t i = 0; i < key.size(); i++)
            if (key[i] == ' ')
                key[i] = '_';
        fprintf(recordFile, "%d %s %s\n", frame, word, key.c_str());
    } else
        fprintf(recordFile, "%d %s %d %d\n", frame, word, a, b);
}

static uint32_t hashBytes(uint32_t hash, const void *data, size_t size)
{
    const u_char *p = (const u_char *)data;

    while (size--)
        hash = (hash ^ *p++) * 16777619u;
    return hash;
}

bool portFrameEnd(void)
{
    bool more = true;

    for (; commandNext < commands.size() && commands[commandNext].frame <= frame; commandNext++) {
        Command &command = commands[commandNext];

        if (command.word == "shot")
            shotWrite(command.name.c_str());
        else if (command.word == "screen")
            dd.screenFile = command.name;
        else if (command.word == "state")
            stateHash(stdout);
        else if (command.word == "quit")
            more = false;
        else {
            /* input behind a picture of the same frame waits for the next one */
            command.frame = frame + 1;
            break;
        }
    }
    if (hashFile) {
        uint32_t picture = 2166136261u;

        if (dd.front) {
            picture = hashBytes(picture, dd.front, dd.height * dd.pitch);
            picture = hashBytes(picture, dd.shownPalette, sizeof(dd.shownPalette));
        }
        fprintf(hashFile, "%d %08x %08x %08x\n", frame, portRandState, stateHash(NULL), picture);
    }
    frame++;
    return more;
}

void portStop(void)
{
    if (recordFile) {
        fprintf(recordFile, "%d quit\n", frame);
        fclose(recordFile);
    }
    if (hashFile)
        fclose(hashFile);
    recordFile = NULL;
    hashFile = NULL;
}
