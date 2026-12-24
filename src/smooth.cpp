/* Of the port, not of the original: the option "smooth".

   The game calculates 40 steps a second and shows a picture for each, always one step late. In place of waiting for the next step, this draws as many
   pictures as the screen can show, with everything that moves on its way between the last two steps. The steps themselves stay what they are. */
#include <math.h>
#include <unordered_map>
#include <vector>
#include <SDL3/SDL.h>
extern "C" {
#include "car.h"
#include "object.h"
#include "camera.h"
#include "texture.h"
#include "gte.h"
#include "skid.h"
}
#include "race.h"
#include "options.h"
#include "smooth.h"
#include "replay.h"
#include "dd.h"

#define JUMP 2000               /* what goes farther in one step was put there; measured: cars drive up to 500, cameras move up to 1500 */
#define STEPS_SKIPPED 3         /* without a picture, on a slow computer */

extern "C" {
extern Object **views;
extern int viewCount;
extern Object *treeRoot;
}

int smoothPicture;

struct Place {
    Object *owner;
    Vec3 pos;
    Matrix33 rot;
    int scale;
};

struct Moved {
    Coord *coord;
    Place from, to;
};

/* The smallest ones have no memory for a rotation. */
#define TURNS(coord) (((coord)->unk00 & 0x30) != 0)

typedef std::unordered_map<Coord *, Place> Places;

/* What is not in the tree, after a step. */
struct Ribbon {
    int length, total;
    Vec3 corners[4];
};

struct Mark {
    Object *object;
    Skid *skid;                 /* its newest piece, the one that grows */
    SVECTOR corners[4];
};

struct Effects {
    int dustAges[DUSTS];        /* 0 = not used */
    std::unordered_map<int, Ribbon> ribbons;            /* by the numbers of the pieces */
    std::unordered_map<Shard *, std::pair<int, Vec3>> shards;     /* time left, place */
    std::vector<Mark> marks;                            /* one for each wheel */
    int waveTimes[2];           /* -1 = no wave */
};

/* A number that changed in the last step. */
template <class T> struct Changed {
    T *number;
    T from, to;
};

static Places places[2];        /* of the last two steps */
static int newest;
static std::vector<Moved> moved;
static Effects effects[2];
static std::vector<Changed<int>> changed;
static std::vector<Changed<short>> changedShorts;
static std::vector<Object *> newDusts;                      /* they come with the end of the step */
static Shard *oldShards;                                    /* the first one that is not new; new ones are put before it */
static std::vector<u_char> startPrims;                      /* what the cameras' callbacks drew: the display of the race */
static std::vector<u_long> startOts[DRAWN_VIEWS];
static bool ready;

bool smoothOn(void)
{
    return options.smooth && dd.hardware && mainFunc == gameUpdate;
}

void smoothReset(void)
{
    places[0].clear();
    places[1].clear();
    moved.clear();
    for (Effects &e : effects)
        e = Effects();
    changed.clear();
    changedShorts.clear();
    newDusts.clear();
    oldShards = NULL;
    ready = false;
}

static void placeAdd(Places &all, Coord *coord)
{
    Place place;

    place.owner = coord->owner;
    place.pos = coord->pos;
    place.scale = coord->owner->scale;
    if (TURNS(coord))
        place.rot = coord->rot;
    else
        memset(&place.rot, 0, sizeof(place.rot));
    all[coord] = place;
}

static void placesAdd(Places &all, Coord *coord)
{
    for (; coord; coord = coord->next) {
        if (coord->owner->unk01 && !coord->unk03)       /* what is not up to date was not needed; to do it here would change the race */
            placeAdd(all, coord);
        placesAdd(all, coord->child);
    }
}

template <class T> static void changedAdd(std::vector<Changed<T>> &all, T *number, T from)
{
    if (*number != from)
        all.push_back({number, from, *number});
}

static void changedAdd(Vec3 *pos, const Vec3 &from)
{
    changedAdd(changed, &pos->vx, from.vx);
    changedAdd(changed, &pos->vy, from.vy);
    changedAdd(changed, &pos->vz, from.vz);
}

static void dustsCompare(Effects &before, Effects &now, Places &placesBefore)
{
    int i;

    newDusts.clear();
    for (i = 0; i < DUSTS; i++) {
        now.dustAges[i] = dusts[i].used ? dusts[i].age : 0;
        if (now.dustAges[i] && (!before.dustAges[i] || now.dustAges[i] <= before.dustAges[i])) {
            newDusts.push_back(dusts[i].object);
            placesBefore.erase(dusts[i].object->coord);     /* that was another puff */
        }
    }
}

/* The last piece has no length until the next one is put behind it, so a trail grows with its car. */
static void trailsCompare(Effects &before, Effects &now)
{
    int i, j;
    Trail *trail;

    now.ribbons.clear();
    for (i = 0; trails.list && i < TRAILS; i++) {
        for (trail = trails.list[i]; trail; trail = trail->next) {
            std::unordered_map<int, Ribbon>::iterator old = before.ribbons.find(trail->id);
            Ribbon &r = now.ribbons[trail->id];

            r.length = trail->length;
            r.total = trail->total;
            for (j = 0; j < 4; j++)
                r.corners[j] = trail->corners[j];
            if (old == before.ribbons.end())
                continue;
            if (trail->length <= TRAIL_LENGTH_MAX)          /* longer ones are not drawn, and must not be on the way there */
                changedAdd(changed, &trail->length, old->second.length);
            changedAdd(changed, &trail->total, old->second.total);
            for (j = 0; j < 4; j++)
                changedAdd(&trail->corners[j], old->second.corners[j]);
        }
    }
}

static void shardsCompare(Effects &before, Effects &now)
{
    Shard *shard;

    now.shards.clear();
    oldShards = NULL;
    for (shard = shards.first; shard; shard = shard->next) {
        std::unordered_map<Shard *, std::pair<int, Vec3>>::iterator old = before.shards.find(shard);

        now.shards[shard] = std::make_pair(shard->life, shard->pos);
        if (old == before.shards.end() || shard->life > old->second.first)
            continue;
        if (!oldShards)
            oldShards = shard;
        changedAdd(&shard->pos, old->second.second);
    }
}

static void marksCompare(Effects &before, Effects &now)
{
    int i, j;

    now.marks.assign(carCount * 4, Mark());
    for (i = 0; i < carCount * 4; i++) {
        Mark &m = now.marks[i];

        m.object = cars[i / 4].skids[i % 4];
        m.skid = m.object ? ((SkidList *)m.object->type)->first : NULL;
        if (!m.skid)
            continue;
        memcpy(m.corners, m.skid->corners, sizeof(m.corners));
        if (i >= (int)before.marks.size())
            continue;
        Mark &old = before.marks[i];
        if (old.object != m.object || old.skid != m.skid || memcmp(old.corners, m.corners, 2 * sizeof(SVECTOR)))
            continue;
        for (j = 2; j < 4; j++) {
            changedAdd(changedShorts, &m.skid->corners[j].vx, old.corners[j].vx);
            changedAdd(changedShorts, &m.skid->corners[j].vy, old.corners[j].vy);
            changedAdd(changedShorts, &m.skid->corners[j].vz, old.corners[j].vz);
        }
    }
}

static void wavesCompare(Effects &before, Effects &now)
{
    int i, kind = screenEffect ? screenEffect->kind : 0;

    for (i = 0; i < 2; i++) {
        now.waveTimes[i] = kind == 4 || (i ? kind == 3 : kind == 1 || kind == 2) ? screenEffect->time[i] : -1;
        if (now.waveTimes[i] >= 0)
            changedAdd(changed, &screenEffect->time[i], before.waveTimes[i] < 0 || before.waveTimes[i] > now.waveTimes[i] ? 0 : before.waveTimes[i]);
    }
}

template <class T> static void changedSet(std::vector<Changed<T>> &all, double part)
{
    for (Changed<T> &c : all)
        *c.number = part < 1 ? (T)lround(c.from + ((double)c.to - c.from) * part) : c.to;
}

/* The cameras are at their places and nothing but the display is in the ordering tables. */
extern "C" void smoothDisplay(void)
{
    int i;

    if (!smoothOn())
        return;
    startPrims.assign(db->primBase, db->prim);
    for (i = 0; i < viewCount && i < DRAWN_VIEWS; i++) {
        if (!views[i])
            continue;
        startOts[i].assign(CAMERA(views[i])->ot, CAMERA(views[i])->ot + OT_LENGTH);
        startOts[i].insert(startOts[i].end(), CAMERA(views[i])->ot2, CAMERA(views[i])->ot2 + OT2_LENGTH);
    }
}

/* The scene is built, so everything in it has its place in the world. */
extern "C" void smoothStep(void)
{
    Places &before = places[newest];
    Places &now = places[newest ^ 1];
    int i;

    if (!smoothOn())
        return;
    changed.clear();
    changedShorts.clear();
    dustsCompare(effects[newest], effects[newest ^ 1], before);
    trailsCompare(effects[newest], effects[newest ^ 1]);
    shardsCompare(effects[newest], effects[newest ^ 1]);
    marksCompare(effects[newest], effects[newest ^ 1]);
    wavesCompare(effects[newest], effects[newest ^ 1]);
    newest ^= 1;
    now.clear();
    placesAdd(now, treeRoot->coord->child);
    for (i = 0; i < viewCount && i < DRAWN_VIEWS; i++)
        if (views[i])
            placeAdd(now, views[i]->coord);
    moved.clear();
    for (Places::iterator p = now.begin(); p != now.end(); ++p) {
        Places::iterator old = before.find(p->first);
        Moved m;
        double x, y, z;

        if (old == before.end() || old->second.owner != p->second.owner)
            continue;
        m.coord = p->first;
        m.from = old->second;
        m.to = p->second;
        if (!memcmp(&m.from.pos, &m.to.pos, sizeof(Vec3)) && !memcmp(&m.from.rot, &m.to.rot, sizeof(Matrix33)) &&
            m.from.scale == m.to.scale)
            continue;
        x = (double)m.to.pos.vx - m.from.pos.vx;
        y = (double)m.to.pos.vy - m.from.pos.vy;
        z = (double)m.to.pos.vz - m.from.pos.vz;
        if (x * x + y * y + z * z < (double)JUMP * JUMP)
            moved.push_back(m);
    }
    ready = true;
}

/* A rotation as a quaternion; false if it is something else, for example with a scale. */
static bool turnOf(const Matrix33 &rot, double q[4])
{
    double m[3][3], t, s;
    int i, j, k;

    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++)
            m[i][j] = rot.m[i][j] / 4096.0;
        if (fabs(m[i][0] * m[i][0] + m[i][1] * m[i][1] + m[i][2] * m[i][2] - 1) > 0.02)
            return false;
    }
    if (m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
        m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]) < 0.9)
        return false;
    t = m[0][0] + m[1][1] + m[2][2];
    if (t > 0) {
        s = sqrt(t + 1) * 2;
        q[3] = s / 4;
        q[0] = (m[2][1] - m[1][2]) / s;
        q[1] = (m[0][2] - m[2][0]) / s;
        q[2] = (m[1][0] - m[0][1]) / s;
        return true;
    }
    i = m[1][1] > m[0][0] ? 1 : 0;
    if (m[2][2] > m[i][i])
        i = 2;
    j = (i + 1) % 3;
    k = (i + 2) % 3;
    s = sqrt(SDL_max(1 + m[i][i] - m[j][j] - m[k][k], 1e-9)) * 2;
    q[i] = s / 4;
    q[j] = (m[j][i] + m[i][j]) / s;
    q[k] = (m[k][i] + m[i][k]) / s;
    q[3] = (m[k][j] - m[j][k]) / s;
    return true;
}

static void rotBetween(const Matrix33 &from, const Matrix33 &to, double part, Matrix33 *result)
{
    double a[4], b[4], q[4], along = 0, size = 0;
    int i, j;

    if (!turnOf(from, a) || !turnOf(to, b)) {
        for (i = 0; i < 3; i++)
            for (j = 0; j < 3; j++)
                result->m[i][j] = (short)lround(from.m[i][j] + (to.m[i][j] - from.m[i][j]) * part);
        return;
    }
    for (i = 0; i < 4; i++)
        along += a[i] * b[i];
    for (i = 0; i < 4; i++) {
        q[i] = a[i] * (1 - part) + (along < 0 ? -b[i] : b[i]) * part;
        size += q[i] * q[i];
    }
    size = sqrt(size);
    for (i = 0; i < 4; i++)
        q[i] /= size;
    result->m[0][0] = (short)lround(4096 * (1 - 2 * (q[1] * q[1] + q[2] * q[2])));
    result->m[0][1] = (short)lround(4096 * 2 * (q[0] * q[1] - q[2] * q[3]));
    result->m[0][2] = (short)lround(4096 * 2 * (q[0] * q[2] + q[1] * q[3]));
    result->m[1][0] = (short)lround(4096 * 2 * (q[0] * q[1] + q[2] * q[3]));
    result->m[1][1] = (short)lround(4096 * (1 - 2 * (q[0] * q[0] + q[2] * q[2])));
    result->m[1][2] = (short)lround(4096 * 2 * (q[1] * q[2] - q[0] * q[3]));
    result->m[2][0] = (short)lround(4096 * 2 * (q[0] * q[2] - q[1] * q[3]));
    result->m[2][1] = (short)lround(4096 * 2 * (q[1] * q[2] + q[0] * q[3]));
    result->m[2][2] = (short)lround(4096 * (1 - 2 * (q[0] * q[0] + q[1] * q[1])));
}

/* The picture at a part of the way from the step before the last one, 0, to the last one, 1. */
static void pictureBetween(double part)
{
    size_t used = SDL_min(db->prim, db->primEnd) - db->primBase;
    int i, view = screenEffect ? screenEffect->view : 0;
    Shard *firstShard = shards.first;

    if (part < 1) {
        for (Moved &m : moved) {
            Coord *coord = m.coord;

            if (memcmp(&coord->pos, &m.to.pos, sizeof(Vec3)) || TURNS(coord) && memcmp(&coord->rot, &m.to.rot, sizeof(Matrix33)))
                m.coord = NULL;         /* somebody has moved it since */
            else {
                coord->pos.vx = (int)lround(m.from.pos.vx + ((double)m.to.pos.vx - m.from.pos.vx) * part);
                coord->pos.vy = (int)lround(m.from.pos.vy + ((double)m.to.pos.vy - m.from.pos.vy) * part);
                coord->pos.vz = (int)lround(m.from.pos.vz + ((double)m.to.pos.vz - m.from.pos.vz) * part);
                if (TURNS(coord))
                    rotBetween(m.from.rot, m.to.rot, part, &coord->rot);
                m.to.owner->scale = (int)lround(m.from.scale + ((double)m.to.scale - m.from.scale) * part);
            }
        }
        changedSet(changed, part);
        changedSet(changedShorts, part);
        for (Object *dust : newDusts)
            dust->unk01 = 0;
        shards.first = oldShards;
    }
    if (exactView)
        memset(exactCorners, 0, (used + EXACT_STEP - 1) / EXACT_STEP * sizeof(ExactCorners));
    if (!startPrims.empty())
        memcpy(db->primBase, startPrims.data(), startPrims.size());
    db->prim = db->primBase + startPrims.size();
    for (i = 0; i < viewCount && i < DRAWN_VIEWS; i++) {
        if (views[i] && !startOts[i].empty()) {
            memcpy(CAMERA(views[i])->ot, startOts[i].data(), OT_LENGTH * sizeof(u_long));
            memcpy(CAMERA(views[i])->ot2, startOts[i].data() + OT_LENGTH, OT2_LENGTH * sizeof(u_long));
        }
    }
    smoothPicture = 1;
    if (screenEffect)
        screenEffect->view = 0;
    dd.OffscreenToBack();
    viewsFill();
    if (dd.BeginDraw()) {
        if (!replayOther())
            hiddenStars.Draw();
        viewsDraw();
        dd.EndDraw();
    }
    if (screenEffect)
        screenEffect->view = view;
    smoothPicture = 0;
    if (part < 1) {
        shards.first = firstShard;
        for (Object *dust : newDusts)
            dust->unk01 = 1;
        changedSet(changed, 1);
        changedSet(changedShorts, 1);
        for (Moved &m : moved) {
            if (m.coord) {
                m.to.owner->scale = m.to.scale;
                m.coord->pos = m.to.pos;
                if (TURNS(m.coord))
                    m.coord->rot = m.to.rot;
            }
        }
        for (size_t n = 0; n < moved.size(); )
            if (moved[n].coord)
                n++;
            else {
                moved[n] = moved.back();
                moved.pop_back();
            }
    }
}

/* In place of the wait for the next step. */
bool smoothWait(int64_t *stepBegan, int64_t length)
{
    static uint64_t shown;
    static int skipped;
    uint64_t now;
    int64_t time;

    if (!smoothOn() || !ready)
        return false;
    if (options.scripted) {
        pictureBetween(1);
        dd.Present();
        return false;
    }
    time = portClock() - *stepBegan;
    if (time >= length && skipped < STEPS_SKIPPED)
        skipped++;
    else {
        skipped = 0;
        do {
            pictureBetween(SDL_clamp((double)time / length, 0.0, 1.0));
            now = SDL_GetTicksNS();         /* in case the screen does not make us wait: a hidden window, or a driver that cannot */
            if (now - shown < dd.PictureTime())
                SDL_DelayPrecise(dd.PictureTime() - (now - shown));
            shown = SDL_GetTicksNS();
            dd.Present();
            time = portClock() - *stepBegan;
        } while (time < length);
    }
    *stepBegan += length;
    if (portClock() - *stepBegan > length * (STEPS_SKIPPED + 1))
        *stepBegan = portClock();
    return true;
}
