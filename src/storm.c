#include "storm.h"

#include <math.h>

#include "fnv.h"
#include "physics_constants.h"

#define CLOUD_OVER_SEA_M 600.0f
#define CLOUD_ASIDE 0.30f /* so far beside its foot it comes out, at most, of that height */
#define CHANNEL_LEAST_M 1200.0f /* inside the cloud */
#define CHANNEL_MOST_M 3200.0f
/* seconds from one to the next */
#define FIRST_BOLT_S 8.0f
#define BOLT_LEAST_S 14.0f /* a few a minute, never more */
#define BOLT_MOST_S 34.0f
#define GLOW_LEAST_S 4.0f
#define GLOW_MOST_S 13.0f
#define NEAREST_M 50.0f /* from her; as many between 50 and 100 m as between 800 and 1600 */
#define FARTHEST_M 1600.0f
/* The electrogeometric model: r = 10 I^0.65 metres, I the peak current in kiloamperes; 45 m is a
 * weak bolt of 10 kA. Formula and numbers are from memory. */
#define STRIKES_FROM_M 45.0f
#define LAND_STEP_M 15.0f
#define CROWN_TOP 0.94f /* of a tree's height: there its highest twigs are drawn */
#define SPARES_M 6.0f /* round people and animals */
#define SENT_FAR_M 30.0f
#define SENT_COSINE 0.90f /* 26 degrees to each side of where she points */
#define SENT_GROUND_M 14.0f
#define SENT_BENDS 0.5f
#define AIMED_BENDS 0.3f

typedef struct { /* for what is struck */
    const StormAround *around;
    Vec2 over_m;  /* the bolt comes down over this place, */
    bool is_sent; /* or she sends it this way (unit) */
    Vec2 way;
    float best; /* so far, metres over the sea */
    Strike *strike;
} Search;

static Strike *add_strike(Storm *storm, Vec2 at_m);
static void try_ground(Search *search, Vec2 at);
static void try_trees(Search *search);
static void try_village(Search *search);
static void note_scar(Storm *storm, const Strike *strike);
static Vec2 any_place(Storm *storm, Vec2 centre_m);

void storm_init(Storm *storm, uint32_t seed) {
    *storm = (Storm){ .bolt_in_s = FIRST_BOLT_S, .scorched_tree = STRIKE_NO_TREE };
    rng_seed(&storm->rng, seed);
}

void storm_step(Storm *storm, const StormAround *around, float dt_s) {
    for (int32_t i = 0; i < STRIKES_KEPT; i++) {
        storm->strikes[i].age_s += dt_s;
    }
    storm->scorched_s += dt_s;
    if (around->regime != REGIME_STORM || storm->waits_for_orders) {
        return;
    }
    storm->bolt_in_s -= dt_s;
    storm->glow_in_s -= dt_s;
    if (storm->bolt_in_s <= 0) {
        storm->bolt_in_s = rng_range(&storm->rng, BOLT_LEAST_S, BOLT_MOST_S);
        storm_strike(storm, around, any_place(storm, around->centre_m));
    } else if (storm->glow_in_s <= 0) {
        storm->glow_in_s = rng_range(&storm->rng, GLOW_LEAST_S, GLOW_MOST_S);
        storm_glow(storm, any_place(storm, around->centre_m));
    }
}

void storm_strike(Storm *storm, const StormAround *around, Vec2 over_m) {
    Strike *strike = add_strike(storm, over_m);
    Search search = { .around = around, .over_m = over_m, .best = -INFINITY, .strike = strike };
    for (float y = -STRIKES_FROM_M; y <= STRIKES_FROM_M; y += LAND_STEP_M) {
        for (float x = -STRIKES_FROM_M; x <= STRIKES_FROM_M; x += LAND_STEP_M) {
            try_ground(&search, vec2_add(over_m, (Vec2){ x, y }));
        }
    }
    try_trees(&search);
    try_village(&search);
    note_scar(storm, strike);
}

void storm_send(Storm *storm, const StormAround *around, Vec2 way) {
    const Vec2 ahead = vec2_add(around->centre_m, vec2_scale(way, SENT_GROUND_M));
    Strike *strike = add_strike(storm, ahead);
    Search search = { .around = around, .over_m = ahead, .is_sent = true, .way = way,
                      .best = -INFINITY, .strike = strike };
    try_trees(&search);
    try_village(&search);
    if (search.best == -INFINITY) {
        try_ground(&search, ahead);
    }
    strike->bends = SENT_BENDS;
    note_scar(storm, strike);
}

static void note_scar(Storm *storm, const Strike *strike) {
    if (strike->what == STRUCK_TREE) {
        storm->scorched_tree = strike->number;
        storm->scorched_s = 0;
    }
}

void storm_strike_at(Storm *storm, Vec3 foot) {
    Strike *strike = add_strike(storm, (Vec2){ foot.x, foot.y });
    strike->foot = foot;
    strike->is_aimed = true;
    strike->bends = AIMED_BENDS;
}

void storm_glow(Storm *storm, Vec2 at_m) {
    add_strike(storm, at_m)->is_in_cloud = true;
}

void storm_glow_away(Storm *storm, Vec2 at_m, Vec2 way) {
    Strike *strike = add_strike(storm, at_m);
    const float long_m = vec3_len(vec3_sub(strike->cloud_end, strike->cloud));
    strike->is_in_cloud = true;
    strike->cloud_end =
        vec3_add(strike->cloud, (Vec3){ long_m * way.x, long_m * way.y, 0 });
}

const Strike *storm_last(const Storm *storm) {
    return storm->count > 0 ? &storm->strikes[(storm->count - 1) % STRIKES_KEPT] : NULL;
}

bool strike_is_heard(const Strike *strike, float far_m, float dt_s) {
    const float comes_s = far_m / SOUND_SPEED_MPS;
    return comes_s <= strike->age_s && comes_s > strike->age_s - dt_s;
}

uint32_t storm_hash(uint32_t hash, const Storm *storm) {
    const Strike *last = storm_last(storm);
    if (!last) {
        return hash;
    }
    const float state[] = { last->foot.x, last->foot.y, last->foot.z, last->age_s };
    hash = fnv1a_bytes(hash, &storm->rng.state, sizeof storm->rng.state);
    return fnv1a_bytes(hash, state, sizeof state);
}

/* its place in the clouds; its foot straight below, at the level of the sea */
static Strike *add_strike(Storm *storm, Vec2 at_m) {
    Rng *rng = &storm->rng;
    Strike *strike = &storm->strikes[storm->count++ % STRIKES_KEPT];
    const float aside_m = CLOUD_OVER_SEA_M * CLOUD_ASIDE * rng_unit(rng);
    const float turn = rng_range(rng, -PI_F, PI_F), goes = rng_range(rng, -PI_F, PI_F);
    const float long_m = rng_range(rng, CHANNEL_LEAST_M, CHANNEL_MOST_M);
    const Vec3 cloud = { at_m.x + aside_m * cosf(turn), at_m.y + aside_m * sinf(turn),
                         CLOUD_OVER_SEA_M };
    *strike = (Strike){ .cloud = cloud,
                        .foot = { at_m.x, at_m.y, 0 },
                        .cloud_end = vec3_add(cloud, (Vec3){ long_m * cosf(goes),
                                                             long_m * sinf(goes), 0 }),
                        .bends = 1,
                        .shape = rng_u32(rng) };
    return strike;
}

static Vec2 any_place(Storm *storm, Vec2 centre_m) {
    const float far_m =
        NEAREST_M * powf(FARTHEST_M / NEAREST_M, rng_unit(&storm->rng));
    const float turn = rng_range(&storm->rng, -PI_F, PI_F);
    return vec2_add(centre_m, (Vec2){ far_m * cosf(turn), far_m * sinf(turn) });
}

/* ---- what it strikes ---- */

/* how high the ball lies over the sea when it touches the top of this first */
static float ball_touches_m(Vec3 top, Vec2 over_m) {
    const float aside_m = hypotf(top.x - over_m.x, top.y - over_m.y);
    return aside_m < STRIKES_FROM_M
               ? top.z + sqrtf(STRIKES_FROM_M * STRIKES_FROM_M - aside_m * aside_m)
               : -INFINITY;
}

/* the height of what stands where she points */
static float pointed_at_m(Vec3 top, Vec2 her, Vec2 way) {
    const Vec2 off = { top.x - her.x, top.y - her.y };
    const float far_m = vec2_len(off);
    return far_m < SENT_FAR_M && vec2_dot(off, way) > SENT_COSINE * far_m ? top.z : -INFINITY;
}

/* the top of something: is it struck before the best so far? */
static void try_top(Search *search, Vec3 top, StruckKind what, int32_t number) {
    const StormAround *around = search->around;
    for (int32_t i = 0; i < around->living_count; i++) {
        const Vec2 it = around->living[i];
        if (hypotf(top.x - it.x, top.y - it.y) < SPARES_M) {
            return;
        }
    }
    const float first = search->is_sent
                            ? pointed_at_m(top, around->centre_m, search->way)
                            : ball_touches_m(top, search->over_m);
    if (first > search->best) {
        search->best = first;
        search->strike->foot = top;
        search->strike->what = what;
        search->strike->number = number;
    }
}

static void try_ground(Search *search, Vec2 at) {
    const Terrain *land = search->around->terrain;
    const float up_m = fmaxf(terrain_height(land, at.x, at.y), land->sea_level_m);
    try_top(search, (Vec3){ at.x, at.y, up_m }, STRUCK_GROUND, 0);
}

static void try_trees(Search *search) {
    const Trees *trees = search->around->trees;
    if (trees->count == 0) {
        return;
    }
    const TreeSquares near = trees_squares(trees, search->over_m, STRIKES_FROM_M);
    for (int32_t y = near.y0; y <= near.y1 && near.x0 <= near.x1; y++) {
        const int32_t *first = &trees->first_in_square[y * trees->squares_x];
        for (int32_t i = first[near.x0]; i < first[near.x1 + 1]; i++) {
            const Tree *tree = &trees->items[i];
            if (!tree->is_felled) {
                const Vec3 up = { tree->leans_m.x, tree->leans_m.y, CROWN_TOP * tree->height_m };
                try_top(search, vec3_add(tree->foot, up), STRUCK_TREE, i);
            }
        }
    }
}

static void try_village(Search *search) {
    const Village *village = search->around->village;
    for (int32_t i = 0; i < village->house_count; i++) { /* the nearest place of the ridge */
        const House *house = &village->houses[i];
        const float half_m = house->walls.half_m.x - house->gable_in_m;
        const float along_m = plot_to_local(&house->walls, search->over_m).x;
        const Vec2 at =
            plot_to_world(&house->walls, (Vec2){ clampf(along_m, -half_m, half_m), 0 });
        try_top(search, (Vec3){ at.x, at.y, house_roof_m(house, at) }, STRUCK_ROOF, i);
    }
    for (int32_t i = 0; i < village->hanging_count; i++) {
        const Hanging *hanging = &village->hangings[i];
        if (hanging->kind == HANGING_BANNER) {
            try_top(search, vec3_add(hanging->at, (Vec3){ 0, 0, hanging->tall_m }),
                    STRUCK_BANNER, i);
        }
    }
}
