/* bvh: a recorded movement as a BVH file has it (plain text): joints that hang on each other, and
 * for each frame the numbers that turn them. Names, axes and units are the file's own; clip.h makes
 * our people of it.
 *
 * Files come from outside: whatever is wrong in one, bvh_parse says so and holds nothing. */
#ifndef BVH_H
#define BVH_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "must_check.h"
#include "vec.h"

#define BVH_JOINTS_MAX 128
#define BVH_NAME_CHARS 48
#define BVH_FRAMES_MAX 40000
#define BVH_REST (-1) /* as a frame: nothing is turned */

typedef enum { BVH_X_POSITION, BVH_Y_POSITION, BVH_Z_POSITION, BVH_X, BVH_Y, BVH_Z } BvhChannel;

typedef struct {
    char name[BVH_NAME_CHARS]; /* of an end that has none: "End" */
    int32_t parent;            /* -1: the root. Always before its children */
    Vec3 offset;               /* from the parent */
    uint8_t channel[6];        /* BvhChannel, in the file's order */
    int32_t channels, first;   /* the first of them in a frame */
} BvhJoint;

typedef struct {
    BvhJoint joint[BVH_JOINTS_MAX];
    int32_t joints, channels, frames;
    float frame_s;
    float *value; /* owned: frames * channels */
} Bvh;

typedef struct { /* x, y, z: where the joint's own axes point */
    Vec3 at, x, y, z;
} BvhPlace;

/* `text` need not end with a 0. NULL: it is read; else what is wrong with it. */
MUST_CHECK const char *bvh_parse(Bvh *bvh, const char *text, size_t length);
MUST_CHECK bool bvh_load(Bvh *bvh, const char *path); /* says on stderr what is wrong */
void bvh_free(Bvh *bvh);
/* where all joints are in a frame, or BVH_REST */
void bvh_places(const Bvh *bvh, int32_t frame, BvhPlace out[BVH_JOINTS_MAX]);
#endif
