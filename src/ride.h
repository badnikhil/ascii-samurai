/* ride: she and the horse. She walks to its left side, or to its right one when something stands
 * there, takes its mane and the saddle, puts the foot that is nearer to its head into the stirrup
 * and swings up; the way down is the same one backwards. In the saddle the
 * keys are what a rider does: a way to go, one pace more, one less. Her seat gives with the back
 * under her: she rises and sits in a trot, goes with a canter and stands in the stirrups at a
 * gallop. No recording of a rider was to be had: the postures are by hand. */
#ifndef RIDE_H
#define RIDE_H
#include "hero_gait.h"
#include "horse.h"
#include "input.h"

typedef enum { RIDE_NOT, RIDE_GOES, RIDE_MOUNTS, RIDE_SITS, RIDE_DISMOUNTS } RideState;

typedef struct {
    RideState state;
    bool from_right; /* she gets up, or down, on the right side of the horse */
    float goes_s;   /* on her way to its side */
    Vec2 was_m;     /* there she was when she last got on, on that way, */
    float stays_s;  /* and so long ago that is */
    bool tried_both; /* sides, from where the horse stands now */
    float climbs_s; /* of the way up: 0 on the ground .. RIDE_UP_S in the saddle */
    Skeleton stood; /* as she set out from the ground */
    float back_s;   /* so long the keys have pointed back */
    bool gets_down; /* as soon as it stands */
    /* in the saddle, eased */
    HorseEase lean, rises_m, back_m, aside_rad;
    bool cuts; /* set from outside: then she turns to the side of her sword arm */
    /* The same for her bow: 0..1 how far she has turned to shoot, and the way of the arrow. While
     * she shoots her keys are for the aim, and the horse holds its line. */
    float shoots, shoots_rad;
    bool aims;
    int32_t whistles; /* so many so far */
} Ride;

#define RIDE_UP_S 3.0f

/* Is it near enough and willing? Then she sets out. */
bool ride_begin(Ride *ride, Horse *horse, const Entity *her);
/* What her keys do to the horse. Returns what is left of them for her. */
Input ride_steer(Ride *ride, Horse *horse, const Input *in, float dt_s);
/* 1: she gets up on its left side, -1: on its right one */
static inline float ride_side(const Ride *ride) {
    return ride->from_right ? -1.0f : 1.0f;
}
/* where she stands to mount and lands: the ground beside its shoulder */
Vec2 ride_beside(const Ride *ride, const Horse *horse);
float ride_faces_rad(const Ride *ride, const Horse *horse); /* and which way she looks there */
/* The time goes on. False in the step in which she stands on the ground again. */
bool ride_step(Ride *ride, Horse *horse, const Skeleton *body, float dt_s);
/* All her joints, after her gait's own step; stance: what her sword asks of her trunk. */
void ride_pose(Ride *ride, const Horse *horse, const HeroStance *stance, HeroGait *gait,
               float dt_s);
/* 0..1: how far her left hand has the reins or the mane */
float ride_holds(const Ride *ride);
static inline bool ride_carries(const Ride *ride) {
    return ride->state >= RIDE_MOUNTS;
}
/* she sits, and wants to stay: her hands are free for a bow */
static inline bool ride_can_shoot(const Ride *ride) {
    return ride->state == RIDE_SITS && !ride->gets_down;
}
uint32_t ride_hash(uint32_t hash, const Ride *ride); /* unchanged on foot */
#endif
