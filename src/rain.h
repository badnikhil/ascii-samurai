/* rain: the drops that fall round her. Real rain has thousands of drops in a cubic metre, most of
 * them too small to see; here one for every RAIN_THINNED of those over RAIN_LEAST_MM falls, in a
 * box that goes with her. Sizes come from the rain rate, the speed of the fall from the size, the
 * slant from the wind at the height where a drop is, and a drop needs a while to follow a gust. The
 * rain is thicker in curtains that drift with the wind.
 *
 * A drop lands on the ground, on the sea, on the solid things (colliders) and on covers: roofs and
 * crowns, which keep it off what is below them. Whoever builds one adds it with rain_add_cover.
 * What a roof catches drips from its lower edge.
 *
 * The box is smaller than a picture from far away. The drops leave it on one side and come in on
 * the other, so a view shows them again beside it, shifted by whole boxes, down to
 * rain_over_floor_m.
 *
 * For readers: rain_rate_at (how hard it rains on a spot, 0 under a roof), and `landings`: the last
 * drops that came down, with where, when, how big and on what. */
#ifndef RAIN_H
#define RAIN_H
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "atmosphere.h"
#include "colliders.h"
#include "rng.h"
#include "terrain.h"
#include "wind.h"

#define RAIN_CELLS 128 /* of the box, a side; a power of two */
#define RAIN_CELL_M 0.16f
#define RAIN_BOX_M (RAIN_CELLS * RAIN_CELL_M)
#define RAIN_HIGH_M 9.0f /* the box over the ground at her feet */
#define RAIN_DROPS_MAX 8192
#define RAIN_LANDINGS 4096 /* a power of two: a second of a downpour */
#define RAIN_COVERS_MAX 32
#define RAIN_LEAST_MM 0.5f /* nobody sees a smaller one fall */
#define RAIN_MOST_MM 6.0f  /* larger ones break up */
/* By eye. From 4 to 20 mm/h the drops bring down what the rate says to a few percent. Below that
 * the ones too small to see are missing (a sixth of 0.05 mm/h); above, the drops grow but there are
 * no more of them: half of 100 mm/h. rain_rate_at always has all of it. */
#define RAIN_THINNED 520.0f
#define RAIN_FADES_M 1.5f /* below the lid of the box, where a drop comes into the picture */

typedef enum {
    RAIN_ON_GROUND,
    RAIN_ON_SOLID, /* stone, wood */
    RAIN_ON_ROOF,
    RAIN_ON_LEAVES,
    RAIN_ON_WATER,
    RAIN_BY_FOOT /* no drop: her foot came down where water stands */
} RainSurface;

typedef struct { /* a roof's slope or a cushion of leaves: a plate over a rectangle or an ellipse */
    Vec2 at, half_m;
    float top_m,
        thick_m; /* the height in the world of its upper side at `at`; at least 0.16 thick */
    Vec2 rise;   /* of the upper side, metres per metre east and north */
    bool is_round;
    RainSurface surface;
    float held_mm3; /* on a roof or leaves: what has landed and not yet dripped, times 6 / pi */
} RainCover;

typedef struct {
    Vec3 at;
    float diameter_mm;
    uint32_t step; /* RainAround.step in which it came down */
    uint8_t surface;
    uint8_t has_crown; /* it bursts; smaller and slower ones only leave a spot */
} RainLanding;

typedef struct {
    Rng rng;
    uint32_t curtain_seed;
    float rate_mm_h; /* what falls as drops, not as snow, in the open; the mean of the curtains */
    uint32_t step;
    bool is_new; /* the air is filled at once in the next step */

    int32_t count; /* of the drops: each array holds so many */
    float x_m[RAIN_DROPS_MAX], y_m[RAIN_DROPS_MAX], z_m[RAIN_DROPS_MAX];
    float east_mps[RAIN_DROPS_MAX], north_mps[RAIN_DROPS_MAX], fall_mps[RAIN_DROPS_MAX];
    float diameter_mm[RAIN_DROPS_MAX];

    uint32_t landed; /* so many so far: the last one is landings[(landed - 1) % RAIN_LANDINGS] */
    RainLanding landings[RAIN_LANDINGS];

    RainCover covers[RAIN_COVERS_MAX + 1]; /* the last stands for the roofs of a village */
    int32_t cover_count;
    int32_t roofs_open; /* roof_fires_open that the map below was made with */

    /* What a drop meets, by cells of the world: cell (ix, iy) is at ix % RAIN_CELLS + iy %
     * RAIN_CELLS * RAIN_CELLS. It follows from the land, the colliders and the covers. */
    bool has_map;
    uint32_t collider_changes; /* Colliders.changes that it was made from */
    int32_t first_ix, first_iy;
    float base_m;                             /* the ground at her feet */
    float highest_m[RAIN_CELLS * RAIN_CELLS]; /* of the two below */
    float floor_m[RAIN_CELLS * RAIN_CELLS];
    float cover_m[RAIN_CELLS * RAIN_CELLS], cover_under_m[RAIN_CELLS * RAIN_CELLS];
    uint8_t floor_surface[RAIN_CELLS * RAIN_CELLS],
        cover_id[RAIN_CELLS * RAIN_CELLS]; /* into covers */

    Vec2 drift_m; /* how far the curtains have gone */
    Vec2 slant;   /* metres aside for each metre down, of a middling drop near her */
} Rain;

struct RoofFires;
struct Village;

typedef struct {
    const Atmosphere *air;
    const WindField *wind;
    const Terrain *terrain;
    const Colliders *colliders;
    Vec2 centre_m;
    uint32_t step;
    const struct Village *village; /* whose roofs keep it off as far as they are not burnt; */
    const struct RoofFires *roofs; /* NULL: there are none */
} RainAround;

void rain_init(Rain *rain, uint32_t seed); /* dry, no covers */
/* False when there is no room for one more. */
bool rain_add_cover(Rain *rain, const RainCover *cover);
/* the weather has been set: the next step finds the air full of drops, not empty above her */
void rain_settle(Rain *rain);
/* In dry weather it does nothing. */
void rain_step(Rain *rain, const RainAround *around, float dt_s);
/* a splash that is no drop's, now; it counts among the landings */
void rain_splash(Rain *rain, Vec3 at);
uint32_t rain_hash(const Rain *rain);

/* mm/h that reach the ground there, slanting in below roofs as the wind makes it; 0 farther from
 * her than the box */
float rain_rate_at(const Rain *rain, Vec2 at_m);

/* for the pictures: how far a drop has yet to fall */
float rain_over_floor_m(const Rain *rain, int32_t drop);
/* when a picture shows so much more than the box that only a share of the drops is drawn: always
 * the same ones, as a drop keeps its size */
static inline bool rain_drop_is_kept(const Rain *rain, int32_t drop, float share) {
    const float key = rain->diameter_mm[drop] * 977.3f;
    return key - floorf(key) < share;
}

/* the physics, by the rain rate or the diameter */
float rain_fall_mps(float diameter_mm);
float rain_slope_per_mm(float rate_mm_h);               /* the L of exp(-L D) */
float rain_drops_per_m3(float rate_mm_h);               /* those over RAIN_LEAST_MM */
bool rain_has_crown(float diameter_mm, float fall_mps); /* on a wet surface */
#endif
