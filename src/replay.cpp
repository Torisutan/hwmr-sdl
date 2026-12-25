/* Of the port, not of the original: replays.

   A race comes out the same if it starts with the same random number, the same settings and the same cars, and each step has the same length and the
   same input. So this is all that a replay holds; the picture can be another one. The state of the cars is compared now and then to see if it is
   still the same race. */
#include <SDL3/SDL.h>
#include <algorithm>
#include <math.h>
#include <string.h>
#include <time.h>
#include <vector>
extern "C" {
#include "car.h"
#include "object.h"
#include "camera.h"
#include "texture.h"
uint32_t stateHash(FILE *details);
}
#include "race.h"
#include "input.h"
#include "menu.h"
#include "dd.h"
#include "options.h"
#include "controls.h"
#include "replay.h"
#include "net.h"

#define MAGIC 0x31525748        /* HWR1 */
#define MAGIC_MANY 0x32525748   /* HWR2: more than two players, with MORE numbers at the end of the file */
#define MORE 5
#define SESSION_MAX 5           /* races that are kept until the game ends */
#define STEPS_MIN 600           /* shorter ones are not kept: 15 seconds, with the start */
#define STEPS_AFTER 160         /* after the finish */
#define HASH_STEPS 64
#define FILE_MAX (16 << 20)
#define STEP_TIME 4096
#define STEP_TIME_MAX 0xf000
#define FAST 4

const char *const trackNames[3] = {"Wave Watch", "At the Office", "Slumber Summit"};
const char *const levelNames[3] = {"Easy", "Medium", "Hard"};
const char *const carNames[KINDS] = {"Deora 2", "Track T", "Screamin Hauler", "Semifast", "Tail Dragger", "Turbo Flame", "Whatta Drag"};

typedef struct {
    int time;
    struct {
        int x, buttons;
    } pads[PLAYERS];
} Step;

#define NUMBERS 17              /* in front of the tables in a file */

typedef struct {
    int64_t date;               /* seconds since 1970 */
    uint32_t seed;
    int fixes, oneLap, world, level, mode, twoPlayers, opponents;
    int kinds[PLAYERS];         /* -1 = any, from the third player on */
    int finished;               /* else the player gave up */
    int times[PLAYERS], places[PLAYERS];
    Tables tables;
    int stepCount;
    std::vector<uint8_t> steps;         /* only what differs from the step before, see stepWrite */
    std::vector<uint32_t> hashes;       /* before every HASH_STEPS-th step */
    std::string path;           /* empty = not in a file */
} Replay;

static std::vector<Replay> session, files;      /* newest first */
static Replay now;              /* is recorded or shown */
static bool recording, playing;
static Step last;               /* of the steps written or read */
static Step next;               /* while it is shown */
static size_t readAt;
static int stepNumber;
static bool wentWrong;
static bool ended;
static bool paused, fast;
static uint64_t shownAt;        /* the time of the last picture, or when the replay began */
static int watched;             /* the kind of a car, -1 = the player's */
static CameraCall *watchCall;

/* Put back after a replay. */
static Settings savedSettings;
static int savedFixes;
static bool savedOneLap;
static Tables savedTables;

std::string userFolder(const char *name)
{
    std::string path = options.user[0] ? options.user : ".";

    if (path[path.size() - 1] != '/' && path[path.size() - 1] != '\\')
        path += "/";
    return path + name;
}

void tablesGet(Tables *t)
{
    memcpy(t->frontGrips, frontGrips, sizeof(t->frontGrips));
    memcpy(t->backGrips, backGrips, sizeof(t->backGrips));
    memcpy(t->motorPushes, motorPushes, sizeof(t->motorPushes));
    memcpy(t->topSpeeds, topSpeeds, sizeof(t->topSpeeds));
    memcpy(t->extraPushes, extraPushes, sizeof(t->extraPushes));
    memcpy(t->gas, kindGas, sizeof(t->gas));
}

void tablesSet(const Tables *t)
{
    memcpy(frontGrips, t->frontGrips, sizeof(t->frontGrips));
    memcpy(backGrips, t->backGrips, sizeof(t->backGrips));
    memcpy(motorPushes, t->motorPushes, sizeof(t->motorPushes));
    memcpy(topSpeeds, t->topSpeeds, sizeof(t->topSpeeds));
    memcpy(extraPushes, t->extraPushes, sizeof(t->extraPushes));
    memcpy(kindGas, t->gas, sizeof(t->gas));
}

/* ---- steps ---- */

#define CHANGED_TIME 1          /* and for each player 2 << i */

static void numberWrite(std::vector<uint8_t> &to, int value)
{
    to.push_back(value & 0xff);
    to.push_back(value >> 8 & 0xff);
}

static void stepWrite(const Step &step)
{
    size_t start = now.steps.size();
    int i, changed = 0;

    now.steps.push_back(0);
    if (step.time != last.time) {
        changed |= CHANGED_TIME;
        numberWrite(now.steps, step.time);
    }
    for (i = 0; i < PLAYERS; i++) {
        if (step.pads[i].x != last.pads[i].x || step.pads[i].buttons != last.pads[i].buttons) {
            changed |= 2 << i;
            numberWrite(now.steps, step.pads[i].x);
            numberWrite(now.steps, step.pads[i].buttons);
        }
    }
    now.steps[start] = (uint8_t)changed;
    last = step;
}

static int numberRead(const Replay &r, size_t *at)
{
    if (*at + 2 > r.steps.size()) {
        *at = r.steps.size() + 1;
        return 0;
    }
    *at += 2;
    return r.steps[*at - 2] | r.steps[*at - 1] << 8;
}

/* The step after "step"; false if there is none. */
static bool stepRead(const Replay &r, size_t *at, Step *step)
{
    int i, changed;

    if (*at >= r.steps.size())
        return false;
    changed = r.steps[(*at)++];
    if (changed & CHANGED_TIME)
        step->time = numberRead(r, at);
    for (i = 0; i < PLAYERS; i++) {
        if (changed & 2 << i) {
            step->pads[i].x = (int16_t)numberRead(r, at);
            step->pads[i].buttons = numberRead(r, at);
        }
    }
    return *at <= r.steps.size() && step->time >= STEP_TIME / 4 && step->time <= STEP_TIME_MAX;
}

static void stepClear(Step *step)
{
    memset(step, 0, sizeof(*step));
    step->time = STEP_TIME;
}

/* ---- files ---- */

static void put(std::vector<uint8_t> &to, uint32_t value)
{
    numberWrite(to, value & 0xffff);
    numberWrite(to, value >> 16);
}

static bool fileWrite(const Replay &r, const std::string &path)
{
    const int numbers[NUMBERS] = {r.twoPlayers > 1 ? MAGIC_MANY : MAGIC, (int)(uint32_t)r.date, (int)(r.date >> 32), (int)r.seed, r.fixes, r.oneLap, r.world, r.level, r.mode,
                                  r.twoPlayers, r.opponents, r.kinds[0], r.kinds[1], r.finished, r.times[0], r.times[1],
                                  r.places[0] | r.places[1] << 16};
    uint32_t table[sizeof(Tables) / 4];
    std::vector<uint8_t> all;
    FILE *file;
    bool ok;

    for (int number : numbers)
        put(all, number);
    memcpy(table, &r.tables, sizeof(table));
    for (uint32_t number : table)
        put(all, number);
    put(all, r.stepCount);
    put(all, (uint32_t)r.steps.size());
    all.insert(all.end(), r.steps.begin(), r.steps.end());
    for (uint32_t hash : r.hashes)
        put(all, hash);
    if (r.twoPlayers > 1)
        for (int number : {r.kinds[2], r.kinds[3], r.times[2], r.times[3], r.places[2] | r.places[3] << 16})
            put(all, number);
    file = pathOpen(path.c_str(), "wb");
    if (!file)
        return false;
    ok = fwrite(all.data(), 1, all.size(), file) == all.size();
    ok = fclose(file) == 0 && ok;
    if (!ok)
        SDL_RemovePath(path.c_str());
    return ok;
}

bool tablesUsable(const Tables *t)
{
    int i;

    for (i = 0; i < KINDS; i++)
        if (!(t->frontGrips[i] >= 0 && t->frontGrips[i] <= 50) || !(t->backGrips[i] >= 0 && t->backGrips[i] <= 50) || t->motorPushes[i] < 0 ||
            t->motorPushes[i] > 50000 || t->topSpeeds[i] < 0 || t->topSpeeds[i] > 1000 || t->extraPushes[i] < 0 || t->extraPushes[i] > 20000 ||
            t->gas[i] < 0 || t->gas[i] > 1000)
            return false;
    return true;
}

/* It can come from somebody else, so nothing in it is trusted. */
static bool usable(const Replay &r)
{
    size_t at = 0;
    Step step;
    int i, j, count = 0;

    if (r.world < 0 || r.world > 2 || r.level < 0 || r.level > 2 || r.mode < 0 || r.mode > 3 || r.twoPlayers < 0 || r.twoPlayers >= PLAYERS ||
        r.opponents < 0 || r.opponents > 3 || r.stepCount < 1)
        return false;
    for (i = 0; i < PLAYERS; i++)
        if (r.kinds[i] < (i < MENU_PLAYERS ? 0 : -1) || r.kinds[i] >= KINDS || r.places[i] < 0 || r.places[i] > 3 || r.times[i] < 0)
            return false;
    for (i = MENU_PLAYERS; i <= r.twoPlayers; i++)
        for (j = 0; j < i; j++)
            if (r.kinds[i] >= 0 && r.kinds[i] == r.kinds[j])
                return false;
    if (!tablesUsable(&r.tables))
        return false;
    stepClear(&step);
    while (at < r.steps.size()) {
        if (!stepRead(r, &at, &step))
            return false;
        count++;
    }
    return count == r.stepCount && (int)r.hashes.size() == (count + HASH_STEPS - 1) / HASH_STEPS;
}

static bool fileRead(Replay *r, const std::string &path)
{
    std::vector<uint8_t> all;
    uint32_t n[NUMBERS + sizeof(Tables) / 4 + 2], size;
    FILE *file = pathOpen(path.c_str(), "rb");
    uint8_t block[4096];
    size_t got, i;

    if (!file)
        return false;
    *r = Replay();
    while (all.size() < FILE_MAX && (got = fread(block, 1, sizeof(block), file)) > 0)
        all.insert(all.end(), block, block + got);
    fclose(file);
    if (all.size() < sizeof(n))
        return false;
    for (i = 0; i < SDL_arraysize(n); i++)
        n[i] = all[i * 4] | all[i * 4 + 1] << 8 | all[i * 4 + 2] << 16 | (uint32_t)all[i * 4 + 3] << 24;
    if (n[0] != MAGIC && n[0] != MAGIC_MANY)
        return false;
    r->date = (int64_t)((uint64_t)n[2] << 32 | n[1]);
    r->seed = n[3];
    r->fixes = n[4] != 0;
    r->oneLap = n[5] != 0;
    r->world = n[6];
    r->level = n[7];
    r->mode = n[8];
    r->twoPlayers = n[9];
    r->opponents = n[10];
    r->kinds[0] = n[11];
    r->kinds[1] = n[12];
    r->finished = n[13] != 0;
    r->times[0] = n[14];
    r->times[1] = n[15];
    r->places[0] = n[16] & 0xffff;
    r->places[1] = n[16] >> 16;
    if (n[0] == MAGIC_MANY) {
        uint32_t more[MORE];
        size_t at = all.size() - MORE * 4;

        if (r->twoPlayers < 2 || all.size() < sizeof(n) + MORE * 4)
            return false;
        for (i = 0; i < MORE; i++)
            more[i] = all[at + i * 4] | all[at + i * 4 + 1] << 8 | all[at + i * 4 + 2] << 16 | (uint32_t)all[at + i * 4 + 3] << 24;
        r->kinds[2] = more[0];
        r->kinds[3] = more[1];
        r->times[2] = more[2];
        r->times[3] = more[3];
        r->places[2] = more[4] & 0xffff;
        r->places[3] = more[4] >> 16;
        all.resize(at);
    } else if (r->twoPlayers > 1)
        return false;
    memcpy(&r->tables, n + NUMBERS, sizeof(Tables));
    r->stepCount = n[SDL_arraysize(n) - 2];
    size = n[SDL_arraysize(n) - 1];
    if (size > all.size() - sizeof(n) || (all.size() - sizeof(n) - size) % 4)
        return false;
    r->steps.assign(all.begin() + sizeof(n), all.begin() + sizeof(n) + size);
    r->hashes.clear();
    for (i = sizeof(n) + size; i < all.size(); i += 4)
        r->hashes.push_back(all[i] | all[i + 1] << 8 | all[i + 2] << 16 | (uint32_t)all[i + 3] << 24);
    r->path = path;
    return usable(*r);
}

void replaysFind(void)
{
    std::string folder = userFolder("replays");
    char **found;
    int i, count = 0;

    files.clear();
    if (!SDL_GetPathInfo(folder.c_str(), NULL))
        return;
    found = SDL_GlobDirectory(folder.c_str(), "*.replay", SDL_GLOB_CASEINSENSITIVE, &count);
    for (i = 0; found && i < count; i++) {
        Replay r;

        if (fileRead(&r, folder + "/" + found[i]))
            files.push_back(r);
        else
            portLog("Replays: this file is damaged or from another version", found[i]);
    }
    SDL_free(found);
    std::stable_sort(files.begin(), files.end(), [](const Replay &a, const Replay &b) { return a.date > b.date; });
}

/* ---- the list ---- */

/* Those of the session that are not in a file come first. */
static Replay *entry(int i)
{
    for (Replay &r : session)
        if (r.path.empty() && i-- == 0)
            return &r;
    return i >= 0 && i < (int)files.size() ? &files[i] : NULL;
}

int replayCount(void)
{
    int i = 0;

    while (entry(i))
        i++;
    return i;
}

/* With file for the name of one: Windows allows no colons there. */
static bool dateText(const Replay &r, bool file, char *text, size_t size)
{
    SDL_DateTime d;

    if (r.date < 0 || r.date > 4102444800 || !SDL_TimeToDateTime(SDL_SECONDS_TO_NS(r.date), &d, true)) {
        SDL_strlcpy(text, "?", size);
        return false;
    }
    if (file)
        SDL_snprintf(text, size, "%04d-%02d-%02d %02d-%02d-%02d", d.year, d.month, d.day, d.hour, d.minute, d.second);
    else
        SDL_snprintf(text, size, "%04d-%02d-%02d %02d:%02d", d.year, d.month, d.day, d.hour, d.minute);
    return true;
}

std::string replayText(int i)
{
    Replay *r = entry(i);
    char date[40], text[160], time[40];
    std::string who;
    int j, winner = 0;

    if (!r)
        return "";
    dateText(*r, false, date, sizeof(date));
    for (j = 1; j <= r->twoPlayers; j++)
        if (r->places[j] < r->places[winner])
            winner = j;
    who = r->twoPlayers ? std::to_string(r->twoPlayers + 1) + " players" : carNames[r->kinds[0]];
    timeText(time, r->times[winner]);
    SDL_snprintf(text, sizeof(text), "%-16s  %-14s  %-15s  %s", date, trackNames[r->world], who.c_str(),
                 r->finished ? time : "quit");
    return text;
}

bool replaySaved(int i)
{
    Replay *r = entry(i);

    return r && !r->path.empty();
}

bool replaySave(int i)
{
    Replay *r = entry(i);
    char date[40];
    std::string folder = userFolder("replays"), name, path;
    int n;

    if (!r || !r->path.empty())
        return false;
    dateText(*r, true, date, sizeof(date));
    name = folder + "/" + date + " " + trackNames[r->world];
    path = name + ".replay";
    for (n = 2; SDL_GetPathInfo(path.c_str(), NULL); n++)
        path = name + " " + std::to_string(n) + ".replay";
    if (!SDL_CreateDirectory(folder.c_str()) || !fileWrite(*r, path))
        return false;
    r->path = path;
    replaysFind();
    return true;
}

bool replayDelete(int i)
{
    Replay *r = entry(i);
    size_t at;

    if (!r)
        return false;
    if (!r->path.empty()) {
        if (!SDL_RemovePath(r->path.c_str()))
            return false;
        std::string path = r->path;

        replaysFind();
        for (at = 0; at < session.size(); at++)
            if (session[at].path == path)
                session.erase(session.begin() + at--);
    } else
        session.erase(session.begin() + (r - session.data()));
    return true;
}

/* ---- the race ---- */

bool replayOn(void)
{
    return playing;
}

bool replayWentWrong(void)
{
    return wentWrong;
}

int replayOpponents(void)
{
    return playing ? now.opponents : netRace() ? netOpponents() : options.opponents;
}

static void begin(const Replay &r)
{
    now = r;
    playing = true;
    wentWrong = false;
    paused = fast = false;
}

void replayBegin(int i)
{
    Replay *r = entry(i);

    if (r)
        begin(*r);
}

bool replayBeginFile(const char *path)
{
    Replay r;

    if (!fileRead(&r, path))
        return false;
    begin(r);
    return true;
}

void replayRaceInit(void)
{
    stepClear(&last);
    stepNumber = 0;
    watched = -1;
    watchCall = NULL;
    if (playing) {
        savedSettings = settings;
        savedFixes = fixBugs;
        savedOneLap = cheats.oneLap;
        tablesGet(&savedTables);
        settings.world = now.world;
        settings.gameLevel = now.level;
        settings.gameMode = now.mode;
        settings.twoPlayers = now.twoPlayers;
        for (int i = 0; i < PLAYERS; i++)
            settings.controls[i].kind = now.kinds[i];
        fixBugs = now.fixes;
        cheats.oneLap = now.oneLap != 0;
        tablesSet(&now.tables);
        portRandState = now.seed;
        readAt = 0;
        ended = false;
        next = last;
        stepRead(now, &readAt, &next);
        shownAt = SDL_GetTicksNS();
        return;
    }
    recording = true;
    now = Replay();
    now.date = time(NULL);
    now.seed = portRandState;
    now.fixes = fixBugs;
    now.oneLap = cheats.oneLap;
    now.world = settings.world;
    now.level = settings.gameLevel;
    now.mode = settings.gameMode;
    now.twoPlayers = settings.twoPlayers;
    now.opponents = replayOpponents();
    for (int i = 0; i < PLAYERS; i++)
        now.kinds[i] = i < MENU_PLAYERS || i <= settings.twoPlayers ? settings.controls[i].kind : 0;
    tablesGet(&now.tables);
}

static void recordEnd(void)
{
    int i;

    recording = false;
    if (now.stepCount < STEPS_MIN)
        return;
    now.finished = raceStage >= 3;
    for (i = 0; i <= settings.twoPlayers; i++) {
        now.times[i] = cars[i].time;
        now.places[i] = SDL_clamp((int)(now.finished ? cars[i].finalPlace : cars[i].place), 0, 3);
    }
    session.insert(session.begin(), now);
    if (session.size() > SESSION_MAX)
        session.pop_back();
}

static void record(void)
{
    Step step;
    int i;

    if ((cheats.keys && !netRace()) || netAnyGone()) {       /* neither the keys of this cheat are kept nor who left, so it would be another race */
        recording = false;
        return;
    }
    if (raceStage >= 3 || raceFade >= 0) {
        recordEnd();
        return;
    }
    if (stepNumber % HASH_STEPS == 0)
        now.hashes.push_back(stateHash(NULL));
    step.time = unk468f8c;
    for (i = 0; i < PLAYERS; i++) {
        step.pads[i].x = i <= settings.raceTwoPlayers ? pads[i].x : 0;
        step.pads[i].buttons = i <= settings.raceTwoPlayers ? pads[i].buttons & 0xffff : 0;
    }
    stepWrite(step);
    now.stepCount = ++stepNumber;
}

static Car *watchedCar(void)
{
    int i;

    for (i = 0; watched >= 0 && i < carCount; i++)
        if (cars[i].kind == watched && cars[i].computer)
            return &cars[i];
    return NULL;
}

bool replayOther(void)
{
    return playing && watchCall;
}

/* As chaseCamera, but without what it does to the player's car. */
static void watchCamera(Object *camera, CameraCall *call, char event)
{
    static double at[3], look[3];
    static int before;
    Car *car = watchedCar();
    const Vec3 *pos;
    double x, z, length, facing, wanted[3], wantedLook[3];
    int i;

    if (event != CALL_RUN || !car)
        return;
    pos = &car->model->coord->pos;
    x = -car->model->coord->rot.m[0][2] / 4096.0;
    z = -car->model->coord->rot.m[2][2] / 4096.0;
    length = sqrt(x * x + z * z);
    if (length < 0.001)
        length = 1;
    x /= length;
    z /= length;
    facing = z * car->gate->normalZ + x * car->gate->normalX + 1.1;
    wanted[0] = pos->vx + x * facing * car->gate->distance / 8;
    wanted[1] = pos->vy - car->gate->height;
    wanted[2] = pos->vz + z * facing * car->gate->distance / 8;
    length = 800 + facing * car->gate->distance / 4;
    wantedLook[0] = pos->vx - x * length;
    wantedLook[1] = pos->vy - 200;
    wantedLook[2] = pos->vz - z * length;
    for (i = 0; i < 3; i++) {
        double slow = 1 - pow(0.95, unk468f90 / 1024.0), quick = 1 - pow(0.85, unk468f90 / 1024.0);

        if (before != watched) {
            at[i] = wanted[i];
            look[i] = wantedLook[i];
        }
        at[i] += (wanted[i] - at[i]) * slow;
        look[i] += (wantedLook[i] - look[i]) * quick;
    }
    before = watched;
    objectMove(camera, FTOI(at[0]), FTOI(at[1]), FTOI(at[2]), MOVE_LOCAL);
    cameraLookFrom(camera, FTOI(look[0]), FTOI(look[1]), FTOI(look[2]), 0);
}

/* The camera for another car has to be the last one, and the game adds cameras in the race. */
void replayWatch(void)
{
    if (!playing)
        return;
    if (watchCall)
        cameraRemoveCall(playerCameras[0], watchCall);
    watchCall = NULL;
    if (watchedCar() && raceStage == 2)
        watchCall = cameraAddCall(playerCameras[0], watchCamera, 0, 0, 1);
}

static void play(void)
{
    int i;

    unk468f8c = unk468f90 = next.time;
    for (i = 0; i < PLAYERS; i++) {
        pads[i].x = (short)next.pads[i].x;
        pads[i].buttons = next.pads[i].buttons;
    }
    if (stepNumber < now.stepCount && stepNumber % HASH_STEPS == 0 && now.hashes[stepNumber / HASH_STEPS] != stateHash(NULL) && !wentWrong) {
        char text[40];

        wentWrong = true;
        SDL_snprintf(text, sizeof(text), "from step %d on", stepNumber);
        portLog("Replays: this is not the race that was recorded", text);
    }
    stepNumber++;
    if (!stepRead(now, &readAt, &next))
        stepClear(&next);
    if (!ended && stepNumber > now.stepCount + (now.finished ? STEPS_AFTER : 0)) {
        ended = true;
        if (raceFade < 0)
            raceFade = 0;
    }
}

void replayStep(void)
{
    if (playing)
        play();
    else if (recording)
        record();
}

void replayRaceEnd(void)
{
    if (recording)
        recordEnd();
}

void replayRaceExit(void)
{
    if (!playing)
        return;
    playing = false;
    soundMuted = false;
    settings.world = savedSettings.world;
    settings.gameLevel = savedSettings.gameLevel;
    settings.gameMode = savedSettings.gameMode;
    settings.twoPlayers = savedSettings.twoPlayers;
    settings.raceTwoPlayers = savedSettings.raceTwoPlayers;
    for (int i = 0; i < PLAYERS; i++)
        settings.controls[i].kind = savedSettings.controls[i].kind;
    settings.raceWon = savedSettings.raceWon;
    fixBugs = savedFixes;
    cheats.oneLap = savedOneLap;
    tablesSet(&savedTables);
    raceQuit = 1;               /* back to the menu, whatever the replay was */
}

/* ---- watching ---- */

#define KEY_HIT(key) (keys[key] && !keysBefore[key])

bool replayHold(void)
{
    static const int wayKeys[2] = {DIK_LEFT, DIK_RIGHT};
    int i, way;

    if (!playing)
        return false;
    fast = keys[DIK_UP] != 0;
    if (KEY_HIT(DIK_SPACE) || KEY_HIT(DIK_RETURN))
        paused = !paused;
    if (keys[DIK_ESCAPE])
        paused = false;
    for (way = 0; way < 2; way++) {
        if (!KEY_HIT(wayKeys[way]) || settings.twoPlayers || raceStage != 2)
            continue;
        for (i = 0; i < KINDS + 1; i++) {       /* -1 is the player's */
            watched = (watched + 1 + (way ? 1 : KINDS)) % (KINDS + 1) - 1;
            if (watched < 0 || watchedCar())
                break;
        }
    }
    soundMuted = paused;
    return paused;
}

int replayWait(void)
{
    if (netRace())
        return netWait();
    if (!playing || options.scripted)
        return STEP_TIME;
    return fast ? next.time / FAST : next.time;
}

bool replaySkip(void)
{
    static uint64_t before;
    uint64_t time = SDL_GetTicksNS();

    if (playing && fast && !options.scripted && time - before < SDL_NS_PER_SECOND / 60)
        return true;
    before = time;
    return false;
}

void replayDraw(SDL_Renderer *renderer)
{
    const uint64_t helpTime = 6 * SDL_NS_PER_SECOND;
    float size = dd.height / 480.0f, letter = 1.5f * size, x, y = dd.height - 18 * size;
    std::string line;

    if (!playing || mainFunc != gameUpdate)
        return;
    if (paused || SDL_GetTicksNS() - shownAt < helpTime) {
        line = paused ? "PAUSED  " : "REPLAY  ";
        if (!settings.twoPlayers)
            line += "Left/Right: car  ";
        line += "Up: fast  ";
        line += joystickCount ? gamepadText(SDL_GAMEPAD_BUTTON_SOUTH) + ": pause  " + gamepadText(SDL_GAMEPAD_BUTTON_EAST) + ": quit" :
                                "Space: pause  Esc: quit";
        letter = size;
    } else
        line = fast ? "REPLAY >>" : "REPLAY";
    x = (dd.width - line.size() * SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE * letter) / 2;
    SDL_SetRenderScale(renderer, letter, letter);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderDebugText(renderer, x / letter + 1, y / letter + 1, line.c_str());
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderDebugText(renderer, x / letter, y / letter, line.c_str());
    SDL_SetRenderScale(renderer, 1, 1);
}
