/* koi: the coloured carp of one pond. They cruise in a loose group, a few beats of the tail and
 * then a glide, gather where somebody stands still at the edge, dart away from a stone that falls
 * in and from running feet, sink and hardly move in the cold and at night. Without a pond there
 * are none and nothing is worked out. They read the world and change nothing in it. */
#ifndef KOI_H
#define KOI_H
#include <stdbool.h>
#include <stdint.h>

#include "bodies.h"
#include "rng.h"
#include "sky_light.h"
#include "vec.h"

#define KOI_MAX 9
#define KOI_RINGS 16
#define KOI_RING_LASTS_S 3.0f
#define KOI_RING_MPS 0.23f /* the slowest wave on water: (4 g tension / density) ^ 1/4 */
#define KOI_ROCKS 4

typedef struct {
    Vec2 middle_m, half_m; /* half its size; half_m.x is 0 where there is no pond */
    float surface_m;       /* height of the water */
    float deep_m;          /* in the middle */
    Vec3 rocks[KOI_ROCKS]; /* that stand in it: x, y, radius; 0 for none */
} KoiPond;

typedef struct {
    Vec2 at_m;     /* the middle of the body */
    float under_m; /* so far below the surface */
    float heading_rad;
    float bend_rad;   /* from tail to nose, positive to the left: a turn goes through the body */
    float beat_rad;   /* where in its beat the tail is; not wrapped between two steps */
    float beat_share; /* 0 a glide .. 1 full beats .. more in a dash */
} KoiPose;

typedef struct {
    KoiPose now, prev; /* prev: one step ago, for the picture between two steps */
    float length_m;
    uint32_t looks; /* what its colours and patches are taken from */
    float speed_mps, turn_radps;
    float wander_rad; /* where it would go by itself, against the round of the others */
    float stroke_s;   /* above 0: beats for so long; below: glides */
    float fright_s;   /* so long it still flees */
    float shy_s;      /* and so long it stays deep and away from the edge */
    Vec2 flees;       /* unit */
} KoiFish;

typedef struct { /* on the water, where a mouth or a stone touched it */
    Vec2 at_m;
    float age_s;    /* KOI_RING_LASTS_S or more: gone */
    float strength; /* 1: a mouth */
} KoiRing;

typedef struct {
    KoiPond pond;
    int32_t count;
    KoiFish fish[KOI_MAX];
    KoiRing rings[KOI_RINGS];
    uint32_t rung;    /* rings since the start; ring n is rings[n % KOI_RINGS] */
    float watched_s;  /* so long somebody has stood still at the edge */
    float liveliness; /* 0 asleep .. 1 a warm day */
    uint32_t held; /* a bit for each that somebody else moves (koi_catch.h) */
    Rng rng;
} Koi;

typedef struct { /* what they notice, borrowed for a step */
    bool has_her;
    Vec2 her_m, her_mps;
    const SkyLight *sky;
    const Bodies *bodies; /* its impacts of this step */
    float water_c;
    float rain_mm_h;
    bool has_lure; /* she kneels: the longer she is still, the nearer they come to this place */
    Vec2 lure_m;
} KoiAround;

void koi_init(Koi *koi, uint32_t seed);
/* a pond with 5 to KOI_MAX of them, as the seed has it */
void koi_live_in(Koi *koi, KoiPond pond);
void koi_add_ring(Koi *koi, Vec2 at_m, float strength);
void koi_step(Koi *koi, const KoiAround *around, float dt_s);
/* One that flees already is not startled again. */
void koi_frighten(Koi *koi, int32_t which, Vec2 from_m);
void koi_add_ring(Koi *koi, Vec2 at_m, float strength);
uint32_t koi_hash(const Koi *koi);

/* 0 in the middle, 1 on the shore: the outline of pond_at in assets/look/common.glsl */
float koi_shore(const KoiPond *pond, Vec2 at_m);
/* true for a thing this low over the pond: it has sunk, which the ground under it does not know */
bool koi_covers(const KoiPond *pond, Vec3 at_m);
/* how lively carp are in water of so many degrees by the light of `sky`, 0..1 */
float koi_liveliness(float water_c, const SkyLight *sky);
KoiPose koi_pose_at(const KoiFish *fish, float alpha); /* between prev (0) and now (1) */
#endif
