/* A number that stands for the state of a race, to compare two builds or two runs. */
#include "port.h"
#include "car.h"
#include "object.h"

extern int raceStage;

static uint32_t hash;

static void add(int value)
{
    int i;

    for (i = 0; i < 4; i++) {
        hash = (hash ^ (value & 0xff)) * 16777619u;
        value >>= 8;
    }
}

static void addVec(const Vec3 *v)
{
    add(v->vx);
    add(v->vy);
    add(v->vz);
}

static void addBody(FILE *details, const char *name, int car, Object *object)
{
    BodyState *state;
    Coord *coord;
    int i, j;

    if (!object || !object->type || !object->coord)
        return;
    state = &((Body *)object->type)->state;
    coord = object->coord;
    addVec(&coord->pos);
    addVec(&state->step);
    addVec(&state->turnStep);
    addVec(&state->speed);
    addVec(&state->turnSpeed);
    for (i = 0; i < 3; i++) {
        add(state->angles[i]);
        for (j = 0; j < 3; j++)
            add(coord->rot.m[i][j]);
    }
    if (details)
        fprintf(details, "car %d %s: pos %d %d %d step %d %d %d speed %d %d %d turn %d %d %d angles %d %d %d hash %08x\n", car, name,
                (int)coord->pos.vx, (int)coord->pos.vy, (int)coord->pos.vz, state->step.vx, state->step.vy, state->step.vz,
                state->speed.vx, state->speed.vy, state->speed.vz, state->turnSpeed.vx, state->turnSpeed.vy, state->turnSpeed.vz,
                state->angles[0], state->angles[1], state->angles[2], hash);
}

uint32_t stateHash(FILE *details)
{
    static const char *const wheels[4] = {"wheel 0", "wheel 1", "wheel 2", "wheel 3"};
    int i, j;

    hash = 2166136261u;
    if (!objectLists || !cars || !objectLists[OBJECT_BODY])
        return 0;
    for (i = 0; i < carCount; i++) {
        addBody(details, "body", i, cars[i].body);
        for (j = 0; j < 4; j++)
            addBody(details, wheels[j], i, cars[i].wheels[j]);
        add(cars[i].speed);
        add(cars[i].motor);
        add(cars[i].steer);
        add(cars[i].lap);
        add(cars[i].place);
        add(cars[i].gatesPassed);
        add(cars[i].time);
        add(cars[i].unk06c);
        add(cars[i].spawning);
        if (details)
            fprintf(details, "car %d: speed %d motor %d steer %d gas %d lap %d place %d gates %d time %d hash %08x\n", i, cars[i].speed,
                    cars[i].motor, cars[i].steer, cars[i].gas, cars[i].lap, cars[i].place, cars[i].gatesPassed, cars[i].time, hash);
    }
    return hash;
}
