/* Of the port, not of the original: the option "ghost". The player's best race on each track and level runs along as a car that one can look and
   drive through. It has no body, so it changes nothing in the race. */
#include <SDL3/SDL.h>
#include <string.h>
#include <vector>
extern "C" {
#include "car.h"
#include "object.h"
#include "camera.h"
#include "texture.h"
}
#include "race.h"
#include "options.h"
#include "replay.h"

#define MAGIC 0x31475748        /* HWG1 */
#define PLACES_MAX (1 << 20)
#define NEAR 350                /* closer to the player's car it only gets in the way; a car is about 500 long */
#define SEE_THROUGH 6           /* Object.flags: blend mode 1, it makes what is behind it brighter */
#define NUMBERS 7               /* in a file, before the places */

typedef struct {
    int time;                   /* of the race, 163840 = one second */
    int x, y, z;
    short angles[3];
    short gone;                 /* it had blown up */
} GhostPlace;

typedef struct {
    int world, level, laps, kind;
    int time;                   /* of the whole race */
    std::vector<GhostPlace> places;
} Ghost;

static Ghost best, now;
static bool on, done;
static Object *model;
static size_t placeNext;

static std::string fileName(void)
{
    std::string name = userFolder("ghosts") + "/";
    int i;

    for (const char *p = trackNames[now.world]; *p; p++)
        name += *p == ' ' ? '-' : (char)SDL_tolower(*p);
    name += "-";
    for (i = 0; levelNames[now.level][i]; i++)
        name += (char)SDL_tolower(levelNames[now.level][i]);
    if (now.laps != now.level + 3)      /* the cheat */
        name += "-" + std::to_string(now.laps) + "-lap";
    return name + ".ghost";
}

static void put(std::vector<uint8_t> &to, uint32_t value)
{
    int i;

    for (i = 0; i < 4; i++)
        to.push_back(value >> i * 8 & 0xff);
}

static bool fileWrite(const Ghost &g, const std::string &path)
{
    const int numbers[NUMBERS] = {MAGIC, g.world, g.level, g.laps, g.kind, g.time, (int)g.places.size()};
    std::string fresh = path + ".new";
    std::vector<uint8_t> all;
    FILE *file;
    bool ok;

    for (int number : numbers)
        put(all, number);
    for (const GhostPlace &p : g.places) {
        put(all, p.time);
        put(all, p.x);
        put(all, p.y);
        put(all, p.z);
        put(all, (u_short)p.angles[0] | (uint32_t)(u_short)p.angles[1] << 16);
        put(all, (u_short)p.angles[2] | (uint32_t)(u_short)p.gone << 16);
    }
    if (!SDL_CreateDirectory(userFolder("ghosts").c_str()))
        return false;
    file = pathOpen(fresh.c_str(), "wb");
    if (!file)
        return false;
    ok = fwrite(all.data(), 1, all.size(), file) == all.size();
    ok = fclose(file) == 0 && ok;
    return ok && SDL_RenamePath(fresh.c_str(), path.c_str());
}

static bool numbersRead(FILE *file, uint32_t *to, int count)
{
    uint8_t b[4];

    for (; count > 0; count--) {
        if (fread(b, 1, 4, file) != 4)
            return false;
        *to++ = b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24;
    }
    return true;
}

static bool fileRead(Ghost *g, const std::string &path)
{
    FILE *file = pathOpen(path.c_str(), "rb");
    uint32_t n[NUMBERS], p[6];
    uint32_t i;
    bool ok;

    g->places.clear();
    if (!file)
        return false;
    ok = numbersRead(file, n, NUMBERS) && n[0] == MAGIC && (int)n[1] == now.world && (int)n[2] == now.level && (int)n[3] == now.laps && n[4] < KINDS &&
         n[6] > 0 && n[6] < PLACES_MAX;
    for (i = 0; ok && i < n[6]; i++) {
        GhostPlace place;

        ok = numbersRead(file, p, 6);
        place.time = p[0];
        place.x = p[1];
        place.y = p[2];
        place.z = p[3];
        place.angles[0] = (short)p[4];
        place.angles[1] = (short)(p[4] >> 16);
        place.angles[2] = (short)p[5];
        place.gone = (short)(p[5] >> 16);
        ok = ok && (g->places.empty() || place.time > g->places.back().time) && abs(place.x / 2) < 1000000 && abs(place.y / 2) < 1000000 &&
             abs(place.z / 2) < 1000000;
        g->places.push_back(place);
    }
    fclose(file);
    if (!ok) {
        g->places.clear();
        return false;
    }
    g->kind = n[4];
    g->time = n[5];
    return true;
}

/* The cars and the track are loaded. */
void ghostRaceInit(void)
{
    std::string path;

    model = NULL;
    done = false;
    placeNext = 0;
    now.places.clear();
    best.places.clear();
    on = options.ghost && !replayOn() && !settings.twoPlayers && settings.gameMode != 2;
    if (!on)
        return;
    now.world = settings.world == 0 ? 0 : 3 - settings.world;       /* the race has two of them the other way round */
    now.level = settings.gameLevel;
    now.laps = lapCount;
    now.kind = cars[0].kind;
    path = fileName();
    if (!fileRead(&best, path)) {
        if (SDL_GetPathInfo(path.c_str(), NULL))
            portLog("Ghost: this file is damaged or from another version", path.c_str());
        return;
    }
    model = objectCopy(carModels[best.kind]);
    objectAttach(model, (Object *)startObject->root, 0);
    model->flags |= SEE_THROUGH;
    model->unk01 = 0;
}

static void show(void)
{
    const Vec3 *player = &cars[0].model->coord->pos;
    double part = 0, x, y, z;
    int time = cars[0].time;

    model->unk01 = 0;
    if (raceStage != 2 || done)
        return;
    while (placeNext < best.places.size() && best.places[placeNext].time < time)
        placeNext++;
    if (placeNext >= best.places.size())        /* it has finished */
        return;
    const GhostPlace &to = best.places[placeNext], &from = best.places[placeNext ? placeNext - 1 : 0];

    if (to.time > from.time)
        part = SDL_clamp((double)(time - from.time) / (to.time - from.time), 0.0, 1.0);
    x = (double)to.x - from.x;
    y = (double)to.y - from.y;
    z = (double)to.z - from.z;
    if (x * x + y * y + z * z > 2000.0 * 2000.0)        /* it was put back on the track */
        x = y = z = 0;
    x = from.x + x * part;
    y = from.y + y * part;
    z = from.z + z * part;
    objectMove(model, FTOI(x), FTOI(y), FTOI(z), MOVE_LOCAL);
    objectRotate(model, to.angles[0], to.angles[1], to.angles[2], MOVE_LOCAL);
    x -= player->vx;
    y -= player->vy;
    z -= player->vz;
    model->unk01 = !to.gone && x * x + y * y + z * z > (double)NEAR * NEAR;
}

void ghostStep(void)
{
    if (!on)
        return;
    if (cheats.keys)
        done = true;            /* one can knock cars off with it */
    if (raceStage == 2 && !done) {
        const Coord *coord = cars[0].model->coord;
        GhostPlace place;

        place.time = cars[0].time;
        place.x = coord->pos.vx;
        place.y = coord->pos.vy;
        place.z = coord->pos.vz;
        place.angles[0] = coord->angleX;
        place.angles[1] = coord->angleY;
        place.angles[2] = coord->angleZ;
        place.gone = cars[0].off != 0;
        if (now.places.size() < PLACES_MAX - 1 && (now.places.empty() || place.time > now.places.back().time))
            now.places.push_back(place);
        if (cars[0].lap >= lapCount) {
            done = true;
            now.time = cars[0].time;
            if ((best.places.empty() || now.time < best.time) && !fileWrite(now, fileName()))
                portLog("Ghost: could not write", fileName().c_str());
        }
    }
    if (model)
        show();
}
