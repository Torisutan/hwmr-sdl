#include <stdlib.h>
#include "render.h"
extern "C" {
#include "gte.h"
}

void drawList1Facing(void);

/* The scratchpad as this renderer lays it out. */
typedef struct {
    PrimLayout layouts[4];
    PrimSizes primSizes;         /* 02c */
    FaceSizes faceSizes;         /* 034 */
    u_char pad044[10];
    short farDepth;              /* 04e */
    u_char pad050[2];
    short nearDepth;             /* 052 */
    DrawItem mesh;               /* 054 the current one; fields that an item does not set stay as they were */
    int nclip;                   /* 09c */
    int i;                       /* 0a0 */
    u_char pad0a4[4];
    int depth;                   /* 0a8 */
    u_char faceCount;            /* 0ac */
    u_char texturesAt;           /* 0ad */
    u_char quad;                 /* 0ae */
    u_char fixedColor;           /* 0af all corners have the colour of the object */
    DrawItem *item;              /* 0b0 */
    u_char count;                /* 0b4 */
    ClipCounts counts;           /* 0b5 */
    u_char twoSided;             /* 0b7 */
    short depthShift;            /* 0b8 */
    u_char abr;                  /* 0ba */
    u_char reflectionAbr;        /* 0bb */
    u_char pad0bc[2];
    UV center;                   /* 0be middle of the texture for environment mapping */
    SVECTOR normal;              /* 0c0 */
    FaceTexture environment;     /* 0c8 texture with the coordinates made from the normals */
    union {
        FaceHead head;
        struct {
            u_char pad[3];
            u_char code;         /* 0db takes the place of the count */
        } prim;
    } kind;                      /* 0d8 */
    u_char len;                  /* 0dc */
    u_char reflectionCode;       /* 0dd */
    u_char primSize;             /* 0de */
    u_char nearMask;             /* 0df */
    int flag;                    /* 0e0 */
    u_char *prim;                /* 0e4 */
    u_short *dst;                /* 0e8 */
    u_short *src;                /* 0ec */
    u_long *ot;                  /* 0f0 */
    Face *face;                  /* 0f4 */
    u_long *clipped;             /* 0f8 */
    u_long *clipped2;            /* 0fc */
    union {
        FaceTexture *texture;
        Matrix33 *matrix;        /* only while drawList1Facing makes its light matrix */
    } u;                         /* 100 */
    FaceTexture *reflection;     /* 104 */
    PrimLayout *layout;          /* 108 */
    u_long *from;                /* 10c */
    Matrix33 rot;                /* 110 */
    u_char pad122[2];
    int z[4];                    /* 124 */
    DVECTOR xy[4];               /* 134 */
    ClipVertex corners[4];       /* 144 */
    u_char pad184[8];
    u_char unkR;                 /* 18c */
    u_char unkG;                 /* 18d */
    u_char unkB;                 /* 18e */
    u_char pad18f[17];
    SVECTOR *vertex[4];          /* 1a0 */
    SVECTOR out[4];              /* 1b0 */
    SVECTOR middle;              /* 1d0 */
    SVECTOR delta;               /* 1d8 */
    int j;                       /* 1e0 */
    int behind;                  /* of the port: a corner is behind the camera */
    int late;                    /* of the port: see AddPrimLate */
    int left;                    /* of the port: meshes; "count" is too small for more than 255 */
    int farShift;
} List1Scratch;
static_assert(sizeof(List1Scratch) <= SCRATCH_SIZE, "the scratchpad is too small");

#include "face.h"

/* Normal by the number in a corner.
   Bug of the original: the byte offset is applied to a pointer to short, so every second normal is skipped. */
#define NORMAL(base, n) (fixBugs ? (base) + (u_char)(n) : (SVECTOR *)((short *)(base) + ((char)(n) << 3)))

// GLOBAL: HOTWHEELS 0x004770e0
Matrix33 unk4770e0;

/* Turns the normals of quads that face the camera. */
// GLOBAL: HOTWHEELS 0x00477100
Matrix33 facingLight;

// FUNCTION: HOTWHEELS 0x00408a30
void drawList1Begin(void)
{
    List1Scratch *s = (List1Scratch *)scratchPad;
    Coord c;

    s->left = fixBugs || viewAll ? drawCount1 : (u_char)drawCount1;
    s->farShift = 0;
    s->item = drawItems1;
    s->depthShift = viewCamera->unk20;
    s->prim = db->prim;
    s->ot = viewCamera->ot;
    s->clipped = (u_long *)unk477158;
    s->counts.clipped = 0;
    s->counts.clipped2 = 0;
    s->clipped2 = (u_long *)unk4771ac;
    s->unkR = 255;
    s->unkG = 255;
    s->unkB = 255;
    c.angleX = -viewCoord->angleX;
    c.angleY = 0;
    c.angleZ = -viewCoord->angleZ;
    coordRotate(&c);
    gte_SetRotMatrix(&cameraRot);
    gte_ldclmv(&c.rot2, 0);
    gte_rtir();
    gte_stclmv(&s->rot, 0);
    gte_ldclmv(&c.rot2, 1);
    gte_rtir();
    gte_stclmv(&s->rot, 1);
    gte_ldclmv(&c.rot2, 2);
    gte_rtir();
    gte_stclmv(&s->rot, 2);
    gte_SetRotMatrix(&viewCoord->rot);
    gte_ldclmv(&c.rot2, 0);
    gte_rtir();
    gte_stclmv(&unk4770e0, 0);
    gte_ldclmv(&c.rot2, 1);
    gte_rtir();
    gte_stclmv(&unk4770e0, 1);
    gte_ldclmv(&c.rot2, 2);
    gte_rtir();
    gte_stclmv(&unk4770e0, 2);
}

// FUNCTION: HOTWHEELS 0x00408d90
void drawList1End(void)
{
    List1Scratch *s = (List1Scratch *)scratchPad;
    ClipCounts counts = s->counts;

    unk477126 += counts.clipped;
    unk4771b2 += counts.clipped2;
    unk477158 = s->clipped;
    unk4771ac = s->clipped2;
    db->prim = s->prim;
}

/* Size of the smallest range that holds a, b and 0. */
// FUNCTION: HOTWHEELS 0x00408de0
int rangeWithZero(int a, int b)
{
    if (a < 0) {
        if (b < 0)
            return a < b ? -a : -b;
        return b - a;
    }
    if (b > 0)
        return a > b ? a : b;
    return a - b;
}

/* Draw the meshes of list 1. */
// FUNCTION: HOTWHEELS 0x00408e20
void drawList1(void)
{
    List1Scratch *s = (List1Scratch *)scratchPad;

    while (s->left > 0) {
        *(u_long *)&s->mesh = *(u_long *)s->item;
        s->mesh.batches = s->item->batches;
        if (s->mesh.flags & 1) {
            s->mesh.textures = s->item->textures;
            s->mesh.vertices = s->item->vertices;
            s->mesh.normals = s->item->normals;
            s->mesh.object = s->item->object;
            s->mesh.unk18 = s->item->unk18;
            s->mesh.scale = s->item->scale;
            s->mesh.pos = s->item->pos;
            if (!(s->mesh.flags & 4)) {
                s->mesh.rot = s->item->rot;
                s->mesh.unk3a = s->item->unk3a;
                s->mesh.objectRot = s->item->objectRot;
            }
            gteTR[0] = s->mesh.pos.vx;
            gteTR[1] = s->mesh.pos.vy;
            gteTR[2] = s->mesh.pos.vz;
            gte_SetRotMatrix((s->mesh.flags & 4) ? &s->rot : &s->mesh.rot);
            s->farShift = s->item->farShift;
            if (s->farShift)
                farShiftGte(s->farShift);
            gte_SetLightMatrix(s->item->objectRot);
            if (s->mesh.flags & 2)
                s->mesh.clip = s->item->clip;
            if (s->mesh.objectFlags & 1) {
                s->fixedColor = 1;
                for (s->i = 0; s->i < 4; s->i++) {
                    s->corners[s->i].color.b = s->mesh.object.color.b;
                    s->corners[s->i].color.g = s->mesh.object.color.g;
                    s->corners[s->i].color.r = s->mesh.object.color.r;
                }
            } else
                s->fixedColor = 0;
        }
        s->item++;
        s->left--;
        while (s->mesh.batchCount > 0) {
            s->face = s->mesh.batches->faces;
            s->faceCount = s->mesh.batches->head.count;
            s->kind.head = s->mesh.batches->head;
            s->layout = s->layouts;
            if (s->kind.head.type & 4)
                s->layout += 2;
            if (s->kind.head.type & 2)
                s->layout++;
            if (s->mesh.objectFlags & 2) {
                s->kind.head.flags = (s->mesh.objectFlags >> 1) & 7;
                s->kind.head.flags |= s->kind.head.flags << 4;
            }
            s->kind.prim.code = s->layout->code;
            s->reflectionCode = s->kind.prim.code | ((s->kind.head.flags >> 3) & 2);
            s->kind.prim.code |= ((s->kind.head.flags & 1) << 1);
            s->len = s->layout->len;
            s->abr = (s->kind.head.flags & 6) << 4;
            s->reflectionAbr = s->kind.head.flags & 0x60;
            s->primSize = s->primSizes.size[s->kind.head.type & 7];
            if (s->kind.head.flags2 & 2) {
                if (!s->farShift)
                    drawList1Facing();
            } else {
                if (s->kind.head.type & 4) {
                    s->texturesAt = 26;
                    s->quad = 1;
                } else {
                    s->texturesAt = 20;
                    s->quad = 0;
                }
                s->twoSided = (s->kind.head.flags2 >> 2) & 1;
                for (; s->faceCount > 0; s->face = (Face *)((u_char *)s->face + s->faceSizes.size[s->kind.head.type])) {
                    gte_ldv(gteV0, VERTEX(vertex[0]));
                    gte_ldv(gteV1, VERTEX(vertex[1]));
                    gte_ldv(gteV2, VERTEX(vertex[2]));
                    gte_rtpt();
                    if (s->kind.head.type & 8)
                        s->reflection = (FaceTexture *)(s->mesh.textures + ((FaceTextures *)((u_char *)s->face + s->texturesAt))->reflection);
                    s->u.texture = (FaceTexture *)(s->mesh.textures + ((FaceTextures *)((u_char *)s->face + s->texturesAt))->texture);
                    s->flag = gteFLAG;
                    if ((fixBugs || exactView) && s->flag & FLAG_BEHIND) {
                        s->nclip = -4090;
                        s->faceCount--;
                        if (!s->twoSided && !facesViewer(VERTEX(vertex[0]), VERTEX(vertex[1]), VERTEX(vertex[2])))
                            continue;
                    } else if (s->flag & 0x6000) {
                        s->nclip = -4090;
                        s->faceCount--;
                    } else {
                        gte_nclip();
                        s->nclip = gteMAC0;
                        s->faceCount--;
                        if (!(s->nclip & 0x80000000) && !s->twoSided)
                            continue;
                    }
                    gte_avsz3();
                    s->depth = gteOTZ << s->farShift;
                    s->flag &= 0x60000;
                    if (s->depth > (viewAll ? drawFarDepth() : s->farDepth))
                        continue;
                    STORE_SZ3(&s->z[0], &s->z[1], &s->z[2]);
                    if (!s->quad && s->z[0] <= s->nearDepth && s->z[1] <= s->nearDepth && s->z[2] <= s->nearDepth)
                        continue;
                    gte_stsxy3(&s->xy[0], &s->xy[1], &s->xy[2]);
                    if (s->quad) {
                        gte_ldv(gteV0, VERTEX(vertex3));
                        gte_rtps();
                        if (!s->fixedColor)
                            s->corners[3].color = s->face->corners[3];
                        STORE_SZ(&s->z[3]);
                        if (s->z[0] <= s->nearDepth && s->z[1] <= s->nearDepth && s->z[2] <= s->nearDepth && s->z[3] <= s->nearDepth)
                            continue;   /* the original forgot corner 3; see STORE_SZ */
                        s->xy[3].vx = gteSXY2.vx;
                        s->xy[3].vy = gteSXY2.vy;
                    } else
                        s->xy[3] = s->xy[2];
                    s->behind = (fixBugs || exactView) && (s->flag | (s->quad ? gteFLAG : 0)) & FLAG_BEHIND;     /* then its place on the screen says nothing */
                    if (!s->behind && ALL_XY(vx, <, (u_short)s->mesh.clip.x0))
                        continue;
                    if (!s->behind && ALL_XY(vx, >, (u_short)s->mesh.clip.x1))
                        continue;
                    if (!s->behind && ALL_XY(vy, <, (u_short)s->mesh.clip.y0))
                        continue;
                    if (!s->behind && ALL_XY(vy, >, (u_short)s->mesh.clip.y1))
                        continue;
                    if (s->mesh.animated) {
                        TEXTURE_FRAME(s->u.texture);
                        if (s->kind.head.type & 8) {
                            TEXTURE_FRAME(s->reflection);
                        }
                    }
                    if (!s->flag && s->quad)
                        s->flag = gteFLAG & 0x60000;
                    if (!s->fixedColor) {
                        s->corners[0].color = s->face->corners[0];
                        s->corners[1].color = s->face->corners[1];
                        s->corners[2].color = s->face->corners[2];
                    }
                    if ((s->kind.head.flags2 & 0x33) && (s->kind.head.type & 2)) {
                        if ((s->kind.head.flags2 & 0x30) && (s->kind.head.type & 8)) {
                            s->center = s->reflection->uv[0];
                            s->environment.tpage = s->reflection->tpage;
                            s->environment.clut = s->reflection->clut;
                            s->reflection = &s->environment;
                        } else {
                            s->center = s->u.texture->uv[0];
                            s->environment.tpage = s->u.texture->tpage;
                            s->environment.clut = s->u.texture->clut;
                            s->u.texture = &s->environment;
                        }
                        gte_ldv(gteIR, NORMAL(s->mesh.normals, s->face->corners[0].cd));
                        gte_llir();
                        gte_ldv(s->normal, &gteIR);
                        gte_ldv(gteIR, NORMAL(s->mesh.normals, s->face->corners[1].cd));
                        gte_llir();
                        s->environment.uv[0].u = s->center.u + (s->normal.vx >> 7);
                        s->environment.uv[0].v = s->center.v + (s->normal.vy >> 7);
                        gte_ldv(s->normal, &gteIR);
                        gte_ldv(gteIR, NORMAL(s->mesh.normals, s->face->corners[2].cd));
                        gte_llir();
                        s->environment.uv[1].u = s->center.u + (s->normal.vx >> 7);
                        s->environment.uv[1].v = s->center.v + (s->normal.vy >> 7);
                        gte_ldv(s->normal, &gteIR);
                        s->environment.uv[2].u = s->center.u + (s->normal.vx >> 7);
                        s->environment.uv[2].v = s->center.v + (s->normal.vy >> 7);
                        if (s->quad) {
                            gte_ldv(gteIR, NORMAL(s->mesh.normals, s->face->corners[3].cd));
                            gte_llir();
                            gte_ldv(s->normal, &gteIR);
                            s->environment.uv[3].u = s->center.u + (s->normal.vx >> 7);
                            s->environment.uv[3].v = s->center.v + (s->normal.vy >> 7);
                        }
                    }
                    s->depth = (s->depth - (s->face->z << 4)) >> s->depthShift;
                    if (s->depth < 4)
                        s->depth = 4;
                    else if (s->depth > DEPTH_LAST)
                        s->depth = DEPTH_LAST;
                    if (s->mesh.scale != 0x1000)
                        s->depth = (s->depth << 12) / s->mesh.scale;
                    if (s->twoSided)
                        s->nclip = -abs(s->nclip);
                    s->late = exactView && (((s->flag || s->nclip < -4080) && s->kind.head.flags2 & 0xc0) || s->flag & FLAG_BEHIND);
                    if (!(exactView && s->kind.head.type & 2) && (((s->flag || s->nclip < -4080) && (s->kind.head.flags2 & 0xc0))
                        || (fixBugs && s->flag & FLAG_BEHIND && s->kind.head.type & 2))) {
                        if (s->kind.head.type & 2) {
                            s->corners[0].info = s->u.texture->tpage | s->abr;
                            s->corners[1].info = s->u.texture->clut;
                            if (s->quad)
                                s->corners[3].uv = s->u.texture->uv[3];
                            s->corners[0].uv = s->u.texture->uv[0];
                            s->corners[1].uv = s->u.texture->uv[1];
                            s->corners[2].uv = s->u.texture->uv[2];
                            if (s->kind.head.type & 8) {
                                if (s->quad)
                                    s->corners[3].reflectionUv = s->reflection->uv[3];
                                s->corners[0].reflectionUv = s->reflection->uv[0];
                                s->corners[1].reflectionUv = s->reflection->uv[1];
                                s->corners[2].reflectionUv = s->reflection->uv[2];
                            }
                        }
                        s->corners[0].xy = *(DVECTOR *)VERTEX(vertex[0]);
                        s->corners[1].xy = *(DVECTOR *)VERTEX(vertex[1]);
                        s->corners[2].xy = *(DVECTOR *)VERTEX(vertex[2]);
                        s->corners[0].z = VERTEX(vertex[0])->vz;
                        s->corners[1].z = VERTEX(vertex[1])->vz;
                        s->corners[2].z = VERTEX(vertex[2])->vz;
                        if (s->quad) {
                            s->corners[3].xy = *(DVECTOR *)VERTEX(vertex3);
                            s->corners[3].z = VERTEX(vertex3)->vz;
                        }
                        for (s->i = 0; s->i < s->quad + 3; s->i++) {
                            gteIR.vx = s->corners[s->i].xy.vx;
                            gteIR.vy = s->corners[s->i].xy.vy;
                            gteIR.vz = s->corners[s->i].z;
                            gte_rtirtr();
                            s->corners[s->i].xy.vx = gteIR.vx;
                            s->corners[s->i].xy.vy = gteIR.vy;
                            s->corners[s->i].z = gteIR.vz;
                        }
                        if (!s->quad)
                            s->corners[3].z = 0;
                        s->nearMask = (u_char)((((unsigned int)(s->corners[3].z - s->nearDepth) >> 28) & 8) | (((unsigned int)(s->corners[2].z - s->nearDepth) >> 29) & 4) | (((unsigned int)(s->corners[1].z - s->nearDepth) >> 30) & 2) | (((unsigned int)(s->corners[0].z - s->nearDepth) >> 31) & 1));
                        if (s->nearMask == 0xf)
                            continue;
                        s->corners[2].info = s->depth;
                        s->corners[0].color.cd = (s->u.texture->anim & 0xf0) | s->kind.head.type;
                        s->corners[1].color.cd = s->kind.head.flags;
                        s->corners[2].color.cd = s->kind.head.flags2;
                        if (s->kind.head.flags)
                            s->corners[0].color.cd |= 0xf0;
                        s->i = 0;
                        s->from = (u_long *)s->corners;
                        if (s->quad) {
                            for (; s->i < (int)(4 * sizeof(ClipVertex) / 4); s->i++)
                                *s->clipped++ = *s->from++;
                            if (s->kind.head.type & 8) {
                                *(*(u_short **)&s->clipped)++ = s->reflection->tpage | s->reflectionAbr;
                                *(*(u_short **)&s->clipped)++ = s->reflection->clut;
                            }
                            s->counts.clipped++;
                        } else {
                            for (; s->i < (int)(3 * sizeof(ClipVertex) / 4); s->i++)
                                *s->clipped2++ = *s->from++;
                            if (s->kind.head.type & 8) {
                                *(*(u_short **)&s->clipped2)++ = s->reflection->tpage | s->reflectionAbr;
                                *(*(u_short **)&s->clipped2)++ = s->reflection->clut;
                            }
                            s->counts.clipped2++;
                        }
                    } else {
                        if (s->kind.head.type & 2) {
                            TEXTURED(s->prim)->clut = s->u.texture->clut;
                            TEXTURED(s->prim)->tpage = s->u.texture->tpage | s->abr;
                            PRIM_UV(s->prim, uv3) = s->u.texture->uv[3];
                            PRIM_UV(s->prim, uv1) = s->u.texture->uv[1];
                            PRIM_UV(s->prim, uv2) = s->u.texture->uv[2];
                            TEXTURED(s->prim)->uv0 = s->u.texture->uv[0];
                        }
                        PRIM_XY(s->prim, xy3) = s->xy[3];
                        PRIM_XY(s->prim, xy1) = s->xy[1];
                        PRIM_XY(s->prim, xy2) = s->xy[2];
                        TEXTURED(s->prim)->xy0 = s->xy[0];
                        PrimCorners(s->prim, s->kind.head.type & 8 ? s->primSize : 0, &VERTEX(vertex[0])->vx, &VERTEX(vertex[1])->vx,
                                    &VERTEX(vertex[2])->vx, s->quad ? &VERTEX(vertex3)->vx : &VERTEX(vertex[2])->vx);
                        PRIM_RGB(s->prim, rgb3) = s->corners[3].color;
                        PRIM_RGB(s->prim, rgb1) = s->corners[1].color;
                        PRIM_RGB(s->prim, rgb2) = s->corners[2].color;
                        TEXTURED(s->prim)->rgb0 = s->corners[0].color;
                        TEXTURED(s->prim)->len = s->len;
                        setcode(s->prim, s->kind.prim.code);
                        if (s->kind.head.type & 8) {
                            s->src = (u_short *)s->prim;
                            s->dst = (u_short *)(s->primSize + s->prim);
                            for (s->i = s->primSize >> 1; s->i > 0; s->i--)
                                *s->dst++ = *s->src++;
                            /* src is now at the copy */
                            TEXTURED(s->src)->clut = s->reflection->clut;
                            TEXTURED(s->src)->tpage = s->reflection->tpage | s->reflectionAbr;
                            PRIM_UV(s->src, uv3) = s->reflection->uv[3];
                            PRIM_UV(s->src, uv1) = s->reflection->uv[1];
                            PRIM_UV(s->src, uv2) = s->reflection->uv[2];
                            TEXTURED(s->src)->uv0 = s->reflection->uv[0];
                            TEXTURED(s->src)->len = s->len;
                            setcode(s->src, s->reflectionCode);
                            AddPrimLate(s->ot + s->depth, (P_TAG *)s->src, s->late, s->quad != 0);
                            AddPrimLate(s->ot + s->depth, (P_TAG *)s->prim, s->late, s->quad != 0);
                            s->prim += s->primSize * 2;
                            continue;
                        } else {
                            AddPrimLate(s->ot + s->depth, (P_TAG *)s->prim, s->late, s->quad != 0);
                            s->prim += s->primSize;
                        }
                    }
                }
            }
            s->mesh.batchCount--;
            s->mesh.batches++;
        }
    }
}

/* Draw quads that turn to face the camera around their centre. */
// FUNCTION: HOTWHEELS 0x0040a160
void drawList1Facing(void)
{
    List1Scratch *s = (List1Scratch *)scratchPad;

    gte_TransposeMatrix((s->item - 1)->objectRot, &facingLight);
    gte_SetLightMatrix(&facingLight);
    s->u.matrix = (s->kind.head.flags2 & 0x20) ? &viewCoord->rot : &unk4770e0;
    gte_ldclmv(s->u.matrix, 0);
    gte_llir();
    gte_stclmv(&facingLight, 0);
    gte_ldclmv(s->u.matrix, 1);
    gte_llir();
    gte_stclmv(&facingLight, 1);
    gte_ldclmv(s->u.matrix, 2);
    gte_llir();
    gte_stclmv(&facingLight, 2);
    gte_SetLightMatrix(&facingLight);
    for (; s->faceCount > 0; s->face = (Face *)((u_char *)s->face + s->faceSizes.size[s->kind.head.type])) {
        s->vertex[0] = VERTEX(vertex[0]);
        s->vertex[1] = VERTEX(vertex[1]);
        s->vertex[2] = VERTEX(vertex[2]);
        s->vertex[3] = VERTEX(vertex3);
        s->middle.vx = (s->vertex[0]->vx + s->vertex[1]->vx + s->vertex[2]->vx + s->vertex[3]->vx) >> 2;
        s->middle.vy = (s->vertex[0]->vy + s->vertex[1]->vy + s->vertex[2]->vy + s->vertex[3]->vy) >> 2;
        s->middle.vz = (s->vertex[0]->vz + s->vertex[1]->vz + s->vertex[2]->vz + s->vertex[3]->vz) >> 2;
        for (s->j = 0; s->j < 4; s->j++) {
            s->delta.vx = s->vertex[s->j]->vx - s->middle.vx;
            s->delta.vy = s->vertex[s->j]->vy - s->middle.vy;
            s->delta.vz = s->vertex[s->j]->vz - s->middle.vz;
            gte_ldv(gteIR, &s->delta);
            gte_llir();
            gte_ldv(s->delta, &gteIR);
            s->out[s->j].vx = s->delta.vx + s->middle.vx;
            s->out[s->j].vy = s->delta.vy + s->middle.vy;
            s->out[s->j].vz = s->delta.vz + s->middle.vz;
        }
        gte_ldv(gteV0, &s->out[0]);
        gte_ldv(gteV1, &s->out[1]);
        gte_ldv(gteV2, &s->out[2]);
        gte_rtpt();
        s->u.texture = (FaceTexture *)(s->mesh.textures + s->face->texture);
        s->flag = gteFLAG;
        gte_nclip();
        s->nclip = gteMAC0;
        s->faceCount--;
        gte_avsz3();
        s->depth = gteOTZ;
        if (s->depth > (viewAll ? drawFarDepth() : s->farDepth))
            continue;
        STORE_SZ3(&s->z[0], &s->z[1], &s->z[2]);
        gte_stsxy3(&s->xy[0], &s->xy[1], &s->xy[2]);
        gte_ldv(gteV0, &s->out[3]);
        gte_rtps();
        STORE_SZ(&s->z[3]);
        s->xy[3].vx = gteSXY2.vx;
        s->xy[3].vy = gteSXY2.vy;
        if (ALL_XY(vx, <, (u_short)s->mesh.clip.x0))
            continue;
        if (ALL_XY(vx, >, (u_short)s->mesh.clip.x1))
            continue;
        if (ALL_XY(vy, <, (u_short)s->mesh.clip.y0))
            continue;
        if (ALL_XY(vy, >, (u_short)s->mesh.clip.y1))
            continue;
        if (s->mesh.animated)
            TEXTURE_FRAME(s->u.texture);
        s->corners[0].color = s->face->corners[0];
        s->corners[1].color = s->face->corners[1];
        s->corners[2].color = s->face->corners[2];
        s->depth = (s->depth - (s->face->z << 4)) >> s->depthShift;
        if (s->depth < 4)
            s->depth = 4;
        else if (s->depth > DEPTH_LAST)
            s->depth = DEPTH_LAST;
        s->nclip = -abs(s->nclip);
        s->late = exactView && (s->flag || s->nclip < -4080) && s->kind.head.flags2 & 0xc0;
        if (!exactView && (s->flag || s->nclip < -4080) && (s->kind.head.flags2 & 0xc0)) {
            s->corners[0].info = s->u.texture->tpage | s->abr;
            s->corners[1].info = s->u.texture->clut;
            s->corners[3].uv = s->u.texture->uv[3];
            s->corners[0].uv = s->u.texture->uv[0];
            s->corners[1].uv = s->u.texture->uv[1];
            s->corners[2].uv = s->u.texture->uv[2];
            for (s->i = 0; s->i < 4; s->i++) {
                gte_ldv(gteIR, &s->out[s->i]);
                gte_rtirtr();
                s->corners[s->i].xy.vx = gteIR.vx;
                s->corners[s->i].xy.vy = gteIR.vy;
                s->corners[s->i].z = gteIR.vz;
            }
            s->nearMask = ((unsigned int)(s->corners[0].z - s->nearDepth) >> 31) & 1;
            s->nearMask |= ((unsigned int)(s->corners[1].z - s->nearDepth) >> 30) & 2;
            s->nearMask |= ((unsigned int)(s->corners[2].z - s->nearDepth) >> 29) & 4;
            s->nearMask |= ((unsigned int)(s->corners[3].z - s->nearDepth) >> 28) & 8;
            if (s->nearMask == 0xf)
                continue;
            s->corners[2].info = s->depth;
            s->corners[0].color.cd = (s->u.texture->anim & 0xf0) | s->kind.head.type;
            s->corners[1].color.cd = s->kind.head.flags;
            s->corners[2].color.cd = s->kind.head.flags2;
            if (s->kind.head.flags)
                s->corners[0].color.cd |= 0xf0;
            s->i = 0;
            s->from = (u_long *)s->corners;
            for (; s->i < (int)(4 * sizeof(ClipVertex) / 4); s->i++)
                *s->clipped++ = *s->from++;
            s->counts.clipped++;
        } else {
            TEXTURED(s->prim)->clut = s->u.texture->clut;
            TEXTURED(s->prim)->tpage = s->u.texture->tpage | s->abr;
            TEXTURED(s->prim)->uv0 = s->u.texture->uv[0];
            TEXTURED(s->prim)->uv1 = s->u.texture->uv[1];
            TEXTURED(s->prim)->uv2 = s->u.texture->uv[2];
            TEXTURED(s->prim)->uv3 = s->u.texture->uv[3];
            TEXTURED(s->prim)->xy0 = s->xy[0];
            TEXTURED(s->prim)->xy1 = s->xy[1];
            TEXTURED(s->prim)->xy2 = s->xy[2];
            TEXTURED(s->prim)->xy3 = s->xy[3];
            PrimCorners(s->prim, 0, &s->out[0].vx, &s->out[1].vx, &s->out[2].vx, &s->out[3].vx);
            TEXTURED(s->prim)->rgb0 = s->corners[0].color;
            TEXTURED(s->prim)->rgb1 = s->corners[1].color;
            TEXTURED(s->prim)->rgb2 = s->corners[2].color;
            TEXTURED(s->prim)->rgb3 = s->corners[3].color;
            TEXTURED(s->prim)->len = s->len;
            setcode(s->prim, s->kind.prim.code);
            AddPrimLate(s->ot + s->depth, (P_TAG *)s->prim, s->late, 1);
            s->prim += s->primSize;
        }
    }
    if ((s->item - 1)->objectRot) {
        gte_SetLightMatrix((s->item - 1)->objectRot);
    }
}
