/* hero_sit: she sits on her heels, upright, her hands on her thighs and her sword on the ground at
 * her right, and breathes. When a katana comes flying at her face she stops it, without a look,
 * between the index and the middle finger of her right hand: the steel slides through them for a
 * few centimetres, her arm gives, and what is left of the blow trembles away in the blade.
 *
 * In a step: hero_sit_step after the gait's, whose joints it puts elsewhere. It does not walk, get
 * up or sit down; whoever wants that goes over from one posture to the other. */
#ifndef HERO_SIT_H
#define HERO_SIT_H
#include <stdbool.h>
#include <stdint.h>

#include "glide.h"
#include "skeleton.h"
#include "thrown_katana.h"

typedef struct {   /* a hand, for the picture; the skeleton ends in a line from the wrist */
    BodyAxes axes; /* fwd along the fingers, up out of the palm (hero_hand.h) */
    float two;     /* 0 all of it at rest .. 1 index and middle finger out, the others shut */
    float nips;    /* and those two: 0 apart .. 1 on a blade between them */
    float cups;    /* 0 flat .. 1 as one holds water or a fish */
    float grips;   /* 1: it is on the hilt instead, wherever that is */
} SitHand;

typedef struct {
    bool sits;
    Vec3 at; /* on what she sits, under her hips */
    float heading_rad;
    float time_s;
    float eyes_open, eyes_to, eyes_s; /* on their way to eyes_to, which takes a lid eyes_s */
    Glide look; /* how far her head is turned, rad, to the left; its speeds are per second */
    float look_to, look_left_s;
    Glide bow; /* and how far bowed */
    float bow_to, bow_left_s;
    KatanaPose laid; /* her own sword in its sheath */
    /* the katana that is thrown at her */
    Vec3 to_thrower; /* unit, level: from there it comes */
    float reach_s;   /* since her hand set out; below 0: it lies on her thigh */
    float held_s;    /* since the point came between her fingers; below 0: it has not */
    float hit_mps;   /* how fast it was then */
    Vec3 off;        /* how it lay between them then, against how it should; dies away */
    Vec3 off_turn;
    SitHand hand[SIDE_COUNT], hand_prev[SIDE_COUNT];
    float hands_left; /* she gets up: so much they still are as she had them, 1 .. 0 */
    float hat_off, hat_off_prev; /* 0 on her head .. 1 on the floor at her left */
    Vec3 hat, hat_prev;          /* where it is on that way: as the middle of the skull under it */
    Vec3 hat_up, hat_up_prev;    /* off her head: the way its top points */
} HeroSit;

void hero_sit_down(HeroSit *sit, Vec3 at, float heading_rad);
/* A throw that she will catch: it comes level over the ground from the way `from_rad` against
 * the way she faces, and its point arrives between her fingers in flight_s. */
KatanaThrow hero_sit_throw_at(HeroSit *sit, float from_rad, float speed_mps, float flight_s);
void hero_sit_step(HeroSit *sit, Skeleton *body, ThrownKatana *katana, float dt_s);
void hero_sit_eyes(HeroSit *sit, float open, float in_s);
void hero_sit_look(HeroSit *sit, float left_rad, float in_s); /* only her head turns */
void hero_sit_bow(HeroSit *sit, float rad, float in_s);
/* 0..1: how much her hands are those of `hand` */
static inline float hero_sit_hands(const HeroSit *sit) {
    return !sit ? 0 : sit->sits ? 1 : sit->hands_left;
}
SitHand hero_sit_hand_at(const HeroSit *sit, int32_t side, float alpha);
uint32_t hero_sit_hash(const HeroSit *sit);
#endif
