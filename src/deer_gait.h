/* deer_gait: how a deer stands, walks, trots, gallops and flies. From where its body is and how
 * fast it goes each step it works out the joints: which hoof is in the air by the order of its
 * gait, hooves that stay where they were put down while the body travels over them, a trunk that
 * rocks with them, and the neck, ears and tail as whoever moves it asks. It moves nobody.
 *
 * The order of the feet (after Hildebrand): walking left hind, left fore, right hind, right fore,
 * a quarter of a stride apart; trotting the two across from each other together; galloping both
 * hind ones, a flight with the legs apart, both fore ones, a flight with them gathered. */
#ifndef DEER_GAIT_H
#define DEER_GAIT_H
#include <stdbool.h>
#include <stdint.h>

#include "terrain.h"
#include "vec.h"

typedef enum { DEER_WALK, DEER_TROT, DEER_GALLOP } DeerPace;
typedef enum { HOOF_LEFT_HIND, HOOF_LEFT_FORE, HOOF_RIGHT_HIND, HOOF_RIGHT_FORE, HOOF_COUNT } Hoof;

/* where the legs are joined to the body, and their joints from there down */
typedef enum { LEG_ROOT, LEG_UPPER, LEG_LOWER, LEG_FETLOCK, LEG_HOOF, LEG_JOINTS } LegJoint;
typedef enum {
    DEER_TAIL_ROOT,
    DEER_HIPS, /* the middle of the back over the hind legs */
    DEER_BACK,
    DEER_WITHERS, /* and over the fore legs */
    DEER_NECK,    /* where it leaves the trunk: its middle */
    DEER_THROAT,  /* half way up */
    DEER_POLL,    /* behind the ears */
    DEER_NOSE,
    DEER_TAIL_TIP,
    DEER_EAR_LEFT, /* the tips */
    DEER_EAR_RIGHT,
    DEER_LEGS, /* + LEG_JOINTS * Hoof + LegJoint */
    DEER_JOINTS = DEER_LEGS + LEG_JOINTS * HOOF_COUNT
} DeerJoint;

typedef struct {
    Vec3 at[DEER_JOINTS];
    Vec3 left; /* unit, level: across the trunk */
    Vec3 brow; /* unit: out of its forehead */
} DeerPose;

typedef struct { /* what its body does in this step */
    Vec3 pos;    /* the ground under the middle of its trunk; in a jump over the ground */
    Vec3 vel;
    float heading_rad;
    bool grounded;
} DeerMotion;

typedef struct { /* what it does with its head and tail; angles in radians */
    bool grazes; /* its lips on what is under them; nose_rad then comes on top */
    float lips_least_m; /* and no lower than this: the water it drinks */
    bool lies;
    float kneels; /* 0..1: its fore legs give a little */
    float curls;  /* rad: so much steeper the upper half of its neck goes than the lower one */
    float shifts; /* -1..1: standing, its weight over the legs of one side */
    bool stamps;  /* standing, it lifts a fore hoof and sets it down hard */
    float neck_rad; /* over the level */
    float nose_rad; /* the same for the line from its brow to its nose */
    float look_rad; /* to its left */
    float ear[2];   /* left and right: 1 pricked forward .. -1 laid back */
    float tail;     /* 0 hangs .. 1 up, its white side out */
    float quick;    /* how fast it gets there: 1 at ease, more in a fright */
} DeerBearing;

typedef struct {
    Vec3 at;
    Vec3 from;   /* where it let go, carried along with the body; z: over the ground */
    float swing; /* 0..1 of the way through the air */
    float fold;  /* 0..1: the pastern is folded back */
    bool planted;
} DeerHoof;

typedef struct { /* a value on its way */
    float at, rate;
} DeerEase;

typedef struct {
    float shoulder_m; /* the height of its withers; all other lengths go with it */
    DeerPace pace;
    float phase;              /* 0..1 through the stride */
    float begins[HOOF_COUNT]; /* when in the stride each comes down; eased between two gaits */
    float duty;               /* the share of the stride that a hoof is down */
    float gallops, flies;     /* 0..1, eased */
    float lies;               /* 0 on its legs .. 1 on the ground, its legs under it */
    DeerHoof hoof[HOOF_COUNT];
    DeerEase hips_m, withers_m; /* the ground under them */
    float breath;      /* 0..1 through a breath */
    float out_of_breath; /* 0 at rest .. 1 after a long gallop */
    bool stamping;     /* the fore hoof that is in the air just now */
    DeerEase curl, shift, kneel, neck, nose, look, ear[2], tail;
    DeerPose pose, prev;
} DeerGait;

void deer_gait_stand(DeerGait *gait, float shoulder_m, const DeerMotion *motion,
                     const Terrain *terrain);
void deer_gait_step(DeerGait *gait, const DeerMotion *motion, const DeerBearing *bearing,
                    const Terrain *terrain, float dt_s);
DeerPose deer_pose_at(const DeerGait *gait, float alpha); /* between the last two steps */
/* 0..1: how wide its flanks are now */
float deer_flanks(const DeerGait *gait);
uint32_t deer_gait_hash(uint32_t hash, const DeerGait *gait);

/* Its stride: how long, and which gait it goes at that speed. `before` keeps it from changing to
 * and fro on the border. */
float deer_stride_m(float shoulder_m, float speed_mps);
DeerPace deer_pace_at(float shoulder_m, float speed_mps, DeerPace before);

static inline int32_t deer_leg_joint(int32_t hoof, LegJoint joint) {
    return DEER_LEGS + LEG_JOINTS * hoof + (int32_t)joint;
}
static inline bool hoof_is_fore(int32_t hoof) {
    return hoof == HOOF_LEFT_FORE || hoof == HOOF_RIGHT_FORE;
}
static inline float hoof_side(int32_t hoof) { /* 1 left, -1 right */
    return hoof <= HOOF_LEFT_FORE ? 1.0f : -1.0f;
}
#endif
