/* Helpers of the renderers that draw the faces of a DrawItem (src/list0.cpp, src/list1.cpp). They work on
   the scratchpad through the local pointer s, which every such function has. Names are inferred. */
#ifndef FACE_H
#define FACE_H

extern "C" FaceTexture *animBuffer;

/* Parts of a primitive at the places the layout gives. */
#define PRIM_XY(p, part) (*(DVECTOR *)((u_char *)(p) + s->layout->part))
#define PRIM_RGB(p, part) (*(FaceCorner *)((u_char *)(p) + s->layout->part))
#define PRIM_UV(p, part) (*(UV *)((u_char *)(p) + s->layout->part))
#define TEXTURED(p) ((TexturedPrim *)(p))

/* Vertex of the face; the face holds its byte offset. */
#define VERTEX(offset) ((SVECTOR *)((u_char *)s->mesh.vertices + s->face->offset))

/* The original wrote only the low half of the long, and compared all of it. What was in the high half came from other renderers: parts of
   pointers, which are positive below 2 GB. */
#define STORE_SZ(r) *(r) = (u_short)gteSZ3
#define STORE_SZ3(r0, r1, r2) \
    *(r0) = (u_short)gteSZ1; \
    *(r1) = (u_short)gteSZ2; \
    *(r2) = (u_short)gteSZ3

#define gte_ldv(v, r) \
    (v).vx = (r)->vx; \
    (v).vy = (r)->vy; \
    (v).vz = (r)->vz

#define ALL_XY(c, op, limit) (s->xy[0].c op limit && s->xy[1].c op limit && s->xy[2].c op limit && s->xy[3].c op limit)

/* Set by the projection when a corner is behind the camera. It lands mirrored on the screen then, so the area there does not tell which way
   the face looks; the original left out many faces at the edge of the screen because of that. */
#define FLAG_BEHIND 0x40000

/* The same from the places of the corners in front of the camera. Uses the current rotation and position. */
static inline bool facesViewer(SVECTOR *v0, SVECTOR *v1, SVECTOR *v2)
{
    SVECTOR *v[3] = {v0, v1, v2};
    int64_t p[3][3];
    int i, j;

    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++)
            p[i][j] = ((gteR[j][0] * v[i]->vx + gteR[j][1] * v[i]->vy + gteR[j][2] * v[i]->vz) >> 12) + gteTR[j];
    }
    return p[0][0] * (p[1][1] * p[2][2] - p[2][1] * p[1][2]) - p[1][0] * (p[0][1] * p[2][2] - p[2][1] * p[0][2])
        + p[2][0] * (p[0][1] * p[1][2] - p[1][1] * p[0][2]) < 0;
}

/* Another picture of an animated texture. */
#define TEXTURE_FRAME(t) if ((t)->anim & 0xf) (t) = &animBuffer[(t)->frame]

#endif
