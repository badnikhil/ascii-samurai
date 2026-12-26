/* fall: a body whose strength is gone, from any pose down to where it lies. Weights at the joints
 * on bones that keep their lengths; the knees give first, each at its own moment, the back a little
 * later. It ends at rest, exactly: from then on nothing moves.
 *
 * Inside it goes in steps of FALL_DT_S, so 60 and 960 steps a second give the same fall. */
#ifndef FALL_H
#define FALL_H
#include <stdbool.h>
#include <stdint.h>

#include "skeleton.h"

#define FALL_DT_S (1.0f / 960)
#define FALL_ROPES_MAX 49

typedef struct { /* two joints are never nearer or farther than this */
    uint8_t a, b;
    float least_m, most_m;
    float holds_s; /* above 0: only so long after the beginning */
} FallRope;

typedef struct {
    /* Where he began to fall, over the ground: the joints below are counted from there. Friction
     * moves them by 6 um in a step, and 400 m from the corner of the land a float knows no such
     * way: there nothing held him, and he slid until he was stopped. */
    Vec2 origin;
    Vec3 at[JOINT_COUNT], was[JOINT_COUNT]; /* now and FALL_DT_S before */
    FallRope rope[FALL_ROPES_MAX];
    int32_t rope_count;
    BodyBuild build;
    BodyAxes head;                     /* in the axes of the chest */
    float age_s, left_s;               /* left_s: of the caller's time, less than FALL_DT_S */
    float down_s, still_s;             /* since the trunk lies; since nothing moves */
    Vec3 knee_front[SIDE_COUNT];       /* unit: the way the knees bend */
    float off_trunk_m[3 * SIDE_COUNT]; /* elbows, wrists and hands are never nearer to it */
    float under_m[JOINT_COUNT];        /* so deep in the ground was the first pose */
    float fades_s; /* so long until all strength is gone; 0 after fall_begin, for whoever asks */
    bool touched[JOINT_COUNT];
    /* the hardest of what met the ground in the last fall_step: how fast, times the share of him
     * that hangs there; 0: nothing did */
    float hit_mps;
    Vec3 hit;
    /* thrown through the air: until his trunk meets the ground, and so long since then */
    bool is_thrown, flies;
    float landed_s;
    bool rests;
} Fall;

/* From this pose with this speed: that of the trunk; feet that stand on the ground have none. The
 * seed says which leg gives first and to which side he turns: three men, three seeds. */
void fall_begin(Fall *fall, const Skeleton *now, Vec3 push_mps, const BodyBuild *build,
                uint32_t seed);
/* After fall_begin, for whoever was in the middle of a movement: each joint goes on with its own
 * speed as well, and feet that stand stay. */
void fall_keeps_speed(Fall *fall, const Vec3 mps[JOINT_COUNT]);
/* Hurled: all of him goes with mps and turns with radps (by the right hand) about his middle. He
 * flies, reaches for the ground, comes down, slides and rolls on until that is used up. */
void fall_throw(Fall *fall, const Skeleton *now, Vec3 mps, Vec3 radps, const BodyBuild *build,
                uint32_t seed);
/* The same body with its strength back: its joints make for `to`, none faster than most_mps, as far
 * as bones, joints and the ground let them. Begin it with fall_begin from how he lies. */
void fall_lead(Fall *fall, const Vec3 to[JOINT_COUNT], float most_mps, Skeleton *body,
               float ground_m, float dt_s);
/* one step of the caller's: moves `body`, its joints now become its prev */
void fall_step(Fall *fall, Skeleton *body, float ground_m, float dt_s);
#endif
