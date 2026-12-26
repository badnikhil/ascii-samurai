/* hero_kneel: she kneels at the edge of still water, the right knee down and the left hand on the
 * left one, and reaches into it with her right hand. Where that hand goes and how fast is asked of
 * her in every step; her back bends as far as her arm needs it. What the fish make of it is in
 * koi_catch.h.
 *
 * All of the posture is in this file: whoever has a recorded one replaces hero_kneel_pose. In a
 * step it comes after the gait's, whose joints it puts elsewhere, and before the sword's. */
#ifndef HERO_KNEEL_H
#define HERO_KNEEL_H
#include <stdbool.h>
#include <stdint.h>

#include "hero_gait.h"
#include "hero_sit.h"

#define KNEEL_TO_WATER_M 0.33f /* from the place she kneels at to the edge */

typedef enum {
    KNEEL_NOT,   /* the rest means nothing then */
    KNEEL_GOES,  /* the last steps to the place, on her feet */
    KNEEL_DOWN,  /* on her way down, or there */
    KNEEL_RISES
} KneelState;

typedef struct {
    KneelState state;
    Vec2 spot;       /* between her feet */
    float faces_rad; /* over the water */
    float goes_s;
    float floor_m, surface_m; /* what she kneels on, the water */
    float down;               /* 0 on her feet .. 1 on her knee: a share of the time it takes */
    float out;                /* 0 her right hand is on her thigh .. 1 out over the water */
    float lean_rad, lean_radps;
    float time_s;
    Vec3 hand, hand_mps; /* the middle of her right palm from the spot: ahead, left, up */
    float turned;        /* that palm: 0 looks to the left .. 1 up */
    float cupped;        /* its fingers */
    float closes_s;      /* since it began to close; below 0: it does not */
    float both;          /* so far her left hand has come to help it carry */
    Vec3 stood[SIDE_COUNT];   /* the soles of her feet as she stands, and which way they point */
    float stood_rad[SIDE_COUNT];
    Vec3 palm[SIDE_COUNT], palm_prev[SIDE_COUNT]; /* in the world, as they really are */
} HeroKneel;

typedef struct { /* in a step */
    Vec2 way;    /* over the ground, length 0..1: how fast */
    bool quick;  /* not with care */
    bool sinks;  /* the hand goes down; let go of, it closes and comes up */
    bool holds;  /* there is a fish in it */
} KneelWish;

void hero_kneel_begin(HeroKneel *kneel, Vec2 spot, float faces_rad, float surface_m);
void hero_kneel_rise(HeroKneel *kneel);
/* moves the hand; not while she goes there */
void hero_kneel_step(HeroKneel *kneel, const KneelWish *wish, float dt_s);
/* the joints; `hands` gets how she holds her hands, for the picture */
void hero_kneel_pose(HeroKneel *kneel, HeroGait *gait, HeroSit *hands, float dt_s);
/* in this step the hand has closed */
bool hero_kneel_closed(const HeroKneel *kneel, float dt_s);
static inline Vec3 hero_kneel_palm_mps(const HeroKneel *kneel, float dt_s) {
    return vec3_scale(vec3_sub(kneel->palm[SIDE_RIGHT], kneel->palm_prev[SIDE_RIGHT]), 1 / dt_s);
}
uint32_t hero_kneel_hash(const HeroKneel *kneel);
#endif
