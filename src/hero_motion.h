/* hero_motion: what others need to know of the hero's movement and nothing more: how fast she is
 * meant to go (the settings), and how she moves at the end of a step (her gait, her clothes, the
 * panel), which sim_hero_motion fills in. */
#ifndef HERO_MOTION_H
#define HERO_MOTION_H
#include <stdbool.h>

#include "vec.h"

#define HERO_WALK_MPS 1.35f
#define HERO_RUN_MPS 4.5f
#define HERO_SPRINT_MPS 6.5f

#define HERO_STEP_M 0.45f /* she steps up and down things so high in her gait */

typedef struct { /* over level ground */
    float walk_mps, run_mps;
    float sprint_mps;   /* no faster than run_mps: she does not sprint */
    float turn_about_s; /* a turn about, from a walk; 0: as fast as a small one */
} HeroPace;

typedef struct { /* her flash step (flash_step.h) */
    float way_m;  /* 0: she cannot */
    float rest_s; /* from one to the next */
} FlashPace;

typedef struct {
    Vec3 pos; /* the point on the ground (or in the air) between her feet */
    Vec3 vel;
    float facing_rad; /* which way she means to go or look: the head may turn there at once */
    bool grounded;
    Vec2 accel_mps2;   /* over the ground in this step, 1 g at most: what she leans into. A curve is
                          in it too, as the pull to its inside. */
    float heading_rad; /* which way her body is turned, on its way to facing_rad; when she is slow
                          it need not be the way she goes */
    float turn_radps;  /* how fast that turns, counter-clockwise positive */
    Vec2 strives;      /* the way she wants to go and cannot, against a wall or rock too steep for
                          her: 0 free .. length 1 held for good */
} HeroMotion;
#endif
