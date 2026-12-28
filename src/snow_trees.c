#include "snow_trees.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arrows.h"
#include "hash.h"
#include "snow_moved.h"
#include "tree_dress.h"

/* Needles hold some 5 to 8 kg on each square metre (Hedstrom and Pomeroy 1998, from memory) */
#define FULL_MM 8.0f
#define FULL_M 0.08f /* the same as new snow */
#define LEAST_THROWN 0.05f

/* a wind shakes the crowns: from here on some let go, there all; by eye */
#define SHAKEN_MPS 6.2f
#define BLOWN_BARE_MPS 14.0f
#define GUST_THROWS 0.12f
#define ASKED_STEPS 8

/* A blow on the trunk: J for each m2 of its cross-section. Estimated: so much, and all but a third
 * comes down. */
#define SHAKE_J_M2 6000.0f
#define NEAR_TRUNK_M 0.25f
#define RUNG_THROWS 1.5f /* of the snow, for each part of a full blow on the bell; by eye */

/* while it falls: for each metre that its tip goes through the air */
#define TORN_PER_M 0.018f
#define CUT_THROWS 0.25f /* of what a blow that sticks in it would: it gives way */
#define ALONG 0.35f /* with the speed of the bough */

#define PUFFS_MOST 20
#define PUFF_SHARE 0.55f /* of a cushion of a metre */
#define BURST_SHARE 1.0f /* the same, as the crown strikes the ground */
#define LAID_M3_PER_M2 0.012f /* of the crown, on the ground below */

typedef struct {
    int32_t number;
    float bare;
} Throws;

static int32_t trunk_near(const Trees *trees, Vec3 at);
static float struck_bare(const Tree *tree, float energy_j);
static void shake(SnowTrees *on, const SnowTreesAround *around, int32_t number, float more);
static void throw_off(SnowTrees *on, const SnowTreesAround *around, Throws what);
static void feel_wind(SnowTrees *on, const SnowTreesAround *around);
static void feel_bell(SnowTrees *on, const SnowTreesAround *around);
static void feel_fall(SnowTrees *on, const SnowTreesAround *around, const WoodPiece *piece);
static bool holds_any(const SnowTreesAround *around, int32_t number);

bool snow_trees_init(SnowTrees *on, int32_t capacity) {
    *on = (SnowTrees){ .all = calloc((size_t)capacity, sizeof *on->all) };
    if (!on->all) {
        fprintf(stderr, "snow: out of memory\n");
    }
    return on->all != NULL;
}

void snow_trees_shutdown(SnowTrees *on) {
    free(on->all);
    memset(on, 0, sizeof *on);
}

float snow_trees_full(const Snow *snow) {
    return fminf(snow->lying_mm[1] / FULL_MM, 1);
}

float snow_trees_bare(const TreeSnow *tree, const Snow *snow) {
    return clampf(tree->bare - (float)(snow->filled_m - tree->filled_m) / FULL_M, 0, 1);
}

void snow_trees_step(SnowTrees *on, const SnowTreesAround *around) {
    on->step++;
    const Wood *wood = around->wood;
    const struct Arrows *arrows = around->arrows;
    if (on->begins != around->snow->begins) {
        on->begins = around->snow->begins;
        memset(on->all, 0, (size_t)around->trees->capacity * sizeof *on->all);
    }
    if (snow_lies(around->snow)) {
        for (uint32_t i = on->heard_notch; i != wood->notched; i++) {
            const int32_t number = wood->notches[i % WOOD_NOTCHES].tree;
            const Tree *tree = &around->trees->items[number];
            shake(on, around, number, struck_bare(tree, tree->paid_j));
        }
        for (uint32_t i = on->heard_arrow; i != arrows->knocked; i++) {
            const ArrowKnock *knock = &arrows->knocks[i % ARROW_KNOCKS];
            const int32_t number =
                knock->what == ARROW_IN_WOOD ? trunk_near(around->trees, knock->at) : -1;
            if (number >= 0) {
                shake(on, around, number,
                      struck_bare(&around->trees->items[number], knock->energy_j));
            }
        }
        for (int32_t i = 0; i < wood_count(wood); i++) {
            const WoodPiece *piece = &wood->pieces[i];
            if (piece->tree.is_there && piece->tree.bough_count > 0 && !piece->is_asleep &&
                !piece->is_fast && holds_any(around, piece->tree.number)) {
                feel_fall(on, around, piece);
            }
        }
        if (on->step % ASKED_STEPS == 0) {
            feel_wind(on, around);
        }
        if (around->bell->is_on) {
            feel_bell(on, around);
        }
    }
    on->heard_notch = wood->notched;
    on->heard_arrow = arrows->knocked;
}

/* -1: none */
static int32_t trunk_near(const Trees *trees, Vec3 at) {
    if (trees->count == 0) {
        return -1;
    }
    const TreeSquares near = trees_squares(trees, (Vec2){ at.x, at.y }, 1);
    for (int32_t y = near.y0; y <= near.y1 && near.x0 <= near.x1; y++) {
        const int32_t *first = &trees->first_in_square[y * trees->squares_x];
        for (int32_t i = first[near.x0]; i < first[near.x1 + 1]; i++) {
            const Tree *tree = &trees->items[i];
            const float off_m = hypotf(at.x - tree->foot.x, at.y - tree->foot.y);
            if (!tree->is_felled && off_m < tree->trunk_m + NEAR_TRUNK_M) {
                return i;
            }
        }
    }
    return -1;
}

static float struck_bare(const Tree *tree, float energy_j) {
    return 1 - expf(-energy_j / (PI_F * tree->trunk_m * tree->trunk_m) / SHAKE_J_M2);
}

/* so much of what is left comes down */
static void shake(SnowTrees *on, const SnowTreesAround *around, int32_t number, float share) {
    const float bare = snow_trees_bare(&on->all[number], around->snow);
    throw_off(on, around, (Throws){ number, bare + (1 - bare) * share });
}

static bool holds_any(const SnowTreesAround *around, int32_t number) {
    return tree_dress(&around->trees->items[number], around->day_of_year).leaves > 0;
}

static void throw_off(SnowTrees *on, const SnowTreesAround *around, Throws what) {
    static TreeForm form; /* too large for the stack */
    TreeSnow *snow = &on->all[what.number];
    const Tree *tree = &around->trees->items[what.number];
    const float was = snow_trees_bare(snow, around->snow);
    if (what.bare < was + LEAST_THROWN || !holds_any(around, what.number)) {
        return;
    }
    *snow = (TreeSnow){ what.bare, was, around->snow->filled_m, on->step, tree->is_felled };
    if (tree->is_felled) {
        return; /* feel_fall has its boughs */
    }
    tree_form(tree, &form);
    int32_t left = 0;
    for (int32_t pass = 0; pass < 2; pass++) { /* count, then every so many-th */
        const int32_t every = left / PUFFS_MOST + 1;
        int32_t nth = 0;
        for (int32_t i = 0; i < form.cloud_count; i++) {
            const TreeCloud *cloud = &form.clouds[i];
            const float own = unit_from_u32(hash_u32(cloud->bough));
            const float falls = snow_on_bough(was, own) - snow_on_bough(what.bare, own);
            if (cloud->on_rim || falls < 0.3f) {
                continue;
            }
            left += pass == 0;
            if (pass == 1 && nth++ % every == 0) {
                const Vec3 at = vec3_add(tree->foot, cloud->middle);
                const float full = snow_trees_full(around->snow);
                snow_air_puff(around->air,
                              (SnowPuff){ .at = at,
                                          .ground_m = terrain_height(around->terrain, at.x, at.y),
                                          .share = PUFF_SHARE * cloud->half_m * falls * full,
                                          .wide_m = cloud->half_m });
            }
        }
    }
    const float m2 = PI_F * tree->crown_m * tree->crown_m;
    snow_moved_pile(around->snow, (Vec2){ tree->foot.x, tree->foot.y },
                    LAID_M3_PER_M2 * m2 * (what.bare - was), tree->crown_m);
    snow_air_thud(around->air, (SnowThud){ vec3_add(tree->foot, (Vec3){ 0, 0, 0.1f }),
                                           FULL_MM * m2 * (what.bare - was), false });
}

static void feel_wind(SnowTrees *on, const SnowTreesAround *around) {
    const Trees *trees = around->trees;
    if (trees->count == 0) {
        return;
    }
    const TreeSquares near = trees_squares(trees, around->centre_m, TREES_AWAKE_M);
    for (int32_t y = near.y0; y <= near.y1; y++) {
        const int32_t *first = &trees->first_in_square[y * trees->squares_x];
        for (int32_t i = first[near.x0]; near.x0 <= near.x1 && i < first[near.x1 + 1]; i++) {
            const Vec3 foot = trees->items[i].foot;
            const float mps = vec2_len(wind_at_ref(around->wind, foot.x, foot.y));
            const float bare = smoothf(SHAKEN_MPS, BLOWN_BARE_MPS, mps);
            if (!trees->items[i].is_felled &&
                bare > snow_trees_bare(&on->all[i], around->snow) + GUST_THROWS) {
                throw_off(on, around, (Throws){ i, bare });
            }
        }
    }
}

static void feel_bell(SnowTrees *on, const SnowTreesAround *around) {
    const Trees *trees = around->trees;
    if (trees->count == 0) {
        return;
    }
    const Vec2 middle = { around->bell->at.x, around->bell->at.y };
    const TreeSquares near = trees_squares(trees, middle, BELL_RING_ENDS_M);
    for (int32_t y = near.y0; y <= near.y1; y++) {
        const int32_t *first = &trees->first_in_square[y * trees->squares_x];
        for (int32_t i = first[near.x0]; near.x0 <= near.x1 && i < first[near.x1 + 1]; i++) {
            const Vec3 foot = trees->items[i].foot;
            const float hard = bell_ring_meets(around->bell, (Vec2){ foot.x, foot.y });
            if (hard > 0 && !trees->items[i].is_felled) {
                shake(on, around, i, fminf(RUNG_THROWS * hard, 0.9f));
            }
        }
    }
}

/* Some of it is lost on the way down, all the rest flies up as the crown lands. */
static void feel_fall(SnowTrees *on, const SnowTreesAround *around, const WoodPiece *piece) {
    const Felled *felled = &piece->tree;
    const float bare = snow_trees_bare(&on->all[felled->number], around->snow);
    const bool lands = felled->landed_steps > 0;
    const Vec3 spins = wood_spin_of(piece, piece->momentum);
    const float tip_mps = vec3_len(spins) * piece->reach_m + vec3_len(piece->vel_mps);
    TreeSnow *snow = &on->all[felled->number];
    const Tree *tree = &around->trees->items[felled->number];
    const float more = snow->is_cut ? TORN_PER_M * tip_mps * SIM_DT_S * ASKED_STEPS
                                    : CUT_THROWS * struck_bare(tree, tree->paid_j);
    if (bare >= 1 || (!lands && on->step % ASKED_STEPS != 0)) {
        return;
    }
    const float full = snow_trees_full(around->snow);
    const float now_bare = lands ? 1 : fminf(bare + more, 1);
    for (int32_t i = 0; i < felled->bough_count; i++) {
        const FelledBough *bough = &felled->boughs[i];
        const float own = hash_unit(i, 5, (uint32_t)felled->number);
        const float falls = snow_on_bough(bare, own) - snow_on_bough(now_bare, own);
        if (falls < 0.05f) {
            continue;
        }
        const Vec3 middle = wood_from_piece(piece, bough->at), arm = vec3_sub(middle, piece->at);
        const Vec3 mps = vec3_add(piece->vel_mps, vec3_cross(spins, arm));
        const Vec3 at = vec3_add(around->wood->origin, middle);
        const float ground_m = terrain_height(around->terrain, at.x, at.y);
        snow_air_puff(around->air,
                      (SnowPuff){ .at = { at.x, at.y, fmaxf(at.z, ground_m + 0.1f) },
                                  .mps = lands ? (Vec3){ ALONG * mps.x, ALONG * mps.y, 0 }
                                               : vec3_scale(mps, ALONG),
                                  .ground_m = ground_m,
                                  .share = (lands ? BURST_SHARE : PUFF_SHARE) * bough->half_m *
                                           falls * full,
                                  .wide_m = bough->half_m,
                                  .bursts = lands });
    }
    *snow = (TreeSnow){ now_bare, bare, around->snow->filled_m, on->step, true };
    if (lands) {
        const float kg = FULL_MM * PI_F * felled->boughs[0].half_m * (1 - bare);
        snow_air_thud(around->air,
                      (SnowThud){ vec3_add(around->wood->origin, piece->at), kg, false });
    }
}
