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
}
#include "race.h"
#include "options.h"
#include "smooth.h"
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
};

struct Moved {
    Coord *coord;
    Place from, to;
};

/* The smallest ones have no memory for a rotation. */
#define TURNS(coord) (((coord)->unk00 & 0x30) != 0)

typedef std::unordered_map<Coord *, Place> Places;

static Places places[2];        /* of the last two steps */
static int newest;
static std::vector<Moved> moved;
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
    ready = false;
}

static void placeAdd(Places &all, Coord *coord)
{
    Place place;

    place.owner = coord->owner;
    place.pos = coord->pos;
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
        if (!memcmp(&m.from.pos, &m.to.pos, sizeof(Vec3)) && !memcmp(&m.from.rot, &m.to.rot, sizeof(Matrix33)))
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
            }
        }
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
        hiddenStars.Draw();
        viewsDraw();
        dd.EndDraw();
    }
    if (screenEffect)
        screenEffect->view = view;
    smoothPicture = 0;
    if (part < 1) {
        for (Moved &m : moved) {
            if (m.coord) {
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
