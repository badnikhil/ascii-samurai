/* clip: the movement of a real swordsman, made ready to be put on our people: our joints found by
 * their names, z up, sizes counted in lengths of his leg, feet that stand made to stand quite
 * still, and the sword worked out from the two fists that hold it. */
#ifndef CLIP_H
#define CLIP_H
#include "bvh.h"
#include "skeleton.h"

typedef enum { /* pairs, the left one first */
               CLIP_HIP,
               CLIP_KNEE = CLIP_HIP + SIDE_COUNT,
               CLIP_ANKLE = CLIP_KNEE + SIDE_COUNT,
               CLIP_TOE = CLIP_ANKLE + SIDE_COUNT,
               CLIP_SHOULDER = CLIP_TOE + SIDE_COUNT,
               CLIP_ELBOW = CLIP_SHOULDER + SIDE_COUNT,
               CLIP_WRIST = CLIP_ELBOW + SIDE_COUNT,
               CLIP_WAIST = CLIP_WRIST + SIDE_COUNT,
               CLIP_NECK,
               CLIP_OTHER, /* the guard of the sword that comes at him, if it was recorded */
               CLIP_POINTS
} ClipPoint;

typedef struct { /* floats only: clip_sample goes over them all alike */
    /* z of ankles and toes: over where they are when the foot stands; of the others: over where the
     * ankles are then */
    Vec3 at[CLIP_POINTS];
    Vec3 head_left, head_up; /* unit, as the two below */
    Vec3 blade, edge;        /* from the guard to the tip; out of the edge */
    Vec3 other_blade;        /* the same of the other sword, unit; 0: not recorded */
    float left_holds;        /* 0 .. 1: the left hand is on the hilt too */
} ClipFrame;

typedef struct {
    ClipFrame *frame; /* owned */
    int32_t frames;
    float frame_s;
    float arm; /* his, from the shoulder to the wrist, in lengths of his leg */
} Clip;

/* NULL: it is made; else what is missing */
MUST_CHECK const char *clip_make(Clip *clip, const Bvh *bvh);
MUST_CHECK bool clip_load(Clip *clip, const char *path); /* says on stderr what is wrong */
void clip_free(Clip *clip);
float clip_long_s(const Clip *clip);
/* smooth between the frames; before the first and after the last he stands as in those */
void clip_sample(const Clip *clip, float time_s, ClipFrame *out);
/* when the point of the sword is fastest, between the two times: there a cut lands */
float clip_fastest_s(const Clip *clip, float from_s, float to_s);
#endif
