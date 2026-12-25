/* The hidden stars: secret places on the track, the rooms behind them. All names are inferred except those of the objects. */
extern "C" {
#include "car.h"
#include "object.h"
#include "camera.h"
#include "texture.h"
#include "gte.h"
#include "libgpu.h"
#include "body.h"
int bodiesTurn(void);
}
#include "sound.h"
#include "race.h"

#define BODY(object) ((Body *)(object)->type)

/* What is unlocked by all stars of a track, by world. */
// GLOBAL: HOTWHEELS 0x00467678
short prizeKinds[3] = {4, 2, 6};
// GLOBAL: HOTWHEELS 0x00473538
static int shrinks[2];          /* how much smaller the star gets with the next step; the second is for the second room if there are more than two players */

/* With more than two players both rooms can be in use when another one comes, so they share. The original's rules are only for two. */
static bool many(void)
{
    return settings.raceTwoPlayers > 1;
}

// FUNCTION: HOTWHEELS 0x0044cc20
HiddenStars::HiddenStars()
{
}

// FUNCTION: HOTWHEELS 0x0044cc30
HiddenStars::~HiddenStars()
{
}

// FUNCTION: HOTWHEELS 0x0044cc40
void HiddenStars::Init()
{
    int i;

    for (i = 0; i < 4; i++)
        inside[i] = 0;
    found[0] = 0;
    found[1] = 0;
    found[2] = 0;
    if (settings.world == 0) {
        places[0] = objectFind("NUL_HIDDEN_BOX");
        places[1] = objectFind("NUL_HIDDEN_SNORKEL");
        places[2] = objectFind("NUL_HIDDEN_TORN");
    }
    if (settings.world == 1) {
        places[0] = objectFind("NUL_HIDDEN_ORM");
        places[1] = objectFind("NUL_HIDDEN_TUNNEL");
        places[2] = objectFind("NUL_HIDDEN_PUCK");
    }
    if (settings.world == 2) {
        places[0] = objectFind("NUL_HIDDEN_PENN");
        places[1] = objectFind("NUL_HIDDEN_BOK");
        places[2] = objectFind("NUL_HIDDEN_BOKHAL");
    }
    rooms[0] = objectFind("NUL_HIDDEN");
    rooms[1] = objectFind("NUL_HIDDEN2");
    stars[0] = objectFind("GFX_STAR");
    stars[1] = objectFind("GFX_STAR2");
    for (i = 0; i < PLAYERS; i++) {
        touched[i] = 0;
        fade[i] = -1;
        place[i] = -1;
        room[i] = -1;
    }
    starX[0] = stars[0]->coord->local.vx;
    starY[0] = stars[0]->coord->local.vy;
    starZ[0] = stars[0]->coord->local.vz;
    starX[1] = stars[1]->coord->local.vx;
    starY[1] = stars[1]->coord->local.vy;
    starZ[1] = stars[1]->coord->local.vz;
}

// FUNCTION: HOTWHEELS 0x0044cd80
void HiddenStars::Step()
{
    int i, steps;

    for (i = 0; i < carCount; i++) {
        if (cars[i].computer == 1)
            continue;
        if (!inside[i])
            Enter(i);
        if (inside[i] == 1) {
            if (touched[i]) {
                steps = FTOI(unk468f90 * (1 / 3072.0));
                if (steps == 0)
                    steps = 1;
                for (; steps > 0; steps--)
                    Fly(i);
            } else {
                Touch(i);
            }
        }
    }
}

// FUNCTION: HOTWHEELS 0x0044ce30
bool HiddenStars::Enter(short car)
{
    int i, x, y, z, dx, dy, dz;

    if (cars[car].fallen || cars[car].spawning || cars[car].lap >= lapCount)
        return false;
    x = cars[car].model->coord->pos.vx;
    y = cars[car].model->coord->pos.vy;
    z = cars[car].model->coord->pos.vz;
    for (i = 0; i < 3; i++) {
        if (places[i]) {
            dx = (places[i]->coord->pos.vx - x) >> 4;
            dy = (places[i]->coord->pos.vy - y) >> 4;
            dz = (places[i]->coord->pos.vz - z) >> 4;
            if (dx * dx + dy * dy + dz * dz < 500) {
                Go(car, i);
                return true;
            }
        }
    }
    return false;
}

// FUNCTION: HOTWHEELS 0x0044cf20
bool HiddenStars::Touch(short car)
{
    int i, other, dx, dz;
    bool turns, taken;

    if (cars[car].fallen) {
        inside[car] = 0;
        place[car] = -1;
        cameraCalls0[car]->work[4] = 2;
        return false;
    }
    other = car == 0;
    /* only one of two players in the same room turns the star */
    turns = place[car] != place[other] || car == 0;
    taken = place[car] == place[other] && touched[other];
    if (many()) {
        turns = true;
        taken = false;
        for (i = 0; i <= settings.twoPlayers; i++) {
            if (i == car || !inside[i] || room[i] != room[car])
                continue;
            turns = turns && car < i;
            taken = taken || touched[i];
        }
    }
    if (turns)
        objectRotate(stars[room[car]], 0, unk468f90 * (2 * DEGREE) >> 11, 0, 1);
    dx = (stars[room[car]]->coord->pos.vx - cars[car].model->coord->pos.vx) >> 4;
    dz = (stars[room[car]]->coord->pos.vz - cars[car].model->coord->pos.vz) >> 4;
    if (dx * dx + dz * dz >= 300 || taken)
        return false;
    soundPlayer.Play(0, sounds[19], 0, 22050, 0);
    touched[car] = 1;
    time[car] = 0;
    return true;
}

/* It gets smaller, then grows and flies to the car, then the car goes back to the track. */
// FUNCTION: HOTWHEELS 0x0044d050
void HiddenStars::Fly(short car)
{
    int x, y, z;
    int &shrink = shrinks[many() ? room[car] : 0];

    objectRotate(stars[room[car]], 0, unk468f90 * (15 * DEGREE) >> 11, 0, 1);
    if (time[car] == 0)
        shrink = 500;
    fade[car] = FTOI(time[car] * (16.0 / 38.0));
    if (time[car] >= 0 && time[car] < 8.0f) {
        if (stars[room[car]]->scale > shrink)
            stars[room[car]]->scale -= shrink;
        shrink -= 30;
    }
    if (time[car] >= 8.0f && time[car] < 28.0f) {
        x = cars[car].model->coord->pos.vx - stars[room[car]]->coord->pos.vx;
        y = cars[car].model->coord->pos.vy - stars[room[car]]->coord->pos.vy;
        z = cars[car].model->coord->pos.vz - stars[room[car]]->coord->pos.vz;
        stars[room[car]]->scale += 200;
        objectMove(stars[room[car]], x / 2, y / 2, z / 2, 1);
    }
    if (time[car] >= 28.0f && time[car] < 38.0f)
        stars[room[car]]->unk01 = 0;
    if (time[car] >= 38.0f) {
        stars[room[car]]->unk01 = 1;
        stars[room[car]]->scale = 0x1000;
        objectMove(stars[room[car]], starX[room[car]], starY[room[car]], starZ[room[car]], 2);
        touched[car] = 0;
        fade[car] = -1;
        Leave(car);
    }
    time[car] += 1.0f;
}

// FUNCTION: HOTWHEELS 0x0044d250
void HiddenStars::PlayerOut(short car)
{
    int i;

    for (i = car; i < settings.twoPlayers; i++) {
        backX[i] = backX[i + 1];
        backY[i] = backY[i + 1];
        backZ[i] = backZ[i + 1];
        gate[i] = gate[i + 1];
        gateBehind[i] = gateBehind[i + 1];
        inside[i] = inside[i + 1];
        place[i] = place[i + 1];
        room[i] = room[i + 1];
        touched[i] = touched[i + 1];
        time[i] = time[i + 1];
        fade[i] = fade[i + 1];
    }
    if (many()) {
        inside[i] = 0;
        place[i] = -1;
        touched[i] = 0;
        fade[i] = -1;
    }
}

// FUNCTION: HOTWHEELS 0x0044d2a0
short HiddenStars::Count()
{
    short count = 0;

    if (found[0] == 1)
        count++;
    if (found[1] == 1)
        count++;
    if (found[2] == 1)
        count++;
    return count;
}

// FUNCTION: HOTWHEELS 0x0044d2c0
void HiddenStars::Found(short car, short place)
{
    if (prizeLocked(prizeKinds[settings.world]) == 1) {
        found[place] = 1;
        if (Count() == 3) {
            prizeUnlock(prizeKinds[settings.world]);
            soundPlayer.Play(0, sounds[20], 0, 22050, 0);
        }
    }
}

// FUNCTION: HOTWHEELS 0x0044d340
void HiddenStars::Go(short car, short number)
{
    int other, x, y, z;
    Object *hall;
    BodyState *state;

    inside[car] = 1;
    if (!found[number])
        Found(car, number);
    bodyReset(&BODY(cars[car].body)->state, BODY(cars[car].body));
    bodyReset(&BODY(cars[car].wheels[0])->state, BODY(cars[car].wheels[0]));
    bodyReset(&BODY(cars[car].wheels[1])->state, BODY(cars[car].wheels[1]));
    bodyReset(&BODY(cars[car].wheels[2])->state, BODY(cars[car].wheels[2]));
    bodyReset(&BODY(cars[car].wheels[3])->state, BODY(cars[car].wheels[3]));
    cars[car].unk328 = 0;
    cars[car].unk32c = 0;
    cars[car].steerWish = 0;
    cars[car].gas = 0;
    cars[car].reverse = 0;
    cars[car].unk3d3 = 0;
    cars[car].landed = 0;
    cars[car].unk3fb[1] = 0;
    cars[car].unk3fd = 0;
    cars[car].unk3fe[0] = 0;
    cars[car].unk3f1 = 0;
    cars[car].unk3fe[2] = 0;
    cars[car].sliding = 0;
    cars[car].iceSteps = 0;
    cars[car].iceSlid = 0;
    cars[car].unk364[1] = 0;
    cars[car].unk364[2] = 0;
    cars[car].unk364[0] = 0;
    cars[car].spawnTime = 0;
    cars[car].spawning = 1;
    cars[car].motor = 0;
    cars[car].unk350 = 0;
    cars[car].unk354[0] = 0;
    cars[car].unk354[1] = 0;
    cars[car].unk3e5 = 0;
    cars[car].unk3e6 = 0;
    place[car] = number;
    other = car == 0;
    if (many()) {
        int i, count[2] = {0, 0};

        room[car] = -1;
        for (i = 0; i <= settings.twoPlayers; i++) {
            if (i == car || !inside[i])
                continue;
            count[room[i]]++;
            if (place[i] == number)
                room[car] = room[i];
        }
        if (room[car] == -1)
            room[car] = count[1] < count[0];
    } else if (place[car] == place[other])
        room[car] = room[other];
    else
        room[car] = room[other] == -1 ? car : room[other] == 0;
    hall = rooms[room[car]];
    x = hall->coord->pos.vx << 4;
    y = hall->coord->pos.vy << 4;
    z = hall->coord->pos.vz << 4;
    backX[car] = cars[car].model->coord->pos.vx;
    backY[car] = cars[car].model->coord->pos.vy;
    backZ[car] = cars[car].model->coord->pos.vz;
    gateBehind[car] = cars[car].gateBehind;
    gate[car] = cars[car].gate;
    objectMove(cars[car].body, x, y, z, 2);
    state = &BODY(cars[car].body)->state;
    if (settings.world == 0)
        state->angles[1] = 0;
    if (settings.world == 1)
        state->angles[1] = 0;
    if (settings.world == 2)
        state->angles[1] = 0;
    objectRotate(cars[car].body, 0, state->angles[1], 0, 2);
    coordUpdate(cars[car].body->coord);
    bodiesTurn();
    cameraCalls0[car]->work[4] = 8;
}

// FUNCTION: HOTWHEELS 0x0044d720
void HiddenStars::Leave(short car)
{
    inside[car] = 0;
    place[car] = -1;
    objectMove(cars[car].body, backX[car], backY[car], backZ[car], 2);
    cars[car].gateBehind = gateBehind[car];
    cars[car].gate = gate[car];
    carRespawn(car);
    cars[car].unk06c = 1;
    cars[car].unk05a = 1;
    cameraCalls0[car]->work[4] = 1;
}

// FUNCTION: HOTWHEELS 0x0044d7c0
void HiddenStars::Draw()
{
    int i, step;
    Object *camera;
    Camera *view;
    POLY_FT4 *p;

    for (i = 0; i < PLAYERS; i++) {
        if (fade[i] == -1)
            continue;
        step = fade[i];
        camera = playerCameras[cars[i].index];
        view = CAMERA(camera);
        p = (POLY_FT4 *)db->prim;
        setcode(p, 0x2c);
        SetSemiTrans(p, 1);
        p->tpage = hudTexture->id | 0x40;
        p->x0 = CAMERA(camera)->x1 + 1;
        p->y0 = CAMERA(camera)->y0;
        p->x1 = CAMERA(camera)->x0;
        p->y1 = CAMERA(camera)->y1 + 1;
        p->x2 = CAMERA(camera)->x0;
        p->y2 = CAMERA(camera)->y0;
        p->x3 = CAMERA(camera)->x1 + 1;
        p->y3 = CAMERA(camera)->y1 + 1;
        p->u0 = 254;
        p->v0 = step * 3 + 58;
        p->u1 = 254;
        p->v1 = step * 3 + 58;
        p->u2 = 254;
        p->v2 = step * 3 + 58;
        p->u3 = 254;
        p->v3 = step * 3 + 58;
        AddPrim(view->ot, (P_TAG *)p);
        p++;
        db->prim = (u_char *)p;
    }
}
