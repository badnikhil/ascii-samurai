/* boat_aboard: she and the boat. She wades to its side or its bow, steps over the rim, goes to the
 * stern and takes the oar: there she stands beside its handle, turned across the boat, and rows with
 * her whole body, forward on one foot and back on the other. The way out is the same kind of way,
 * to where it is shallow. No recording of a rower was to be had: the postures are by hand. */
#ifndef BOAT_ABOARD_H
#define BOAT_ABOARD_H
#include "boat.h"
#include "hero_gait.h"
#include "world.h"

typedef enum { ABOARD_NOT, ABOARD_GOES, ABOARD_GETS_IN, ABOARD_ROWS, ABOARD_GETS_OUT } AboardState;

typedef struct {
    AboardState state;
    float side;   /* of the handle on which she stands: 1 left, -1 right */
    Vec2 ashore;  /* where she gets in or out, in the world */
    float time_s; /* in this state */
    float grips;  /* 0..1: her hands are on the oar */
    float looks_rad; /* her head, from the bow */
} Aboard;

typedef struct { /* where she is on her way */
    Vec3 feet;  /* what carries her, in the world */
    Vec2 hips;  /* over the ground */
    Vec3 sole[SIDE_COUNT];
    float faces_rad;
    float on_boat; /* 0..1 of her weight */
} AboardPlace;

/* Is she near enough, and is there a place to get in? Then she sets out for it. */
bool aboard_begin(Aboard *aboard, const Boat *boat, const Terrain *terrain, const Entity *her);
/* Where it is shallow enough and the boat nearly stands she gets out; else nothing happens. */
bool aboard_leave(Aboard *aboard, const Boat *boat, const Terrain *terrain);
void aboard_step(Aboard *aboard, const Boat *boat, float dt_s);
AboardPlace aboard_place(const Aboard *aboard, const Boat *boat, const Terrain *terrain);
/* all her joints, after her gait's own step */
void aboard_pose(const Aboard *aboard, const Boat *boat, const AboardPlace *place, HeroGait *gait);
/* She cannot walk through the hull. */
void aboard_keep_out(const Boat *boat, Entity *walker);
static inline bool aboard_carries(const Aboard *aboard) {
    return aboard->state >= ABOARD_GETS_IN;
}
#define ABOARD_ASIDE_RAD 0.24f /* the handle swings about so much on the far side of the middle */
#endif
