/* leaves: what comes loose from trees and bamboo, falls, lies and is swept up again.
 *
 * Two pools. A leaf in the air is a body: it rocks from side to side or rolls over its long axis
 * and glides, and the air carries it: the wind, the whirls of a gust, what she drags along as she
 * runs, the wind of her blade. A leaf that has come down is only a mark on the ground (LeafMark),
 * and is not stepped until air that moves takes it up again.
 *
 * Leaves watch the simulation, one call after each of its steps, and never change it. All of it
 * follows from the steps, so a replay shows the same. */
#ifndef LEAVES_H
#define LEAVES_H
#include <stdbool.h>
#include <stdint.h>

#include "mat4.h"
#include "must_check.h"
#include "vec.h"

#define LEAVES_FLYING_MAX 14000
/* the shares of it: fresh from a tree, hopping over the ground, afloat; the rest is for whirls and
 * for what she kicks up */
#define LEAVES_FRESH_MAX 8000
#define LEAVES_HOP_MAX 900
#define LEAVES_WHIRLED_MAX 9000 /* so many in all, and a gust takes up no more */
#define LEAVES_AFLOAT_MAX 5000
#define LEAVES_LYING_MAX 98304 /* one more takes the place of another */
#define LEAF_WHIRLS_MAX 24

typedef enum { LEAF_MAPLE, LEAF_CHERRY, LEAF_BAMBOO, LEAF_PETAL, LEAF_KINDS } LeafKind;

#define LEAF_HALF 42
#define LEAF_FREE 20
#define LEAF_STIRRED 10
#define LEAF_AFLOAT 30
#define LEAF_TO_LENS 31
typedef struct {      /* one leaf as leaves.glsl reads it */
    Vec3 at;          /* its middle, in the world */
    int8_t along[4];  /* 127 is 1: unit, from its stalk to its tip; then LEAF_HALF times
                         the half that is left of it (-1 the left one, 1 the right one, 0 both),
                         and more the freer it flies: up to LEAF_FREE fresh from a tree, up to
                         LEAF_STIRRED when it has lain already; afloat it goes from
                         LEAF_FREE to LEAF_AFLOAT as others gather round it;
                         LEAF_TO_LENS: near as it is, it is not left out */
    int8_t normal[4]; /* unit, out of its face; then its length, mm */
    uint8_t look[4];  /* the square root of its colour; its sign */
} LeafMark;

typedef enum { LEAF_FALLS, LEAF_FLOATS, LEAF_ON_HER } LeafState;

typedef struct {
    Vec3 at, prev; /* the middle of its swing, now and a step ago */
    Vec3 vel_mps;
    Vec3 wind_mps;                  /* there, some steps ago */
    float heading_rad, turns_radps; /* the way it swings or glides, and how that turns */
    float phase_rad, rate_radps;    /* of the swing or the roll */
    float swing_m;                  /* to each side; 0: it rolls */
    float steep;                    /* the slope of the leaf at the end of a swing */
    float yaw_rad;                  /* its tip against its heading */
    float falls_mps;                /* in still air */
    float free, prev_free;          /* 1 in open air .. 0 on what it lands on */
    float rests_m;                  /* the height of that, its normal, and whether it is water */
    Vec3 rests;
    bool over_water;
    int32_t seat; /* LEAF_ON_HER: LeafSeats.all, and where on it */
    Vec3 on_seat_m;
    LeafState state;
    bool is_fresh; /* it has not lain yet */
    LeafKind kind;
    float age_s;
    uint32_t own; /* a number of its own */
    LeafMark mark;
} Leaf;

/* air that moves for a while: a whirl that stands on the ground, or the push of a body */
typedef struct {
    Vec3 at; /* its foot */
    Vec3 goes_mps;
    float wide_m, high_m;
    float turns_mps, lifts_mps, spreads_mps; /* round it, up, and away from its middle */
    float age_s, lasts_s;
    bool is_hers;
} LeafWhirl;

#define LEAF_CARPETS_MAX 128
typedef struct {   /* a tree whose leaves lie already */
    uint32_t seed; /* 0: none */
    Vec2 at;
} LeafCarpet;

struct Sim;
struct LeafTops;
typedef struct Leaves {
    Leaf flying[LEAVES_FLYING_MAX];
    int32_t flying_count, fresh_count, afloat_count; /* the last two: of the last step */
    LeafMark lying[LEAVES_LYING_MAX];
    uint8_t lying_kind[LEAVES_LYING_MAX]; /* LeafKind */
    int32_t lying_count;
    uint32_t lying_changes; /* so many so far: how the card's copy notices */
    int32_t next_out;       /* of the lying ones, when there is no room */
    LeafWhirl whirls[LEAF_WHIRLS_MAX];
    int32_t whirl_count;
    float ran_m;   /* since the last whirl behind her */
    uint32_t cut;  /* so many her blade has parted so far */
    uint32_t made; /* every chance is a hash of this count */
    uint32_t step;
    int32_t day_of_year; /* of the last step: after a leap to another season all is new */
    LeafCarpet sown[LEAF_CARPETS_MAX];
    struct LeafTops *tops;             /* owned: roofs, stones and walls round her */
    LeafMark shown[LEAVES_FLYING_MAX]; /* leaves_show */
    int32_t shown_count;
    LeafMark to_lens; /* leaves_petal_to_lens; along[3] 0: none */
    bool keeps_water_clear; /* nothing floats */
} Leaves;

MUST_CHECK Leaves *leaves_make(void); /* NULL, with a message: out of memory */
void leaves_free(Leaves *leaves);     /* NULL is fine */
/* after each step of the simulation */
void leaves_step(Leaves *leaves, const struct Sim *sim);
typedef struct {
    const Mat4 *to_screen;
    Vec3 origin;
    float back_s; /* the picture is that much older than the step */
    float share;  /* of them, 0..1: always the same ones; a leaf shrinks before it is left out */
    float her_lower_m; /* the picture has her so far under where the simulation does */
} LeafSight;
/* fills `shown` with those in the air that are in the picture */
void leaves_show(Leaves *leaves, const LeafSight *sight);
/* for a film: a petal between the camera and what it looks at; share: 0 far off .. 1 it fills the
 * picture. To be told at each step. */
void leaves_petal_to_lens(Leaves *leaves, Vec3 eye, Vec3 to, float share);
uint32_t leaves_hash(const Leaves *leaves);
#endif
