#include <math.h>

#include "leaves_parts.h"
#include "look_trees.h"
#include "noise.h"

#define CROWNS_MAX 96
#define UPWIND_M 5.0f /* in a wind leaves come from trees outside the picture */
#define CROWNS_NEAR_M 25.0f
/* past the reach of the two above, or a tree would be sown again and again */
#define FORGETS_M (CROWNS_NEAR_M + UPWIND_M + 3)
#define CARPETS_AT_LEAST 2   /* have room, however few trees are there: she comes to others */
#define LOOK_EVERY 16        /* steps: are there new trees round her */
#define TEARS_MPS 7.5f       /* a gust of this at 10 m takes LeafSeason.per_s */
#define TEARS_IN_CALM 0.004f /* and still air so much of that: one now and then */
#define TEARS_MOST 5.0f
#define RUNG_TEARS 3.0f    /* the ring of the bell shakes the twigs, more than a wind as fast */
#define PETALS_LOOSER 1.4f  /* for them a wind counts so many times as hard */
#define PETALS_ALWAYS 0.25f /* of LeafSeason.per_s fall from a tree in bloom without any wind */
#define MOST_IN_A_STEP 12
#define LYING_LEFT_FREE 1500 /* room for what still falls */
#define DRIFTS 0.45f         /* the share that the wind has carried on until something held it */
#define DRIFT_STEP_M 0.35f
#define DRIFT_STEPS 20
#define BLOOM_ENDS_DAY 150
#define LITTER_PER_S 90 /* that one whirl takes out of thick litter */
#define LITTER_FROM_MPS 1.2f
#define DRIFTED_STEPS 60
#define BUSH_M 2.0f  /* what is not so broad sheds too little to count */
#define PATCH_M 1.1f /* the others lie in patches */

typedef struct { /* what leaves come out of */
    Vec3 middle;
    float wide_m, high_m; /* half its breadth and half its height */
    float share;          /* of the leaves it could have, 0 bare .. 1 */
    LeafKind kind;
    uint32_t seed;
} LeafCrown;

static int32_t crowns_near(const Sim *sim, Vec2 about, LeafCrown out[CROWNS_MAX]);
static void from_crowns(Leaves *leaves, const Sim *sim, Vec2 about);
static void from_bamboo(Leaves *leaves, const Sim *sim, Vec2 about);
static void from_litter(Leaves *leaves, const Sim *sim);
static void loosen(Leaves *leaves, const Sim *sim, const LeafCrown *crown, float per_s);
static void sow_under(Leaves *leaves, const Sim *sim, const LeafCrown *crown, int32_t share_with);
static Vec2 drifted(const Leaves *leaves, const Sim *sim, Vec2 from, uint32_t own);
static float bump(float day, float at, float broad);

void leaves_from_trees(Leaves *leaves, const Sim *sim) {
    const Vec3 her = sim->world.ents[sim->hero_entity].pos;
    const Vec2 wind = sim->wind.mean_mps;
    const Vec2 about = vec2_sub((Vec2){ her.x, her.y },
                                vec2_scale(wind, UPWIND_M / fmaxf(vec2_len(wind), UPWIND_M)));
    from_crowns(leaves, sim, about);
    from_bamboo(leaves, sim, about);
    from_litter(leaves, sim);
    leaves_from_felled(leaves, sim);
}

/* needles come off in bunches: as long and as narrow as leaves of bamboo */
LeafKind leaf_kind_of(const Tree *tree, int32_t day_of_year) {
    const bool is_cherry = tree->kind == TREE_CHERRY || tree->kind == TREE_WEEPING;
    return is_cherry                   ? (day_of_year < BLOOM_ENDS_DAY ? LEAF_PETAL : LEAF_CHERRY)
           : tree->kind == TREE_MAPLE ? LEAF_MAPLE
                                       : LEAF_BAMBOO;
}

/* Maple: red about the 20th of November in the south of Japan, bare a month later. Cherry: in bloom
 * about the 5th of April and over in ten days. Bamboo sheds its old leaves in late spring, when the
 * new ones come, and a few all the year. How many: by eye. */
LeafSeason leaf_season(LeafKind kind, int32_t day_of_year) {
    const float day = (float)day_of_year;
    switch (kind) {
    case LEAF_MAPLE:
        return (LeafSeason){ 0.05f + 45.0f * bump(day, 330, 16),
                             3200 * smoothf(312, 338, day) + 500 * (1 - smoothf(20, 70, day)) };
    case LEAF_CHERRY:
        return (LeafSeason){ 0.05f + 35.0f * bump(day, 322, 13),
                             2400 * smoothf(306, 326, day) + 300 * (1 - smoothf(20, 70, day)) };
    case LEAF_PETAL:
        return (LeafSeason){ 130.0f * bump(day, 99, 5),
                             9000 * smoothf(94, 101, day) * (1 - smoothf(106, 116, day)) };
    case LEAF_BAMBOO: return (LeafSeason){ 0.02f + 0.20f * bump(day, 135, 30), 0 };
    case LEAF_KINDS: break;
    }
    return (LeafSeason){ 0, 0 };
}

Vec3 leaf_colour(LeafKind kind, int32_t day_of_year, uint32_t own, bool has_lain) {
    static const Vec3 GREEN = { 0.24f, 0.52f, 0.10f }, YELLOW = { 0.96f, 0.62f, 0.08f },
                      ORANGE = { 0.95f, 0.30f, 0.03f }, RED = { 0.82f, 0.05f, 0.02f },
                      BROWN = { 0.34f, 0.16f, 0.06f }, STRAW = { 0.78f, 0.62f, 0.26f },
                      PETAL = { 1.0f, 0.58f, 0.74f }, WHITE = { 1.0f, 0.84f, 0.90f };
    const float luck = hash_unit(20, 0, own), shade = lerpf(0.75f, 1.1f, hash_unit(21, 0, own));
    Vec3 colour = PETAL;
    if (kind == LEAF_PETAL) {
        colour = vec3_lerp(PETAL, WHITE, luck);
    } else if (kind == LEAF_BAMBOO) {
        colour = vec3_lerp(GREEN, STRAW, smoothf(0.05f, 0.45f, luck));
    } else if (kind == LEAF_CHERRY) {
        const float day = (float)day_of_year + (day_of_year < 80 ? 365 : 0) + 30 * (luck - 0.5f);
        colour = vec3_lerp(GREEN, YELLOW, smoothf(290, 304, day));
        colour = vec3_lerp(colour, ORANGE, 0.45f * smoothf(312, 326, day));
        colour = vec3_lerp(colour, BROWN, smoothf(334, 360, day));
    } else { /* those that ripen first fall first; a winter goes on counting from the autumn */
        const float day = (float)day_of_year + (day_of_year < 80 ? 365 : 0) + 34 * (luck - 0.5f);
        colour = vec3_lerp(GREEN, YELLOW, smoothf(296, 308, day));
        colour = vec3_lerp(colour, ORANGE, smoothf(310, 318, day));
        colour = vec3_lerp(colour, RED, smoothf(318, 328, day));
        colour = vec3_lerp(colour, BROWN, smoothf(338, 368, day));
        if (has_lain && hash_unit(22, 0, own) < 0.3f) {
            colour = vec3_lerp(colour, BROWN, 0.8f);
        }
    }
    return vec3_scale(colour, shade);
}

/* What is loose goes with the gusts: the share grows so fast with the wind that a gust one and a
 * half times the mean brings some twenty times as many. By eye. */
float leaf_torn_by(float wind_mps) {
    const float hard = wind_mps / TEARS_MPS, square = hard * hard, fourth = square * square;
    return fminf(TEARS_IN_CALM + fourth * fourth, TEARS_MOST);
}

static float bump(float day, float at, float broad) {
    const float off = (day - at) / broad;
    return expf(-off * off);
}

/* those far behind her are forgotten: their leaves are gone */
static void forget_carpets(Leaves *leaves, Vec3 her) {
    for (int32_t i = 0; i < LEAF_CARPETS_MAX; i++) {
        const Vec2 off = { leaves->sown[i].at.x - her.x, leaves->sown[i].at.y - her.y };
        if (vec2_len(off) > FORGETS_M) {
            leaves->sown[i].seed = 0;
        }
    }
}

static void from_crowns(Leaves *leaves, const Sim *sim, Vec2 about) {
    LeafCrown crowns[CROWNS_MAX];
    const int32_t count = crowns_near(sim, about, crowns);
    const int32_t day = sim_clock(sim)->day_of_year;
    if (leaves->step % LOOK_EVERY == 1) {
        forget_carpets(leaves, sim->world.ents[sim->hero_entity].pos);
    }
    int32_t carpets = 0;
    for (int32_t i = 0; i < count; i++) {
        carpets += leaf_season(crowns[i].kind, day).lying > 0 && crowns[i].wide_m > BUSH_M;
    }
    for (int32_t i = 0; i < count; i++) {
        loosen(leaves, sim, &crowns[i], crowns[i].share * leaf_season(crowns[i].kind, day).per_s);
        if (leaves->step % LOOK_EVERY == 1) {
            sow_under(leaves, sim, &crowns[i], carpets);
        }
    }
}

/* the culms are many and each sheds little: one is drawn for each leaf */
static void from_bamboo(Leaves *leaves, const Sim *sim, Vec2 about) {
    const Bamboo *bamboo = &sim->bamboo;
    if (bamboo->count == 0) {
        return;
    }
    const float per_s = leaf_season(LEAF_BAMBOO, sim_clock(sim)->day_of_year).per_s;
    const int32_t x0 = floor_to_i32((about.x - CROWNS_NEAR_M) / BAMBOO_TILE_M);
    const int32_t x1 = floor_to_i32((about.x + CROWNS_NEAR_M) / BAMBOO_TILE_M);
    const int32_t y0 = floor_to_i32((about.y - CROWNS_NEAR_M) / BAMBOO_TILE_M);
    const int32_t y1 = floor_to_i32((about.y + CROWNS_NEAR_M) / BAMBOO_TILE_M);
    for (int32_t row = y0 > 0 ? y0 : 0; row <= y1 && row < bamboo->tiles_y; row++) {
        const BambooRun run = bamboo_run(bamboo, row, x0, x1);
        const int32_t culms = run.to - run.from;
        const int32_t nth = run.from + (int32_t)(leaf_chance(leaves) * (float)culms);
        if (culms <= 0 || nth >= run.to || bamboo_is_shoot(&bamboo->culms[nth])) {
            continue;
        }
        const BambooCulm *culm = &bamboo->culms[nth];
        const float from_m = culm->leaf_from * culm->height_m;
        const float up_m = 0.5f * (from_m + culm->height_m);
        const float aside = bamboo_aside_m(culm->height_m, up_m);
        const LeafCrown crown = { { culm->x_m + aside * bamboo->lean_x[nth],
                                    culm->y_m + aside * bamboo->lean_y[nth],
                                    culm->ground_m + up_m },
                                  1.2f,
                                  0.5f * (culm->height_m - from_m),
                                  1,
                                  LEAF_BAMBOO,
                                  culm->seed };
        loosen(leaves, sim, &crown, per_s * (float)culms);
    }
}

/* the maples and cherries, bent as the wind bends them */
static int32_t crowns_near(const Sim *sim, Vec2 about, LeafCrown out[CROWNS_MAX]) {
    const Trees *trees = &sim->trees;
    if (trees->count == 0) {
        return 0;
    }
    const int32_t day = sim_clock(sim)->day_of_year;
    const TreeSquares near = trees_squares(trees, about, CROWNS_NEAR_M);
    int32_t count = 0;
    for (int32_t y = near.y0; y <= near.y1; y++) {
        const int32_t *first = &trees->first_in_square[y * trees->squares_x];
        for (int32_t i = first[near.x0]; near.x0 <= near.x1 && i < first[near.x1 + 1]; i++) {
            const Tree *tree = &trees->items[i];
            const Vec2 off = { tree->foot.x - about.x, tree->foot.y - about.y };
            if (tree->kind == TREE_PINE || tree->kind == TREE_CEDAR || count == CROWNS_MAX || tree->is_felled ||
                vec2_dot(off, off) > CROWNS_NEAR_M * CROWNS_NEAR_M) {
                continue;
            }
            const float up_m = 0.5f * (tree->crown_base_m + tree->height_m);
            const Vec2 aside = vec2_scale(trees->sway[i].tip_m, tree_bend_at(tree, up_m));
            out[count++] = (LeafCrown){
                { tree->foot.x + aside.x, tree->foot.y + aside.y, tree->foot.z + up_m },
                tree->crown_m,
                0.5f * (tree->height_m - tree->crown_base_m),
                tree_dress(tree, day).leaves,
                leaf_kind_of(tree, day),
                tree->seed | 1u, /* 0 is none */
            };
        }
    }
    return count;
}

/* The dead leaves on the floor of a grove are drawn by the bamboo and are no marks of ours: out of
 * them a whirl takes new ones. */
static void from_litter(Leaves *leaves, const Sim *sim) {
    const Bamboo *bamboo = &sim->bamboo;
    for (int32_t i = 0; bamboo->count > 0 && i < leaves->whirl_count; i++) {
        const LeafWhirl *whirl = &leaves->whirls[i];
        const float turn = TAU_F * leaf_chance(leaves);
        const float out_m = whirl->wide_m * sqrtf(leaf_chance(leaves));
        const Vec2 at = { whirl->at.x + out_m * cosf(turn), whirl->at.y + out_m * sinf(turn) };
        const int32_t cols = bamboo->tiles_x * BAMBOO_TILE_M;
        const int32_t rows = bamboo->tiles_y * BAMBOO_TILE_M;
        const int32_t x = floor_to_i32(at.x), y = floor_to_i32(at.y);
        const float thick =
            x >= 0 && y >= 0 && x < cols && y < rows ? bamboo->fallen[x + y * cols] / 255.0f : 0;
        const Vec3 low = { at.x, at.y, terrain_height(&sim->terrain, at.x, at.y) + 0.02f };
        const Vec3 mps = leaf_whirl_mps(whirl, low);
        if (leaf_chance(leaves) > thick * LITTER_PER_S * SIM_DT_S ||
            vec3_len(mps) < LITTER_FROM_MPS) {
            continue;
        }
        Leaf leaf = leaf_new(LEAF_BAMBOO, low, sim_clock(sim)->day_of_year,
                             hash_u32(++leaves->made ^ 0xba3bu));
        leaf.free = leaf.prev_free = 0;
        leaf.vel_mps = vec3_scale(mps, 0.8f);
        (void)leaf_fly(leaves, &leaf);
    }
}

static void loosen(Leaves *leaves, const Sim *sim, const LeafCrown *crown, float per_s) {
    const float room = fmaxf(1 - (float)leaves->fresh_count / LEAVES_FRESH_MAX, 0);
    const float many = per_s * TEARS_MOST * room * SIM_DT_S + 0.999f * leaf_chance(leaves);
    const int32_t count = many < MOST_IN_A_STEP ? (int32_t)many : MOST_IN_A_STEP;
    const int32_t day = sim_clock(sim)->day_of_year;
    const float loose = crown->kind == LEAF_PETAL ? PETALS_LOOSER : 1;
    for (int32_t i = 0; i < count; i++) {
        const float turn = TAU_F * leaf_chance(leaves), out = sqrtf(leaf_chance(leaves));
        const float up = 2 * leaf_chance(leaves) - 1;
        const float wide_m = crown->wide_m * out * sqrtf(1 - 0.8f * up * up);
        const Vec3 at = { crown->middle.x + wide_m * cosf(turn),
                          crown->middle.y + wide_m * sinf(turn),
                          crown->middle.z + up * crown->high_m };
        const Vec2 rung = shock_wind(&sim->bell.push, (Vec2){ at.x, at.y });
        const Vec2 wind = vec2_add(wind_at_ref(&sim->wind, at.x, at.y),
                                   vec2_scale(rung, RUNG_TEARS));
        const float always = crown->kind == LEAF_PETAL ? PETALS_ALWAYS : 0;
        if (leaf_chance(leaves) * TEARS_MOST >
            fmaxf(leaf_torn_by(loose * vec2_len(wind)), always)) {
            continue; /* the front of the gust has not come so far, or has gone by */
        }
        Leaf leaf = leaf_new(crown->kind, at, day, hash_u32(++leaves->made ^ crown->seed));
        leaf.vel_mps = (Vec3){ 0.3f * wind.x, 0.3f * wind.y, 0 };
        leaf.is_fresh = true;
        leaves->fresh_count += leaf_fly(leaves, &leaf);
    }
}

/* What has fallen in the days before she came. Once for each tree, until she has been far away.
 * ponytail: a tree she comes back to, while leaves of it still lie, sheds them once more */
static void sow_under(Leaves *leaves, const Sim *sim, const LeafCrown *crown, int32_t share_with) {
    LeafCarpet *free_ = NULL;
    for (int32_t i = 0; i < LEAF_CARPETS_MAX; i++) {
        LeafCarpet *carpet = &leaves->sown[i];
        if (carpet->seed == crown->seed) {
            return;
        }
        free_ = carpet->seed == 0 ? carpet : free_;
    }
    if (!free_) {
        return;
    }
    *free_ = (LeafCarpet){ crown->seed, { crown->middle.x, crown->middle.y } };
    const int32_t day = sim_clock(sim)->day_of_year;
    const float size = crown->wide_m * crown->wide_m / 9; /* the count is that of 3 m */
    const int32_t most = LEAVES_LYING_MAX - LYING_LEFT_FREE;
    const float lie = fminf(size, 2.6f) * leaf_season(crown->kind, day).lying;
    const float part = (float)most / fmaxf((float)share_with, CARPETS_AT_LEAST);
    const int32_t count = (int32_t)fminf(lie, part);
    for (int32_t i = 0; i < count && leaves->lying_count < most; i++) {
        const uint32_t own = hash2_u32(i, day, crown->seed);
        const float turn = TAU_F * hash_unit(0, 1, own);
        const float out = 0.6f * sqrtf(-2 * logf(1 - 0.95f * hash_unit(1, 1, own))); /* a bell */
        Vec2 at = { crown->middle.x + crown->wide_m * out * cosf(turn),
                    crown->middle.y + crown->wide_m * out * sinf(turn) };
        if (hash_unit(2, 1, own) < DRIFTS) {
            at = drifted(leaves, sim, at, own);
        } else if (fbm2(at.x / PATCH_M, at.y / PATCH_M, crown->seed, 2) <
                   0.35f + 0.3f * hash_unit(3, 1, own)) {
            continue;
        }
        const Vec3 over = { at.x, at.y, crown->middle.z };
        Leaf leaf = leaf_new(crown->kind, over, day, own);
        const Vec3 colour = leaf_colour(crown->kind, day, own, true);
        leaf.mark.look[0] = (uint8_t)(255 * sqrtf(fminf(colour.x, 1)));
        leaf.mark.look[1] = (uint8_t)(255 * sqrtf(fminf(colour.y, 1)));
        leaf.mark.look[2] = (uint8_t)(255 * sqrtf(fminf(colour.z, 1)));
        const LeafRest rest = leaf_rest_under(leaves->tops, sim, over, own, true);
        leaf_comes_to_rest(leaves, &leaf, &rest);
        if (leaf.state == LEAF_FLOATS) { /* and has gathered with the others */
            leaf.age_s = LEAF_GATHERS_S;
            for (int32_t step = 0; step < DRIFTED_STEPS; step++) {
                const Vec2 by = leaf_pond_drift_mps(sim, (Vec2){ leaf.at.x, leaf.at.y }, own);
                leaf.at = vec3_add(leaf.at, (Vec3){ 0.5f * by.x, 0.5f * by.y, 0 });
            }
            (void)leaf_fly(leaves, &leaf);
        }
    }
}

/* on with the wind until something holds it, else it lies where it was */
static Vec2 drifted(const Leaves *leaves, const Sim *sim, Vec2 from, uint32_t own) {
    const Vec2 way = vec2_rot(vec2_norm(sim->wind.mean_mps), 0.9f * (hash_unit(4, 1, own) - 0.5f));
    Vec2 at = from;
    for (int32_t i = 0; i < DRIFT_STEPS; i++) {
        const Vec3 low = { at.x, at.y, terrain_height(&sim->terrain, at.x, at.y) };
        if (leaf_is_sheltered(leaves->tops, sim, low, way) &&
            !leaf_is_wall(leaves->tops, sim, at, low.z)) {
            const float turn = TAU_F * hash_unit(5, 1, own), out_m = 0.28f * hash_unit(6, 1, own);
            const Vec2 near = { at.x + out_m * cosf(turn), at.y + out_m * sinf(turn) };
            return leaf_is_wall(leaves->tops, sim, near, low.z) ? at : near;
        }
        at = vec2_add(at, vec2_scale(way, DRIFT_STEP_M));
    }
    return from;
}
