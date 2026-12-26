/* whet_pose: how she looks while she sharpens her sword (whetstone.h): she kneels on her heels, bows
 * over the stone, and every stroke comes from her hips and shoulders, a little ahead of her hands.
 * All postures are here and none is a recording: whoever has better ones changes this file alone.
 *
 * Where steel meets stone is given and the sword follows from it, her hands from the sword and her
 * elbows from her hands: the blade never leaves the stone and a fist never the hilt. */
#ifndef WHET_POSE_H
#define WHET_POSE_H
#include "hero_sit.h"
#include "hero_sword.h"
#include "whetstone.h"

typedef struct { /* against her seat, as WHET_STAND_AT_M */
    float lean, twist, bow; /* rad: of the back forward, of the chest to the left, of the head */
    float rock_m;           /* so much her hips are off her heels */
    Vec3 palm[SIDE_COUNT], fingers[SIDE_COUNT], inward[SIDE_COUNT]; /* the last two: ways */
    KatanaPose blade; /* out of the sheath only */
} WhetPosture;

typedef struct { /* what stands before her, against her seat; it is there above 0 */
    Vec3 stand, stone; /* the middle of their undersides */
    Vec3 ladle, cup;   /* the end in her hand, and the other one */
    float has_stand, has_stone;
} WhetThings;

typedef struct {
    Skeleton stood;       /* as she stands there */
    WhetPosture from, now; /* from: as she began what she does */
    WhetThings things, things_prev;
    WhetDoing doing;
    bool had_blade; /* in `from` */
    float short_m;  /* so much an arm lacks to where its hand should be */
} WhetPose;

typedef struct {
    Skeleton *body;
    HeroSword *sword;
    HeroSit *sit; /* its hands, for the picture */
} WhetHer;

void whet_pose_begin(WhetPose *pose, const Whetstone *whet, const Skeleton *stood);
/* after whetstone_step: her joints, and the sword that is out of its sheath */
void whet_pose_step(WhetPose *pose, const Whetstone *whet, const WhetHer *her,
                    const SwordSurroundings *around, float dt_s);
/* where the edge lies on the stone, metres from the guard */
float whet_pose_contact_m(const Whetstone *whet);
#endif
