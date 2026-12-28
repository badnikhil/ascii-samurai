/* hero_gait: how she walks and runs. From where her body is and how fast it goes each step, it
 * works out her 22 joints: the length and rate of her steps, feet that stay where they were put
 * down while the body travels over them, hips that vault over the leg (walking) or bounce on it
 * (running), arms against the legs, and a lean into every push and turn.
 *
 * It moves nobody. Whoever moves the hero fills a HeroMotion; the gait follows, whatever the
 * motion does, so the controller can change without a line here. The feet stand on the terrain
 * and on the flat tops of things (around->colliders; NULL: there are none), but no balance or grip
 * is worked out. */
#ifndef HERO_GAIT_H
#define HERO_GAIT_H
#include <stdbool.h>
#include <stdint.h>

#include "hero_motion.h"
#include "hero_walk.h"
#include "skeleton.h"
#include "vec.h"
#include "world.h"

#define HERO_STILL_MPS 0.05f /* slower than that she stands */

typedef struct {
    Vec3 ankle;        /* where it is */
    float heading_rad; /* which way the toes point */
    float pitch_rad;   /* above 0 the toes are up and the heel touches, below 0 the heel is up */
    bool planted;      /* on the ground: then `sole` does not move */
    bool may_lift;     /* planted, and its stance has begun: it leaves when the stance is over */
    Vec3 sole;         /* the ground under the ankle when the foot stands flat */
    /* in the air */
    Vec3 path, path_vel, path_acc; /* the ankle on its way, without the lift over the ground */
    float swing;                   /* 0..1 of the way */
    float lift_pitch_rad;          /* the pitch it left the ground with */
} Foot;

typedef struct {      /* what she does with her trunk besides walking: all 0 is nothing */
    float pelvis_rad; /* turned to the left of the way she faces */
    float chest_rad;  /* the same, not counted from the pelvis */
    float lean;       /* tangent, forward */
    float sink_m;     /* the hips lower, the knees bent */
    float split_m;    /* the right foot so far ahead of the left one, when she stands */
    float steady;     /* 0 .. 1: her shoulders no longer swing against her steps */
    bool upright;     /* she does not lean into the push of her feet */
    float strides_hz; /* she steps no slower than that into a posture that she needs soon */
    bool stands_fast; /* a foot that is down stays, whether it is in its place or not, while its
                         leg reaches it */
    float bow_rad;    /* bent forward from the hips, back straight */
    float back_m;     /* the hips so far behind the feet, on a seat */
    /* Above 0: into a blow, her right foot goes ahead and comes down in so long. The left one stays
     * until then, and is drawn up after it. */
    float lunge_in_s;
    bool slides;      /* on guard: the right foot always ahead, the left one drawn up to it, both
                       * hardly off the ground */
    bool keeps_split; /* also while she goes on, not only as she stands */
    float rests_later_s; /* so far on in the way one stands, that two do not sway together */
} HeroStance;

typedef struct { /* where she looks when somebody directs her; all 0: where she goes */
    bool is_led;
    bool is_cued; /* to something a take wants her to see: that goes before what she minds */
    float left_rad, up_rad; /* from the way her body is turned, as far as a neck turns */
} HeroGaze;

typedef struct {
    const BodyBuild *build; /* borrowed: whose body it is, hers or a villager's */
    const HeroWalk *walk; /* recorded: her trunk and arms go by it; NULL: by formulas */
    Skeleton body;
    HeroGaze gaze;     /* set by a take, before hero_gait_step */
    float look_up_rad; /* so far her chin is up, on its way there */
    float snow_m; /* its depth ahead of her, set before hero_gait_step: her feet lift over it */
    HeroStance stance; /* set by whoever uses her arms, before hero_gait_step */
    Foot foot[SIDE_COUNT];
    float phase;       /* 0..1 through the stride: the left heel strikes at 0, the right at 0.5 */
    float heading_rad; /* the motion's: which way her body is turned */
    float facing_rad;  /* the motion's: where she is turning to */
    float look_rad;    /* how far the head is turned from there, on its way to facing_rad */
    bool running;
    float run;      /* 0 walking .. 1 running, eased */
    float vigour;   /* 0 standing .. 1 a full walk or any run, eased */
    Vec2 vel;       /* the body's, as fast as she can follow it: see push_felt */
    Vec2 accel;     /* the push she leans into, m/s^2 */
    Vec2 strives;   /* the motion's: what holds her up; she leans in with her hands before her */
    float climb;    /* the rise over run before her while she goes up it or strives to, eased */
    float sink_m;   /* how much lower than the gait asks the hips are, for the feet to be reached */
    float sink_mps; /* and how fast they go down */
    /* only with `walk`: */
    float stands_s;       /* since she stands */
    Vec2 sways, sways_ps; /* her trunk goes on as her feet stop, and swings back: tangents */
    float leads_rad;      /* the breast turns ahead of her feet */
    float hips_m;         /* their height above the motion's pos.z */
    bool airborne;
} HeroGait;

/* 0 .. 1: how much of her is walking as recorded */
static inline float hero_gait_recorded(const HeroGait *gait) {
    return gait->walk ? 1 - gait->run : 0;
}
/* standing still at motion->pos, turned to motion->heading_rad */
void hero_gait_stand(HeroGait *gait, const HeroMotion *motion, const EntitySurroundings *around);
/* the same for another body than hers, which stays borrowed */
void hero_gait_stand_as(HeroGait *gait, const BodyBuild *build, const HeroMotion *motion,
                        const EntitySurroundings *around);
/* one step, after the motion's own */
void hero_gait_step(HeroGait *gait, const HeroMotion *motion, const EntitySurroundings *around,
                    float dt_s);
uint32_t hero_gait_hash(const HeroGait *gait);
#endif
