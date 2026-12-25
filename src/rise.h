/* rise: one who lies gets to his feet again: over his side to hands and knees, a foot under him,
 * up into the pose that somebody else gives. It begins exactly as he lies and ends exactly in that
 * pose, and all the way his bones keep their lengths. */
#ifndef RISE_H
#define RISE_H
#include <stdbool.h>

#include "fall.h"

#define RISE_KEYS 5
#define RISE_PARTS 24

typedef struct {
    Vec3 part[RISE_PARTS]; /* places and directions that a body is built from again */
} RisePose;

typedef struct {
    BodyBuild build;
    Fall limbs;              /* the body that does it: the keys only say where to */
    RisePose key[RISE_KEYS]; /* the last one is that of the pose he goes to */
    float at_s[RISE_KEYS];
    int32_t count;
    float age_s, ground_m;
    Vec2 sole_m[2][SIDE_COUNT]; /* ankle to ball, ball to toe: as he lay, as he will stand */
    Vec3 pelvis;                /* where he lay */
    Vec3 along;                 /* from his hips to his head, level */
    Vec3 hilt;                  /* what his right hand takes up on the way */
    bool takes_hilt;
} Rise;

/* `hilt`: the middle of it where it lies, or NULL; out of his reach it stays there. lasts_s: 1.2
 * in haste, 2 with trouble. */
void rise_begin(Rise *rise, const Skeleton *lies, const BodyBuild *build, float ground_m,
                const Vec3 *hilt, float lasts_s);
/* where the hips of the pose he rises to belong, so that a foot of it stands where he sets it */
Vec2 rise_place(const Rise *rise);
/* One step towards `to`, which may move. False: he is up, and `body` is `to`. */
bool rise_step(Rise *rise, const Skeleton *to, Skeleton *body, float dt_s);
/* 0 lies .. 1 stands */
float rise_share(const Rise *rise);
/* the hand is at the hilt: from here on the sword goes with it */
bool rise_has_hilt(const Rise *rise);
#endif
