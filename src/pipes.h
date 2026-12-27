/* pipes: bodies of animals as bent pipes. A pipe runs through up to five points and is as broad and
 * deep as a table says. Its net is cut once; for a picture the card gets the points alone and bends
 * the net along them (deer.glsl). */
#ifndef PIPES_H
#define PIPES_H
#include "mat4.h"
#include "solid_mesh.h"
#include "vec.h"

#define PIPE_POINTS 5

typedef struct { /* as deer.glsl reads it: places from the picture's origin */
    Vec4 points[PIPE_POINTS]; /* w of the first: how many; of the second: 1 or -1, on which side of
                                 the ring its upper side is; of the third: by which part its middle
                                 is wider just now */
    Vec4 side;                /* unit: its breadth; w: whose it is */
} PipeWay;

typedef struct {
    Vec3 points[PIPE_POINTS]; /* in the world */
    int32_t count;
    Vec3 side;    /* unit, about square to it: its breadth */
    Vec3 upper;   /* roughly the way its upper side looks */
    float long_m; /* at rest */
    const float (*sizes)[3]; /* 0..1 along it; half the breadth and half the depth */
    int32_t size_rows;
    float size_m; /* what the sizes are parts of */
    int32_t cols, rows;
    float wider; /* by this part in the middle: a trunk full of air */
    uint8_t stuff;
} Pipe;
#define PIPE_SIZES(table) .sizes = (table), .size_rows = (int32_t)(sizeof(table) / sizeof((table)[0]))

typedef struct { /* one of the two is wanted: the net, or the points */
    SolidMesh *mesh;
    PipeWay *ways;
    Vec3 origin;
    int32_t self, count;
    int32_t step;  /* of the net: 1 every column and row, 2 every other */
    uint8_t share; /* MeshVertex.share of all its vertices */
} PipeSink;

void pipe_add(PipeSink *to, const Pipe *pipe);
#endif
