/* Of the port, not of the original: the cars of players 3 and 4 in the menu, with as many little persons above them.

   The game has each car three times: alone, with one person and with two. The persons are a square with a texture: a batch of its own with one face,
   whose corners are the first four of the model. So the car with two gets a second square, with one person or with two. */
#include <SDL3/SDL.h>
#include <string>
#include <vector>
extern "C" {
#include "car.h"
#include "object.h"
#include "camera.h"
#include "texture.h"
}
#include "menu.h"

#define SQUARE_TYPE 7           /* a quad with a texture; Face is as long as one of those */
#define MIDDLE 210              /* of the persons in the models of the game */
#define RADIUS_LEAST 2700
#define EDGE 100                /* that the squares overlap; they are empty there */

typedef struct {
    ObjectType type;
    MeshSet set;
    FaceBatches mesh;
    std::vector<FaceBatch> batches;
    std::vector<SVECTOR> vertices;
    std::vector<FaceTexture> textures;
    Face square;
} PersonsCar;

static PersonsCar made[PLAYERS - MENU_PLAYERS][KINDS];

static Face *squareFind(ObjectType *type)
{
    FaceBatches *mesh = type->setCount == 1 ? (FaceBatches *)type->meshSet->meshes[0] : NULL;
    int i, j;

    for (i = 0; mesh && i < mesh->count; i++) {
        FaceHead &head = mesh->batches[i].head;
        Face *face = mesh->batches[i].faces;

        if (head.type != SQUARE_TYPE || head.count != 1 || face->vertex3 >= 4 * sizeof(SVECTOR))
            continue;
        for (j = 0; j < 3 && face->vertex[j] < 4 * sizeof(SVECTOR); j++)
            ;
        if (j == 3 && type->vertexCount[0] >= 4 && (int)(face->texture / sizeof(FaceTexture)) < type->textureCount[0])
            return face;
    }
    return NULL;
}

static int squareWidth(const SVECTOR *v)
{
    int i, low = v[0].vx, high = v[0].vx;

    for (i = 1; i < 4; i++) {
        low = SDL_min(low, v[i].vx);
        high = SDL_max(high, v[i].vx);
    }
    return high - low;
}

static void squareMove(SVECTOR *v, int middle)
{
    int i, low = v[0].vx, way;

    for (i = 1; i < 4; i++)
        low = SDL_min(low, v[i].vx);
    way = middle - squareWidth(v) / 2 - low;
    for (i = 0; i < 4; i++)
        v[i].vx = (short)(v[i].vx + way);
}

/* The car of a player from 2 (the third) on. The name is that of the car alone, without the __ at its end. */
Object *personsCar(int player, int kind, const char *name)
{
    std::string start(name);
    Object *two = objectFind(&(start + "2__")[0]), *more = player == MENU_PLAYERS ? objectFind(&(start + "1__")[0]) : two, *car;
    Face *first = two ? squareFind(two->type) : NULL, *second = more ? squareFind(more->type) : NULL;
    PersonsCar &m = made[player - MENU_PLAYERS][kind];
    FaceBatches *mesh;
    SVECTOR *v;
    int i, count, width0, width1;

    if (!first || !second)          /* other models than those of the game */
        return objectCopy(objectFind(&(start + "__")[0]));
    m.type = *two->type;
    count = m.type.vertexCount[0];
    m.vertices.assign(m.type.vertices[0], m.type.vertices[0] + count);
    m.vertices.insert(m.vertices.end(), more->type->vertices[0], more->type->vertices[0] + 4);
    v = m.vertices.data();
    for (i = 0; i < 4; i++)
        v[count + i].vz = v[0].vz;
    width0 = squareWidth(v) - EDGE;
    width1 = squareWidth(v + count) - EDGE;
    squareMove(v, MIDDLE - width1 / 2);
    squareMove(v + count, MIDDLE + width0 / 2);
    m.textures.assign((FaceTexture *)m.type.textures[0], (FaceTexture *)m.type.textures[0] + m.type.textureCount[0]);
    m.textures.push_back(*(FaceTexture *)(more->type->textures[0] + second->texture));
    m.square = *second;
    for (i = 0; i < 3; i++)
        m.square.vertex[i] = (u_short)(m.square.vertex[i] + count * sizeof(SVECTOR));
    m.square.vertex3 = (u_short)(m.square.vertex3 + count * sizeof(SVECTOR));
    m.square.texture = (u_short)(m.type.textureCount[0] * sizeof(FaceTexture));
    for (i = 0; i < 4; i++)
        m.square.corners[i] = first->corners[i];    /* the numbers of normals are those of this model */
    mesh = (FaceBatches *)m.type.meshSet->meshes[0];
    m.batches.assign(mesh->batches, mesh->batches + mesh->count);
    for (i = 0; m.batches[i].faces != first; i++)
        ;
    m.batches.push_back(m.batches[i]);
    m.batches.back().faces = &m.square;
    m.mesh = *mesh;
    m.mesh.count = (short)m.batches.size();
    m.mesh.batches = m.batches.data();
    m.set = *m.type.meshSet;
    m.set.meshes[0] = (Mesh *)&m.mesh;
    m.set.radius = SDL_max(m.set.radius, RADIUS_LEAST);
    m.type.meshSet = &m.set;
    m.type.vertexCount[0] = (short)m.vertices.size();
    m.type.vertices[0] = m.vertices.data();
    m.type.textureCount[0] = (short)m.textures.size();
    m.type.textures[0] = (u_char *)m.textures.data();
    car = objectCopy(two);
    car->type = &m.type;
    car->radius = SDL_max(car->radius, RADIUS_LEAST);
    return car;
}
