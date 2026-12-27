/* clip_actor: somebody who does what a clip shows. The clip leads all of his body; nothing here
 * keeps him in balance, the swordsman of the clip did that. His own legs, arms and trunk are as
 * long as his build says: feet stay where they stand, and both fists on the one hilt. */
#ifndef CLIP_ACTOR_H
#define CLIP_ACTOR_H
#include "clip.h"
#include "terrain.h"
#include "thrown_katana.h"

typedef struct { /* one clip laid out in the world */
    const Clip *clip;
    float time_s;
    Vec2 from; /* this place of the clip, in lengths of the leg */
    Vec2 at;   /* is here */
    float turn_rad;
} ClipPlay;

typedef struct {
    const BodyBuild *build; /* borrowed */
    ClipPlay now, was;
    float fades_s, faded_s; /* from `was` over to `now`; faded_s >= fades_s: only `now` */
    Vec3 hands_m;           /* so far his hands are put aside, to meet what they shall meet */
} ClipActor;

/* He begins with this clip at from_s, his hips over `at`, and faces heading_rad there. */
void clip_actor_begin(ClipActor *actor, const BodyBuild *build, const Clip *clip, float from_s,
                      Vec2 at, float heading_rad);
/* Goes over to another clip, or another time of the same, within fades_s. His hips stay where they
 * are and he goes on facing the same way. */
void clip_actor_go_on(ClipActor *actor, const Clip *clip, float from_s, float fades_s);
/* below 0: he goes back the way he came */
void clip_actor_step(ClipActor *actor, float dt_s);
/* His joints and axes and the sword in his hands at this moment; not `prev`. */
void clip_actor_pose(const ClipActor *actor, const Terrain *terrain, Skeleton *body,
                     KatanaPose *sword);
float clip_actor_heading(const ClipActor *actor); /* the way his hips face */
#endif
