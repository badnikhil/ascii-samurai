/* horse_gait: how a horse stands, walks, trots, canters and gallops. From where its body is, how
 * fast it goes and at which pace, it works out the joints. Which hoof comes down when is a table of
 * the published gaits; a planted hoof stays where it is. How the trunk rises, sinks and rocks is
 * not posed: the push of the hooves that are down, as strong as they have to be to carry it through
 * a stride, moves it against its weight. The neck is a rod on a spring that its withers shake. Tail
 * and mane hang, swing and stream. It moves nobody. */
#ifndef HORSE_GAIT_H
#define HORSE_GAIT_H
#include <stdbool.h>
#include <stdint.h>

#include "hooves.h"
#include "horse_jump.h"
#include "skeleton.h"
#include "vec.h"
#include "world.h"

#define HORSE_WITHERS_M 1.35f /* all other lengths are parts of it */
#define HORSE_KG 350.0f

typedef enum { HORSE_WALK, HORSE_TROT, HORSE_CANTER, HORSE_GALLOP, HORSE_PACES } HorsePace;

#define HORSE_TAIL_CHAINS 3 /* of hair, side by side from its left to its right */
#define HORSE_TAIL_NODES 4  /* of each; the first is the end of the bone */
#define HORSE_LOCKS 41 /* of the mane; the first hangs over its brow */
typedef enum {
    HORSE_DOCK, /* where the tail begins */
    HORSE_CROUP,
    HORSE_BELLY,
    HORSE_GIRTH,
    HORSE_CHEST,
    HORSE_NECK, /* where it leaves the trunk: its middle */
    HORSE_THROAT,
    HORSE_POLL, /* behind the ears */
    HORSE_NOSE,
    HORSE_SEAT, /* the lowest point of the saddle */
    HORSE_EAR_LEFT, /* the tips */
    HORSE_EAR_RIGHT,
    HORSE_TAIL, /* + its nodes, see horse_tail_joint */
    HORSE_MANE = HORSE_TAIL + HORSE_TAIL_CHAINS * HORSE_TAIL_NODES, /* + the ends of its locks */
    HORSE_LEGS = HORSE_MANE + HORSE_LOCKS,      /* + LEG_JOINTS * Hoof + LegJoint */
    HORSE_JOINTS = HORSE_LEGS + LEG_JOINTS * HOOF_COUNT
} HorseJoint;

typedef struct {
    Vec3 at[HORSE_JOINTS];
    BodyAxes trunk;
    Vec3 brow; /* unit: out of its forehead */
} HorsePose;

typedef struct { /* what its body does in this step */
    Vec3 pos;    /* the ground under the middle of its trunk */
    Vec3 vel;
    float heading_rad, turn_radps;
    HorsePace pace;
    bool leads_left; /* canter and gallop: which fore leg reaches out last and farthest */
    Vec2 wind_mps;
    const HorseJump *jump; /* NULL: it never jumps */
} HorseMotion;

typedef struct { /* what it does with its head, ears and tail; angles in radians */
    bool grazes; /* its lips on what is under them; nose_rad then comes on top */
    float lips_least_m; /* and no lower than this: the water it drinks */
    float neck_rad; /* over the level */
    float nose_rad; /* the same for the line from its brow to its nose */
    float look_rad; /* to its left */
    float ear[2];   /* left and right: 1 pricked forward .. -1 laid back */
    float tail_rad; /* to its left: it swishes */
    float shifts;   /* -1..1: standing, its weight over the legs of one side */
    float quick;    /* how fast it gets there: 1 at ease, more in a fright */
} HorseBearing;

typedef struct {
    Vec3 at;
    Vec3 from;    /* where it let go, carried along with the body; z: over the ground */
    float swing;  /* 0..1 of the way through the air */
    float comes;  /* 0..1: when in the stride it comes down */
    bool planted;
} HorseHoof;

typedef struct { /* a value on its way */
    float at, rate;
} HorseEase;

typedef struct {
    float phase; /* 0..1 through the stride */
    float rate_hz, duty[2]; /* the share of the stride that a hind, a fore hoof is down */
    float gallops; /* 0 walk, trot .. 1 canter, gallop; eased */
    HorseHoof hoof[HOOF_COUNT];
    HorseEase croup_m, withers_m; /* the ground under them */
    HorseEase rise_m, pitch_rad;  /* of the trunk, by the push of the hooves; pitch: fore end up */
    HorseEase lean_rad;           /* above 0 its left side is up */
    HorseEase nod_rad;
    /* leaping: its fore end up, and its trunk down on its bent legs before and after */
    HorseEase leap_rad, crouch_m;
    HorseJumpDoes jumps;      /* in the step before */
    Vec3 hoof_off[HOOF_COUNT]; /* what is left of the way from where a hoof was as that changed */
    HorseEase neck, nose, look, ear[2], tail, shift;
    float breath, out_of_breath; /* 0..1 through a breath; 0 at rest .. 1 after a gallop */
    Vec3 hair_mps[HORSE_LEGS - HORSE_TAIL];
    float torn_s; /* the time of the eddies that run down its tail */
    float laden_rad; /* so far it gives to its left under who climbs on there; set from outside */
    HorsePose pose, prev;
} HorseGait;

void horse_gait_stand(HorseGait *gait, const HorseMotion *motion, const EntitySurroundings *around);
void horse_gait_step(HorseGait *gait, const HorseMotion *motion, const HorseBearing *bearing,
                     const EntitySurroundings *around, float dt_s);
HorsePose horse_pose_at(const HorseGait *gait, float alpha); /* between the last two steps */
/* -1..1, cantering and galloping: 1 stretched out over the fore legs that carry, -1 gathered */
float horse_stretched(const HorseGait *gait);
float horse_flanks(const HorseGait *gait); /* 0..1: how wide they are now */
uint32_t horse_gait_hash(uint32_t hash, const HorseGait *gait);

typedef struct { /* m/s: where each pace is at home */
    float slowest_mps, usual_mps, fastest_mps;
} HorseSpeeds;
extern const HorseSpeeds HORSE_SPEEDS[HORSE_PACES];
/* short ones that fall to its left; the others, long, to its right */
static inline bool horse_lock_is_left(int32_t lock) {
    return lock % 3 == 0 && lock > 0;
}
float horse_stride_hz(HorsePace pace, float speed_mps);

static inline int32_t horse_leg_joint(int32_t hoof, LegJoint joint) {
    return HORSE_LEGS + LEG_JOINTS * hoof + (int32_t)joint;
}
static inline int32_t horse_tail_joint(int32_t chain, int32_t node) {
    return HORSE_TAIL + HORSE_TAIL_NODES * chain + node;
}
/* a place on its trunk, parts of its height: ahead of the middle, to its left, up */
Vec3 horse_on_trunk(const HorsePose *pose, Vec3 at);
Vec3 horse_lock_root(const HorsePose *pose, int32_t lock); /* where a lock of its mane grows */
/* the sole of a foot stands there, in the middle of the stirrup: high enough that her knees bend */
#define HORSE_STIRRUP_AHEAD 0.165f
#define HORSE_STIRRUP_ASIDE 0.225f
#define HORSE_STIRRUP_UP 0.580f
Vec3 horse_stirrup(const HorsePose *pose, bool is_left);
/* the top of what a hoof steps on there: the land, or a thing no higher than a step over from_m */
float horse_ground_m(const EntitySurroundings *around, Vec2 at, float from_m);
#endif
