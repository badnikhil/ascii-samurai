/* leaves_parts: what the files of the leaves share, and nobody else includes. */
#ifndef LEAVES_PARTS_H
#define LEAVES_PARTS_H
#include "hero_form.h"
#include "leaves.h"
#include "rain_map.h"
#include "sim.h"

#define LEAVES_REACH_M 27.0f /* farther from her than this none lie ... */
#define LEAF_GATHERS_S 3.0f  /* after so long afloat it is drawn with others round it */
#define LEAVES_FLY_M 23.0f   /* ... and none fly: out of the picture, also from far off */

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
/* below `at`; own: how deep it sinks into grass is its own. closely: with the grass and the water
 * on the ground, which take time to ask for and matter only to a leaf about to land */
LeafRest leaf_rest_under(const struct LeafTops *tops, const Sim *sim, Vec3 at, uint32_t own,
                         bool closely);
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

/* leaves_afloat.c */
/* how the surface of a pond carries the leaf `own` that floats at `at`, m/s */
Vec2 leaf_pond_drift_mps(const Sim *sim, Vec2 at, uint32_t own);

/* leaves_trees.c: where they come from, and how many by the day of the year */
typedef struct {
    float per_s;    /* that a tree in full leaf loses in a gust of 7.5 m/s */
    float lying;    /* that lie under it */
} LeafSeason;
/* how many times per_s a wind of so many m/s at 10 m tears off */
float leaf_torn_by(float wind_mps);
LeafSeason leaf_season(LeafKind kind, int32_t day_of_year);
Vec3 leaf_colour(LeafKind kind, int32_t day_of_year, uint32_t own, bool has_lain);
LeafKind leaf_kind_of(const Tree *tree, int32_t day_of_year);
void leaves_from_trees(Leaves *leaves, const Sim *sim);

/* leaves_felled.c: what a tree loses that her blade has felled */
void leaves_from_felled(Leaves *leaves, const Sim *sim);

/* leaves_form.c */
Leaf leaf_new(LeafKind kind, Vec3 at, int32_t day_of_year, uint32_t own);
LeafMark leaf_mark_at(const Leaf *leaf, float back_s); /* before the end of the step */

/* leaves_seats.c: her hat, or her hair, and her shoulders, where a leaf stays while she is still */
typedef struct {
    FormFrame frame;
    Vec3 top;
    float high_m, wide_m; /* its top over the middle of the frame */
    int32_t taken, most;
} LeafSeat;
enum { SEAT_HEAD, SEAT_SHOULDERS, LEAF_SEATS = SEAT_SHOULDERS + SIDE_COUNT };
typedef struct {
    LeafSeat all[LEAF_SEATS];
    bool has_hat;
    float slides_mps; /* what lies on her, down the slope: she moves, or the wind takes it */
} LeafSeats;
LeafSeats leaf_seats_on_her(const Sim *sim);
void leaf_takes_seat(Leaf *leaf, LeafSeats *seats);
void leaf_rides(Leaf *leaf, LeafSeats *seats);

/* leaves.c */
/* false: there is no room */
bool leaf_fly(Leaves *leaves, const Leaf *leaf);
/* at rest where it is, on what is under it: it lies, or it floats */
void leaf_comes_to_rest(Leaves *leaves, Leaf *leaf, const LeafRest *rest);
static inline float leaf_chance(Leaves *leaves) {     /* 0..1 */
    return unit_from_u32(hash_u32(++leaves->made ^ 0x1eafu));
}
#endif
