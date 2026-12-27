/* ride: she and the horse. She walks to its left side, takes its mane and the saddle, puts her left
 * foot into the stirrup and swings up; the way down is the same one backwards. In the saddle the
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
    float goes_s;   /* on her way to its side */
    float climbs_s; /* of the way up: 0 on the ground .. RIDE_UP_S in the saddle */
    Skeleton stood; /* as she set out from the ground */
    float back_s;   /* so long the keys have pointed back */
    bool gets_down; /* as soon as it stands */
    /* in the saddle, eased */
    HorseEase lean, rises_m, back_m, aside_rad;
    bool cuts; /* set from outside: then she turns to the side of her sword arm */
    float mounted; /* 0..1: how much of her posture is the saddle's; for the clothes */
    int32_t whistles; /* so many so far */
} Ride;

#define RIDE_UP_S 3.0f

/* Is it near enough and willing? Then she sets out. */
bool ride_begin(Ride *ride, Horse *horse, const Entity *her);
/* What her keys do to the horse. Returns what is left of them for her. */
Input ride_steer(Ride *ride, Horse *horse, const Input *in, float dt_s);
/* where she stands to mount and lands: the ground beside its left shoulder */
Vec2 ride_beside(const Horse *horse);
float ride_faces_rad(const Horse *horse); /* and which way she looks there */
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
uint32_t ride_hash(uint32_t hash, const Ride *ride); /* unchanged on foot */
#endif
