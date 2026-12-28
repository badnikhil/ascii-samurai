/* boat: a flat-bottomed river boat of cedar boards, 4.2 m long, and the one long oar (a "ro") that
 * lies over its stern. What carries it is the water it pushes aside, asked for at 60 places of its
 * bottom, so it sits deeper with her in it, tilts to where she stands and rocks until its waves have
 * taken the rest. The same places feel the ground: where it is too shallow, they lie on it.
 *
 * The oar is no motor either: its blade is a foil that she swings across behind the stern. What the
 * water does to the blade is what moves the boat.
 *
 * On the boat a place is ahead, left and up from the middle of its bottom, metres. */
#ifndef BOAT_H
#define BOAT_H
#include <stdbool.h>
#include <stdint.h>

#include "skeleton.h"
#include "terrain.h"
#include "vec.h"

#define BOAT_KG 170.0f /* from memory: cedar boards 25 mm thick */
#define BOAT_DECK_M 0.16f /* the boards she stands on, over the bottom */
#define BOAT_DRIPS 32
#define BOAT_RIBS 6

typedef struct { /* the hull there: half its breadth and the height, at the bottom and at the rim */
    float x, low_half, low_z, rim_half, rim_z;
} BoatRib;
extern const BoatRib BOAT_RIB[BOAT_RIBS]; /* from stern to bow */

typedef struct {
    Vec3 at; /* the middle of its bottom, in the world */
    float heading_rad, pitch_rad, roll_rad; /* above 0: the bow is up; the left side is up */
} BoatPose;

typedef struct {
    float sweep_rad; /* the handle to the left of the middle, the blade to the right */
    float dip_rad;   /* so far the blade points down */
} OarPose;

typedef struct { /* a drop that falls from the blade */
    Vec3 from;
    float age_s, lands_s;
} BoatDrip;

typedef struct { /* what her keys ask for */
    float ahead; /* -1..1; below 0 she backs water */
    float left;  /* -1..1 */
    bool hard;
} BoatWish;

typedef struct { /* what acts on it in a step */
    const Terrain *terrain;
    float level_m; /* of the water */
    Vec2 wind_mps;
    float load_kg; /* she, as far as her feet are on it, */
    Vec3 load_at;  /* and there, on the boat */
    bool is_rowed; /* she has the oar, */
    float shove_n;   /* ahead, of her foot as she gets in */
    float aside_rad; /* and swings it about this sweep, for she stands beside the handle */
} BoatAround;

typedef struct {
    bool is_there;
    BoatPose pose, prev;
    Vec2 mps; /* over the ground */
    float rises_mps, turns_radps, pitches_radps, rolls_radps;
    float level_m;
    float aground; /* 0..1: so much of its weight lies on the ground */
    /* the oar */
    OarPose oar, oar_prev;
    float dip_radps, aside_rad;
    BoatWish wish;
    float stroke;    /* 0..1 of one to and fro */
    float works;     /* 0 it rests .. 1 full strokes, eased */
    float rests_s;   /* since the keys were let go */
    float keeps_rad; /* the course she holds without a key */
    float in_water;  /* 0..1 of the blade, eased */
    float push_n;    /* ahead, of the oar in this step */
    bool is_wet;     /* the blade is in the water */
    float out_s;     /* since it came out */
    int32_t strokes; /* half strokes so far: the blade turns about */
    BoatDrip drips[BOAT_DRIPS];
    int32_t dripped; /* so many so far */
} Boat;

/* It lies there at rest, floating or aground. */
void boat_lay(Boat *boat, const Terrain *terrain, Vec2 at, float heading_rad, float level_m);
void boat_step(Boat *boat, const BoatAround *around, float dt_s);
BoatPose boat_pose_at(const Boat *boat, float alpha); /* between the last two steps */
OarPose boat_oar_at(const Boat *boat, float alpha);
Vec3 boat_point(const BoatPose *pose, Vec3 on_boat); /* in the world */
Vec2 boat_local(const BoatPose *pose, Vec2 at);      /* ahead and left on the boat */
/* over the boards she can stand on */
bool boat_has_deck(Vec2 local);
/* the hull at some place along it */
BoatRib boat_rib_at(float x);

/* the oar, on the boat */
#define OAR_LOOM_M 1.22f  /* from the peg to the end of the handle */
#define OAR_BLADE_M 2.35f /* from the peg to the end of the blade */
#define OAR_BEND_RAD 0.23f /* a ro is made of two pieces that meet at an angle */
Vec3 boat_oar_point(const OarPose *oar, float along_m); /* above 0: the handle */
static inline float boat_speed_mps(const Boat *boat) {
    return vec2_len(boat->mps);
}
uint32_t boat_hash(uint32_t hash, const Boat *boat); /* unchanged without a boat */
#endif
