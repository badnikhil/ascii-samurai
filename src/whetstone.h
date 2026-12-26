/* whetstone: she kneels at the water and sharpens her sword by hand. One after the other she sets
 * the stone on its stand, wets it, draws the blade and lays it on; then every stroke is the
 * player's: away and back along the stone, the blade at a small angle to it, and turned over from
 * time to time, for each side has to be ground.
 *
 * What a stroke does is worked out where steel rubs on stone: only a wet stone cuts, only an edge
 * that lies at the right angle is ground, and only a stroke that flows; too steep, too fast or dry
 * it scratches and takes the edge off again. Nothing goes on by itself.
 *
 * Here is what happens; how she looks doing it is in whet_pose.h. */
#ifndef WHETSTONE_H
#define WHETSTONE_H
#include <stdbool.h>
#include <stdint.h>

#include "blade_edge.h"
#include "input.h"
#include "skeleton.h"
#include "vec.h"

typedef enum {
    WHET_NOT, /* she is on her feet and does something else */
    WHET_KNEELS,
    WHET_RESTS,   /* her hands on her thighs */
    WHET_SETS,    /* the stone on its stand */
    WHET_WETS,    /* a ladle of water over it */
    WHET_DRAWS,   /* her sword, and lays it on */
    WHET_GRINDS,  /* the blade is on the stone, moving or not */
    WHET_TURNS,   /* it over */
    WHET_LOOKS,   /* along the steel, held up to the light */
    WHET_SHEATHES,
    WHET_PACKS,   /* the stone away */
    WHET_RISES
} WhetDoing;

/* (forward, left, up) from the ground between her feet, metres */
#define WHET_STAND_AT_M ((Vec3){ 0.570f, -0.120f, 0 })
#define WHET_STAND_HALF_M ((Vec3){ 0.135f, 0.062f, 0.182f })
#define WHET_STONE_HALF_M ((Vec3){ 0.108f, 0.038f, 0.026f })
#define WHET_STONE_TOP_M 0.416f
#define WHET_WATER_AHEAD_M 0.74f /* the shore, so far before her: her ladle reaches in behind it */

#define WHET_GOOD_RAD 0.26f /* 15 degrees between blade and stone */

#define WHET_DROPS 24
typedef struct { /* metres, in the world */
    Vec3 at, mps;
    float age_s; /* below 0: there is none */
    float milky; /* 0 water .. 1 slurry */
} WhetDrop;

typedef struct { /* what a drop met in this step, for the ears */
    int32_t on_water, on_ground;
    Vec3 at;
} WhetLanded;

typedef struct {
    WhetDoing doing;
    float doing_s;
    Vec3 at; /* the ground between her feet */
    float heading_rad;
    float water_m; /* its level over that ground */
    bool has_stone, has_blade, wants_up;
    WhetDoing wish; /* as soon as her hand is still; WHET_NOT: nothing */
    float wet, slurry; /* of the stone, 0..1 */
    /* the blade on the stone */
    int32_t side;    /* that lies on it */
    float along;     /* -1 drawn back, her hand at her hip .. 1 pushed away */
    float along_per_s;
    float tilt_rad;  /* between blade and stone */
    float drift;     /* the hand is never quite steady: rad/s, another one in each stroke */
    float flow;      /* 0 it has just begun to move .. 1 the stroke runs */
    bool is_torn;    /* it has scratched, and is good for nothing up to its end */
    float roll_rad, pitch_rad; /* of the blade she looks along */
    float stroke_from; /* where this stroke began */
    int32_t strokes;   /* whole ones */
    /* of this step, for the ears */
    float rubs_mps;  /* steel on stone */
    float scratches; /* 0 it sings evenly .. 1 it scrapes */
    bool pours;
    WhetLanded landed;
    float drips_in_s;
    WhetDrop drop[WHET_DROPS];
    int32_t dropped;
    uint32_t seed;
} Whetstone;

static inline bool whetstone_runs(const Whetstone *whet) {
    return whet->doing != WHET_NOT;
}
/* she kneels down there, facing the water, from now on */
void whetstone_begin(Whetstone *whet, Vec3 at, float heading_rad, float water_m, uint32_t seed);
/* One step. E: down, then the stone, then water over it; push away and pull back; left
 * and right: the angle; J: the other side; Space held: she looks at it; X: up again. */
void whetstone_step(Whetstone *whet, const Input *in, BladeEdge *edge, float dt_s);
float whetstone_lasts_s(WhetDoing doing); /* INFINITY: until a key ends it */
/* a place against her seat, in the world */
Vec3 whetstone_place(const Whetstone *whet, Vec3 at);
uint32_t whetstone_hash(const Whetstone *whet);
#endif
