/* Model files (.sfp): nested chunks with the objects of a scene. All names are inferred from what the loader does.
   Pointers are stored as offsets into the data they belong to. */
#ifndef LOAD_H
#define LOAD_H

#include "object.h"
#include "anim.h"
#include "texture.h"

/* An object. */
typedef struct {
    short kind;
    u_char flags;           /* 02 for Coord.flags */
    u_char pad03;
    int type;               /* 04 offset of an ObjectType or FaceTexture, -1 = none */
    int x, y, z;            /* 08 place in the world */
    int angleX, angleY, angleZ;     /* 14 */
    short scale;            /* 20 */
    int radius;             /* 24 */
    int name;               /* 28 */
    int parent;             /* 2c */
} LoadObject;

/* An animation node: one more coordinate system of an object. */
typedef struct {
    char node;
    char flags;             /* 01 for Coord.flags */
    int x, y, z;            /* 04 */
    int unk10[4];
    int name;               /* 20 name of the object */
    int unk24;
    int parent;             /* 28 index of the node above it, 0 = none */
} LoadNode;

/* Texture whose faces get a type from the text file. */
typedef struct {
    int name;
    u_short tpage;          /* 04 */
    u_short clut;
    char type;              /* 08 */
    char type2;
} LoadTexture;

/* A texture page. */
typedef struct {
    int unk00;              /* textureLoad gets it and does not use it */
    u_char pixels[PAGE_SIZE];       /* 04 */
    Color palettes[1];      /* 10004 */
} LoadPage;

/* What an object of kind 0x27 shows. */
typedef struct {
    int unk00;
    u_short tpage;          /* 04 */
    u_short clut;
} LoadSprite;

/* A face as modelLoad sees it. */
typedef struct {
    char type;
    char type2;
    short unk02[3];
    short texture;          /* 08 */
} LoadFace;

/* Structures with pointers have them as offsets in the file. These are their forms there; see the ones without "Load" for the fields. */
typedef struct {
    u_char setCount;
    u_char normalCount[2];
    u_char translucent;
    short vertexCount[2];
    short textureCount[2];
    int meshSet;            /* 0c */
    int textures[2];
    int vertices[2];
    int normals[2];
    int lodList;            /* 28 -1 = none, which is so in all files of the game */
} LoadObjectType;

typedef struct {
    int radius;
    short x, y, z;
    int meshes[2];          /* 0c */
} LoadMeshSet;

typedef struct {
    short count;
    short unk02;
    int batches;
} LoadBatches;

typedef struct {
    FaceHead head;
    int faces;
} LoadBatch;

typedef struct {
    int root;               /* number of an object */
    int unk04;
    short unk08;
    short corners[3][3];
} LoadGate;

typedef struct {
    int next;
    int name;
    u_char kind;            /* 08 */
    char nodeCount;
    short frameCount;
    int speed;
    int pose;               /* 10 */
    int nodes;
    int nodeList;
    int moves;
    int turns;              /* 20 */
    int turnLists;
} LoadAnim;

typedef struct {
    int next;
    int name;
    u_char kind;            /* 08 */
    char node;
    char textureKeyCount;
    char moveKeyCount;
    short unk0c;
    char u, v;
    u_short tpage;          /* 10 */
    u_short clut;
    int textureKeys;
    int moveKeys;
} LoadTrack;

int treeLoad(char *name);

#endif
