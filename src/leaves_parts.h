/* leaves_parts: what the files of the leaves share, and nobody else includes. */
#ifndef LEAVES_PARTS_H
#define LEAVES_PARTS_H
#include "leaves.h"
#include "rain_map.h"
#include "sim.h"

#define LEAVES_REACH_M 20.0f /* farther from her than this none lie ... */
#define LEAVES_FLY_M 14.0f   /* ... and none fly: out of the picture, also from far off */

/* leaves_tops.c: what a leaf comes down on or is stopped by */
struct LeafTops {
    Rain map; /* it never rains: only its map of what stands and what covers is kept */
};
typedef enum { UNDER_GROUND, UNDER_SOLID, UNDER_WATER } LeafUnder;
typedef struct {
    float height_m; /* where a leaf comes to rest */
    Vec3 normal;
    LeafUnder kind;
} LeafRest;
void leaf_tops_follow(struct LeafTops *tops, const Sim *sim, Vec2 her);
/* below `at`; own: how deep it sinks into grass is its own */
LeafRest leaf_rest_under(const struct LeafTops *tops, const Sim *sim, Vec3 at, uint32_t own);
/* something solid stands there and is a good deal higher than `z_m` */
bool leaf_is_wall(const struct LeafTops *tops, const Sim *sim, Vec2 at, float z_m);
/* out of the wind: in the lee of something, right before it, or in a hollow */
bool leaf_is_sheltered(const struct LeafTops *tops, const Sim *sim, Vec3 at, Vec2 wind_mps);

/* leaves_air.c */
void leaf_whirls_step(Leaves *leaves, const Sim *sim);
void leaf_whirl_add(Leaves *leaves, const LeafWhirl *whirl);
Vec3 leaf_whirl_mps(const LeafWhirl *whirl, Vec3 at);
Vec3 leaf_wind_mps(const Sim *sim, Vec3 at, float ground_m);
/* all that moves in the wind: what is added to it there */
Vec3 leaf_stirred_mps(const Leaves *leaves, const Sim *sim, Vec3 at);

/* leaves_trees.c: where they come from, and how many by the day of the year */
typedef struct {
    float per_s;    /* that a tree in full leaf loses in a calm */
    float lying;    /* that lie under it */
} LeafSeason;
LeafSeason leaf_season(LeafKind kind, int32_t day_of_year);
Vec3 leaf_colour(LeafKind kind, int32_t day_of_year, uint32_t own, bool has_lain);
void leaves_from_trees(Leaves *leaves, const Sim *sim);

/* leaves_form.c */
Leaf leaf_new(LeafKind kind, Vec3 at, int32_t day_of_year, uint32_t own);
LeafMark leaf_mark_at(const Leaf *leaf, float back_s); /* before the end of the step */

/* leaves.c */
/* false: there is no room */
bool leaf_fly(Leaves *leaves, const Leaf *leaf);
/* at rest where it is, on what is under it: it lies, or it floats */
void leaf_comes_to_rest(Leaves *leaves, Leaf *leaf, const LeafRest *rest);
static inline float leaf_chance(Leaves *leaves) {     /* 0..1 */
    return unit_from_u32(hash_u32(++leaves->made ^ 0x1eafu));
}
#endif
