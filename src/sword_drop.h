/* sword_drop: a sword that a hand has let go of, down to where it lies on its flat side. Two
 * weights, at the end of the hilt and at the tip, as far apart as it is long; ground and bodies
 * stop it. */
#ifndef SWORD_DROP_H
#define SWORD_DROP_H
#include <stdbool.h>

#include "skeleton.h"
#include "thrown_katana.h"

typedef struct {
    Vec3 at[2], was[2]; /* end of the hilt, tip: now and a small step before */
    Vec3 flat;          /* unit: out of its flat side */
    float blade_m, hilt_m;
    float left_s, age_s, still_s, touched_s;
    float hit_mps; /* so hard it met the ground in the last sword_drop_step; 0: it did not */
    Vec3 hit;
    bool touches, lies;
} SwordDrop;

/* it goes on as it went between the two poses, dt_s apart, and by push_mps besides */
void sword_drop_begin(SwordDrop *drop, const KatanaPose *before, const KatanaPose *now, float dt_s,
                      Vec2 long_m /* blade, hilt */, Vec3 push_mps);
/* `body`: it falls beside him, not through him */
void sword_drop_step(SwordDrop *drop, const Skeleton *body, float ground_m, float dt_s);
KatanaPose sword_drop_pose(const SwordDrop *drop);
#endif
