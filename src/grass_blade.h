/* grass_blade: the single blades of a tuft. Nothing is stored per blade: where it stands and how it
 * differs from its neighbours is a hash of the ground cell and the blade's number, so a blade is
 * the same one from frame to frame, wherever the camera is. Its length and sway come from the
 * tuft. Inline, because both views ask per blade. */
#ifndef GRASS_BLADE_H
#define GRASS_BLADE_H
#include <stdint.h>

#include "grass.h"
#include "hash.h"
#include "vec.h"

#define GRASS_CELL_BLADES 6 /* under full cover: each stands for the shoots around it */
#define GRASS_BLADE_SALT 0x67726173u
#define GRASS_BLADE_SHORTEST 0.6f /* of the tuft's length */
#define GRASS_BLADE_LONGEST 1.1f
#define GRASS_BLADE_FAN_RAD 0.20f   /* lean outwards of a blade at the edge of its cell */
#define GRASS_BLADE_STRAY_RAD 0.30f /* and in any direction */
#define GRASS_BLADE_MAX_LAG_S 0.12f /* behind the tuft's sway: a tuft is no rigid brush */

typedef struct {
    Vec2 foot_m;
    float length_m;
    Vec2 rest_lean_rad; /* its own droop, added to the tuft's sway */
    float width;        /* 0 a hair, 1 the broadest leaf */
    float tone;         /* 0 dark, 1 bright */
    float lag_s;        /* the phase of its sway */
} GrassBlade;

typedef struct { /* from the foot to the tip, metres */
    float east, north, up;
} GrassTip;

/* 8 bits of a hash, 0..1 */
static inline float grass_byte(uint32_t bits, int32_t nth) {
    return (float)(int32_t)(bits >> (8 * nth) & 0xff) * (1.0f / 255.0f);
}

/* blade `nth` of a tuft whose shoots are length_m long */
static inline GrassBlade grass_blade(uint32_t seed, GroundCell cell, int32_t nth, float length_m) {
    const uint32_t place = hash2_u32(cell.ix, cell.iy, seed + GRASS_BLADE_SALT + (uint32_t)nth);
    const uint32_t looks = hash_u32(place ^ GRASS_BLADE_SALT);
    const float east = grass_byte(place, 0), north = grass_byte(place, 1);
    const float stray_east = grass_byte(place, 2) - 0.5f, stray_north = grass_byte(place, 3) - 0.5f;
    return (GrassBlade){
        .foot_m = { ((float)cell.ix + east) * GROUND_CELL_M,
                    ((float)cell.iy + north) * GROUND_CELL_M },
        .length_m =
            length_m * lerpf(GRASS_BLADE_SHORTEST, GRASS_BLADE_LONGEST, grass_byte(looks, 0)),
        .rest_lean_rad = { (east - 0.5f) * 2 * GRASS_BLADE_FAN_RAD +
                               stray_east * 2 * GRASS_BLADE_STRAY_RAD,
                           (north - 0.5f) * 2 * GRASS_BLADE_FAN_RAD +
                               stray_north * 2 * GRASS_BLADE_STRAY_RAD },
        .width = grass_byte(looks, 1),
        .tone = grass_byte(looks, 2),
        .lag_s = grass_byte(looks, 3) * GRASS_BLADE_MAX_LAG_S,
    };
}

/* Where the tip is, before_s seconds before the state of the sway. The step moves a tuft by its
 * new rate, so going back by the rate is exactly the line between two steps.
 * sin(a) / a and cos(a) are series in a^2 (no root, no libm): within 1e-3 up to 1.6 rad. */
static inline GrassTip grass_blade_tip(const GrassBlade *blade, GrassSway sway, float before_s) {
    const float back_s = before_s + blade->lag_s;
    const float x = blade->rest_lean_rad.x + sway.lean_rad.x - sway.rate_rad_s.x * back_s;
    const float y = blade->rest_lean_rad.y + sway.lean_rad.y - sway.rate_rad_s.y * back_s;
    const float limit_sq = GRASS_MAX_LEAN_RAD * GRASS_MAX_LEAN_RAD, lean_sq = x * x + y * y;
    const float fit = lean_sq > limit_sq ? limit_sq / lean_sq : 1.0f;
    const float q = lean_sq * fit * fit;
    const float across = blade->length_m * fit * (1 - q / 6 * (1 - q / 20 * (1 - q / 42)));
    const float up = blade->length_m * (1 - q / 2 * (1 - q / 12 * (1 - q / 30 * (1 - q / 56))));
    return (GrassTip){ x * across, y * across, up };
}
#endif
