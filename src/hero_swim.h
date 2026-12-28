/* hero_swim: she in deep water. Where it reaches her breast her feet leave the ground: from then on
 * the water carries her (what she weighs against what she pushes aside), its current takes her
 * along, and she gets on by strokes, a pull of the arms and a kick of the legs with a glide after
 * them. Without a key she treads water. Falling water presses her under, and she comes up again;
 * nothing worse ever happens to her. In shallower water hero.c moves her, slower with the depth.
 *
 * What the water does in answer is left in `marks`, for the picture and for whoever makes sounds.
 * Of the posture nothing is here: hero_swim_pose.h. */
#ifndef HERO_SWIM_H
#define HERO_SWIM_H
#include "hero.h"
#include "hero_cloth.h"
#include "input.h"
#include "world.h"

#define SWIM_MARKS 32 /* the hooves of a gallop too */
#define SWIM_MARK_LASTS_S 2.6f
/* So deep her feet are when she hangs upright: the water is at her shoulders. */
#define SWIM_DRAFT_M 1.32f
#define SWIM_DRIES_S 90.0f /* so long her clothes stay dark */

typedef struct { /* the water round her in this step */
    float level_m; /* its surface; -INFINITY: there is none */
    float bed_m;   /* the ground under her */
    Vec2 flow_mps;
    float load_n; /* what falls on her */
} HeroWater;

typedef enum {
    SWIM_STEP,   /* a foot comes down in shallow water */
    SWIM_PLUNGE, /* she falls or is put into it */
    SWIM_PULL,   /* of the arms */
    SWIM_KICK,   /* of the legs, close under the surface */
    SWIM_OUT,    /* she stands up, and the water pours out of her clothes */
    SWIM_THING,  /* something falls in (sim_splash.h), or lands in a puddle */
    SWIM_HISS    /* a flame goes out in water: steam */
} SwimMarkKind;

/* Where the water was struck. Whoever makes sounds of them keeps the count `marked` that he saw
 * last: when it has grown, the newest are new. */
typedef struct {
    SwimMarkKind kind;
    Vec3 at; /* on the surface; it drifts with the current */
    Vec2 flow_mps;
    float hard;  /* 0..1; of a THING up to SPLASH_HARDEST */
    float age_s; /* SWIM_MARK_LASTS_S and more: it is gone */
    Vec2 half_m; /* THING: half of the line on which it lies in the water; that flies off to both
                    sides of it */
} SwimMark;

typedef struct {
    HeroWater water;
    bool floats;   /* her feet are off the ground, and the water has her */
    float share;   /* 0: her posture is that of the gait .. 1: that of a swimmer */
    float lies;    /* 0: upright, treading water .. 1: along the surface */
    float stroke;  /* 0..1 of a stroke, or of a round of her legs when she treads */
    float held;    /* 0..1: how hard she swims */
    float wet_m;   /* so high up from her soles she is wet */
    float dry_s;   /* for so long she has been out of it */
    int32_t marked; /* so many marks so far: mark n is in marks[n % SWIM_MARKS] */
    SwimMark marks[SWIM_MARKS];
} HeroSwim;

static inline bool hero_swim_has_water(const HeroSwim *swim) {
    return swim->water.level_m > -INFINITY;
}
/* how deep it is where she is, 0 without any */
static inline float hero_swim_depth_m(const HeroSwim *swim) {
    return fmaxf(swim->water.level_m - swim->water.bed_m, 0);
}
/* so much higher than a swimmer at rest she is just now, metres; below 0: pressed under */
static inline float hero_swim_bob_m(const HeroSwim *swim, float feet_m) {
    return feet_m - fmaxf(swim->water.level_m - SWIM_DRAFT_M, swim->water.bed_m);
}

/* 0 dry .. 1 as she comes out of the water */
static inline float hero_swim_wetness(const HeroSwim *swim) {
    return swim->wet_m > 0 ? fmaxf(1 - swim->dry_s / SWIM_DRIES_S, 0) : 0;
}

/* The water line on her clothes, from her soles: cloth sucks it a hand higher in the first seconds,
 * then it sinks as she dries from the top. */
static inline float hero_swim_wet_up_to_m(const HeroSwim *swim) {
    const float sucked_m = 0.12f * fminf(swim->dry_s / 6, 1);
    return (swim->wet_m + sucked_m) * fminf(1.25f * hero_swim_wetness(swim), 1);
}

/* put somewhere at once, dry */
void hero_swim_reset(HeroSwim *swim);
/* What her hands are free for: a swimmer neither cuts nor throws, and puts her sword away. */
Input hero_swim_input(const HeroSwim *swim, const Input *in, bool sword_is_out);
/* At the start of a step: is she carried by the water? */
bool hero_swim_begin(HeroSwim *swim, const HeroWater *water, const Entity *body);
/* How far below the ground she may go (Entity.sunk_m) where the bed of the water is lower than the
 * ground: all the way while she swims there, and back up onto the ground when she stands. */
float hero_swim_sinks_m(const HeroSwim *swim, float ground_m, float sunk_m, float dt_s);
/* Then this instead of hero_step_control: the forces of the step become her velocity. */
void hero_swim_control(HeroSwim *swim, Hero *hero, Entity *body, const Input *in,
                       const Terrain *terrain, float dt_s);
/* at the end of a step, on land too: the posture's share, how wet she is, the marks grow older */
void hero_swim_end(HeroSwim *swim, const Entity *body, float dt_s);
/* what the water does to her clothes and hair, before hero_cloth_step */
void hero_swim_float_cloth(const HeroSwim *swim, HeroCloth *outfit, const Skeleton *body,
                           float dt_s);
void hero_swim_mark(HeroSwim *swim, SwimMarkKind kind, Vec2 at, float hard);
/* 0 as long as she has never been in deep or shallow water */
uint32_t hero_swim_hash(const HeroSwim *swim);
#endif
