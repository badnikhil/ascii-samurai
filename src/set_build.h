/* set_build: puts the things of a LookSet together out of flat faces, boxes and nets, each a dark
 * body with signs on it. Which sign stands where, and how bright it is, is chosen here; its colour
 * goes by what it is made of (things.glsl). */
#ifndef SET_BUILD_H
#define SET_BUILD_H
#include "look_set.h"

typedef struct { /* a flat face: its upper left corner as seen from outside, and two unit ways */
    Vec3 at, right, down;
} SetFace;

typedef struct {       /* what a surface is covered with */
    const char *signs; /* one of them for each cell, by chance; a space leaves it dark */
    uint8_t stuff;     /* ThingStuff */
    Vec2 cell_m;
    float tone, uneven; /* how bright; and the share by which one sign differs from the next */
} SetWeave;

typedef struct {
    Vec2 at_m, cell_m; /* the middle of the sign, from the corner of the face */
    uint8_t stuff;
    char glyph;
    float tone;
} SetSign;

SetFace set_face_south(float west, float y, float top); /* it looks to the south */
SetFace set_face_west(float x, float north, float top);
SetFace set_face_up(float west, float north, float z);

void set_sign(LookSet *set, const SetFace *face, const SetSign *sign);
/* the dark body: hides what is behind it */
void set_body(LookSet *set, const SetFace *face, Vec2 size_m, uint8_t stuff);
void set_signs(LookSet *set, const SetFace *face, Vec2 size_m, const SetWeave *weave);
void set_cover(LookSet *set, const SetFace *face, Vec2 size_m, const SetWeave *weave); /* both */
/* its south, west and upper side; the camera never sees the others */
void set_box(LookSet *set, Vec3 low, Vec3 high, const SetWeave *sides, const SetWeave *top);
/* a net of points as in solid_mesh.h, its body and its signs */
void set_net(LookSet *set, const Vec3 *points, int32_t cols, int32_t rows, bool closed,
             const SetWeave *weave);
/* turned round an upright axis; profile: half its breadth and the height over the foot, from above
 * to below */
void set_turned(LookSet *set, Vec3 foot, const Vec2 *profile, int32_t rows, int32_t cols,
                const SetWeave *weave);
void set_lamp(LookSet *set, Vec3 at, float strength);
#endif
