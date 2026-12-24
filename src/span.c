/* The inner loops of the software triangle filler (drawtri.cpp). In the original they are assembler; this does the same, pixel for pixel. */
#include "port.h"
#include "drawtri.h"

static u_long spanStep;     /* fraction of du in the upper half, dv as 8.8 in the lower half */
static u_char spanStepU;    /* whole part of du */

/* Remembers the step of u and v (16.16) for the functions below. */
void SetSpanStep(int du, int dv)
{
    spanStep = (u_long)du << 16 | ((u_long)dv >> 8 & 0xffff);
    spanStepU = (u_char)(du >> 16);
}

/* u has 16 bits of fraction, v only 8; what v carries out of its 16 bits goes into the fraction of u, as in the original's register. */
#define SPAN_START(u, v) \
    u_long pos = (u_long)(u) << 16 | ((u_long)(v) >> 8 & 0xffff); \
    u_long step = spanStep; \
    u_char column = (u_char)((u) >> 16)

#define SPAN_TEXEL texture[(pos & 0xff00) | column]

#define SPAN_NEXT \
    pos += step; \
    column = (u_char)(column + spanStepU + (pos < step))

/* Every span is written from its right end to the left: dst points behind the last pixel. */
void FillSpan(u_char *dst, int u, int v, int count, u_char *texture)
{
    SPAN_START(u, v);

    while (--count >= 0) {
        *--dst = SPAN_TEXEL;
        SPAN_NEXT;
    }
}

void FillSpanFlat(u_char *dst, int color, int count)
{
    if (count > 0)
        memset(dst - count, color, count);
}

void FillSpanGouraud(u_char *dst, int shade, int dshade, int count, u_char *shadeRow)
{
    while (--count >= 0) {
        *--dst = shadeRow[shade >> 16 & 0xff];
        shade += dshade;
    }
}

/* Each texel looked up in shadeRow. */
void FillSpanShade(u_char *dst, int u, int v, int count, u_char *texture, u_char *shadeRow)
{
    SPAN_START(u, v);

    while (--count >= 0) {
        *--dst = shadeRow[SPAN_TEXEL];
        SPAN_NEXT;
    }
}

/* The texel and the pixel that is there already are the index into blend. */
void FillSpanSemi(u_char *dst, int u, int v, int count, u_char *texture, u_char *blend)
{
    SPAN_START(u, v);

    while (--count >= 0) {
        dst--;
        *dst = blend[*dst << 8 | SPAN_TEXEL];
        SPAN_NEXT;
    }
}
