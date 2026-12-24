#include "bamboo.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fnv.h"
#include "hash.h"
#include "noise.h"
#include "physics_constants.h"

/* The wood: Young's modulus along the grain 10 to 15 GPa, 700 kg/m^3 dry (structural tests of moso;
 * modules differ by age). Wall: a tenth of the thickness. */
#define YOUNG_PA 12e9f
#define WOOD_KG_PER_M3 700.0f
#define INNER_PART 0.8f       /* the hollow against the whole thickness */
#define LEAVES_PER_CULM 0.30f /* kg of twigs and leaves for each kg of culm; estimated */
#define DAMPING_RATIO 0.05f   /* of the wood and the twigs; the air adds its own */
#define BEAM_SLICES 32

/* The leaves in the wind: drag area by the metre of leafy culm, estimated from a crown some 0.9 m
 * wide that lets half of the air through. Leaves fold as it blows harder: from a square law in a
 * breeze to a straight one in a gale. */
#define DRAG_M2_PER_M 0.36f
#define FOLDING_MPS 9.0f
/* wind at the crowns against that at 10 m over open land: the log law 2.5 m over the plane at which
 * the canopy (0.67 of its height) stops the wind, roughness 0.5 m */
#define CROWN_WIND 0.54f
#define STIFFER_RAD 1.0f /* bent so far it is twice as stiff: the leaves no longer face the wind \
                          */

#define SQUARE_M 1.0f /* at most one culm stands in each */
#define JITTER 0.72f  /* of the square: two are never nearer than the rest of it */
#define CLEAR_M 0.8f  /* so far from ways and water */
#define EDGE_M 3.0f   /* so far in the light of the open land reaches */
#define EDGE_DENSER 1.45f
#define GROUP_M 7.0f    /* so far it is from one thicket to the next */
#define GAP_BELOW 0.36f /* of the noise, 0..1: here nothing stands; and from there on */
#define GROUP_STEEP 5.0f
#define GROUP_DENSEST 1.5f  /* times the density of the land */
#define LEANING_SHARE 0.04f /* of the culms, pushed over by snow or a storm */
#define FALLEN_M 3.0f       /* so far from a culm its leaves come down */
#define FALLEN_UNDER 110.0f /* of 255, right under one crown */
#define SHOOT_SHARE 0.07f   /* of the squares left empty */
#define KNOWS_M 1.6f        /* neighbours farther apart than this cannot meet */
#define NEAR_PER_CULM 12
#define CROSSING_M 1e-4f
#define KNOCK_MPS 0.12f   /* a softer touch makes no sound */
#define KNOCK_BOUNCE 0.4f /* speed after a knock against before */

typedef struct {
    Bamboo *bamboo;
    MappedLand land;
    Colliders *colliders;
    uint32_t seed;
} Planting;

typedef struct { /* two culms that have come into each other */
    int32_t a, b;
    float up_m;            /* how high */
    float arm_a, arm_b;    /* metres aside there for each radian of lean */
    float dist_m, reach_m; /* between their axes, and what it must be */
    Vec2 to_other;         /* from a to b */
} Touch;

static bool reserve(Bamboo *bamboo, const Biomes *map);
static void plant_tile(const Planting *planting, int32_t tile_x, int32_t tile_y);
static bool is_clear(const Biomes *map, Vec2 at_m);
static float group_at(Vec2 at_m, uint32_t seed);
static float edge_at(const Biomes *map, Vec2 at_m);
static void add_culm(const Planting *planting, Vec2 at_m, float edge, uint32_t bits);
static void add_shoot(const Planting *planting, Vec2 at_m, uint32_t bits);
static void add(const Planting *planting, const BambooCulm *culm);
static void drop_leaves(Bamboo *bamboo, const BambooCulm *culm);
static void set_moving(Bamboo *bamboo, int32_t culm, Vec2 rest);
static void find_neighbours(Bamboo *bamboo);
static int32_t neighbours_of(const Bamboo *bamboo, int32_t culm, int32_t *out);
static uint32_t planted_hash_of(const Bamboo *bamboo);
static void sway(Bamboo *bamboo, const WindField *wind, BambooRun run, float dt_s);
static void knock(Bamboo *bamboo, BambooRun run);
static void meet(Bamboo *bamboo, int32_t a, int32_t b);
static void part(Bamboo *bamboo, const Touch *touch);

static float part_of(uint32_t bits, uint32_t salt) {
    return unit_from_u32(hash_u32(bits + salt * HASH_SALT_MUL));
}

bool bamboo_plant(Bamboo *bamboo, MappedLand land, Colliders *colliders, uint32_t seed) {
    memset(bamboo, 0, sizeof *bamboo);
    if (!land.biomes->biome) {
        return true;
    }
    if (!reserve(bamboo, land.biomes)) {
        fprintf(stderr, "bamboo: out of memory\n");
        bamboo_shutdown(bamboo);
        return false;
    }
    const Planting planting = { bamboo, land, colliders, seed };
    for (int32_t tile = 0; tile < bamboo->tiles_x * bamboo->tiles_y; tile++) {
        bamboo->first[tile] = bamboo->count;
        plant_tile(&planting, tile % bamboo->tiles_x, tile / bamboo->tiles_x);
    }
    bamboo->first[bamboo->tiles_x * bamboo->tiles_y] = bamboo->count;
    find_neighbours(bamboo);
    bamboo->planted_hash = planted_hash_of(bamboo);
    return true;
}

static bool reserve(Bamboo *bamboo, const Biomes *map) {
    bamboo->tiles_x = map->posts_x / BAMBOO_TILE_M;
    bamboo->tiles_y = map->posts_y / BAMBOO_TILE_M;
    const size_t tiles = (size_t)bamboo->tiles_x * (size_t)bamboo->tiles_y;
    bamboo->first = malloc((tiles + 1) * sizeof *bamboo->first);
    bamboo->culms = malloc(BAMBOO_MAX * sizeof *bamboo->culms);
    bamboo->near_first = malloc((BAMBOO_MAX + 1) * sizeof *bamboo->near_first);
    bamboo->fallen = calloc(tiles, BAMBOO_TILE_M * BAMBOO_TILE_M);
    bamboo->near = malloc(BAMBOO_MAX * NEAR_PER_CULM * sizeof *bamboo->near);
    float **const FIELDS[] = { &bamboo->lean_x, &bamboo->lean_y, &bamboo->rate_x,
                               &bamboo->rate_y, &bamboo->rest_x, &bamboo->rest_y,
                               &bamboo->spring, &bamboo->push,   &bamboo->mobility };
    bool ok =
        bamboo->first && bamboo->culms && bamboo->near_first && bamboo->near && bamboo->fallen;
    for (size_t i = 0; i < sizeof FIELDS / sizeof FIELDS[0]; i++) {
        *FIELDS[i] = calloc(BAMBOO_MAX, sizeof **FIELDS[i]);
        ok = ok && *FIELDS[i];
    }
    return ok;
}

void bamboo_shutdown(Bamboo *bamboo) {
    void *const HELD[] = { bamboo->first,    bamboo->culms,  bamboo->near_first, bamboo->near,
                           bamboo->lean_x,   bamboo->lean_y, bamboo->rate_x,     bamboo->rate_y,
                           bamboo->rest_x,   bamboo->rest_y, bamboo->spring,     bamboo->push,
                           bamboo->mobility, bamboo->fallen };
    for (size_t i = 0; i < sizeof HELD / sizeof HELD[0]; i++) {
        free(HELD[i]);
    }
    memset(bamboo, 0, sizeof *bamboo);
}

static void plant_tile(const Planting *planting, int32_t tile_x, int32_t tile_y) {
    const Biomes *map = planting->land.biomes;
    for (int32_t i = 0; i < BAMBOO_TILE_M * BAMBOO_TILE_M; i++) {
        const int32_t ix = tile_x * BAMBOO_TILE_M + i % BAMBOO_TILE_M;
        const int32_t iy = tile_y * BAMBOO_TILE_M + i / BAMBOO_TILE_M;
        const uint32_t bits = hash2_u32(ix, iy, planting->seed);
        const Vec2 at = { ((float)ix + 0.5f + JITTER * (part_of(bits, 1) - 0.5f)) * SQUARE_M,
                          ((float)iy + 0.5f + JITTER * (part_of(bits, 2) - 0.5f)) * SQUARE_M };
        const float density = BIOME_DENSITY[biomes_spot(map, at, bits)].bamboo_per_m2;
        if (density == 0 || !is_clear(map, at)) {
            continue;
        }
        const float edge = edge_at(map, at), luck = part_of(bits, 3);
        const float share = density * SQUARE_M * SQUARE_M * lerpf(1, EDGE_DENSER, edge) *
                            group_at(at, planting->seed);
        if (luck < share) {
            add_culm(planting, at, edge, bits);
        } else if (luck > 1 - SHOOT_SHARE * (1 - share)) {
            add_shoot(planting, at, bits);
        }
    }
}

/* not on a way, in a bed or on a beach, nor so near that it would be in the way there */
static bool is_clear(const Biomes *map, Vec2 at_m) {
    for (int32_t i = 0; i < 9; i++) {
        const float dx = (float)(i % 3 - 1) * CLEAR_M, dy = (float)(i / 3 - 1) * CLEAR_M;
        switch (biomes_at(map, at_m.x + dx, at_m.y + dy)) {
        case BIOME_MEADOW:
        case BIOME_WETLAND:
        case BIOME_FOREST:
        case BIOME_BAMBOO: break;
        case BIOME_SEA:
        case BIOME_BEACH:
        case BIOME_ROCK:
        case BIOME_RIVER:
        case BIOME_POND:
        case BIOME_PATH:
        case BIOME_VILLAGE:
        case BIOME_BROOK:
        case BIOME_COUNT: return false;
        }
    }
    return true;
}

/* Moso stands in thickets with gaps between them: 0 in a gap .. GROUP_DENSEST */
static float group_at(Vec2 at_m, uint32_t seed) {
    const float noise = noise2(at_m.x / GROUP_M, at_m.y / GROUP_M, seed);
    return clampf((noise - GAP_BELOW) * GROUP_STEEP, 0, GROUP_DENSEST);
}

/* 0 inside a grove .. 1 where half of what is round it is open land. Ways and brooks are too
 * narrow to let the light in. */
static float edge_at(const Biomes *map, Vec2 at_m) {
    int32_t open = 0;
    for (int32_t i = 0; i < 8; i++) {
        const Vec2 way = vec2_rot((Vec2){ EDGE_M, 0 }, TAU_F * (float)i / 8);
        const Biome there = biomes_at(map, at_m.x + way.x, at_m.y + way.y);
        open += there != BIOME_BAMBOO && there != BIOME_PATH && there != BIOME_BROOK;
    }
    return fminf((float)open / 4, 1);
}

/* 8 to 14 cm thick and 12 to 18 m tall as moso is, most of them thick, the thick ones taller; those
 * at the edge lower and leafy down to a man's height */
static void add_culm(const Planting *planting, Vec2 at_m, float edge, uint32_t bits) {
    const float thick = fmaxf(part_of(bits, 4), part_of(bits, 5)) * (1 - 0.35f * edge);
    BambooCulm culm = { .x_m = at_m.x, .y_m = at_m.y, .seed = bits };
    culm.radius_m = 0.5f * lerpf(0.08f, 0.14f, thick);
    culm.height_m = clampf(lerpf(12, 18, thick) + 2 * (part_of(bits, 6) - 0.5f), 12, 18);
    culm.leaf_from = lerpf(0.50f, 0.16f, edge) + 0.10f * part_of(bits, 7);
    culm.ground_m = terrain_height(planting->land.terrain, at_m.x, at_m.y);
    const Shape shape = shape_post((Vec3){ at_m.x, at_m.y, culm.ground_m - culm.radius_m },
                                   culm.radius_m, culm.height_m * (culm.leaf_from + 1) / 2);
    culm.collider = colliders_add(planting->colliders, &shape, &SURFACE_WOOD);
    add(planting, &culm);
}

/* as thick as it will be when it is grown, and too low to be in anybody's way */
static void add_shoot(const Planting *planting, Vec2 at_m, uint32_t bits) {
    BambooCulm shoot = { .x_m = at_m.x, .y_m = at_m.y, .seed = bits };
    shoot.radius_m = 0.5f * lerpf(0.08f, 0.14f, part_of(bits, 4));
    shoot.height_m = lerpf(0.2f, 1.5f, part_of(bits, 5) * part_of(bits, 6));
    shoot.leaf_from = 1;
    shoot.ground_m = terrain_height(planting->land.terrain, at_m.x, at_m.y);
    shoot.collider = COLLIDER_NONE;
    add(planting, &shoot);
}

static void add(const Planting *planting, const BambooCulm *culm) {
    Bamboo *bamboo = planting->bamboo;
    if (bamboo->count == BAMBOO_MAX) {
        return;
    }
    bamboo->culms[bamboo->count] = *culm;
    const float way = TAU_F * part_of(culm->seed, 8), part = part_of(culm->seed, 9);
    float rest_rad = culm->leaf_from < 1 ? lerpf(0.12f, 0.75f, part * part) : 0;
    if (rest_rad > 0 && part_of(culm->seed, 10) < LEANING_SHARE) {
        rest_rad = lerpf(0.9f, 1.3f, part);
    }
    set_moving(bamboo, bamboo->count, vec2_rot((Vec2){ rest_rad, 0 }, way));
    bamboo->count++;
    if (rest_rad > 0) {
        drop_leaves(bamboo, culm);
    }
}

static void drop_leaves(Bamboo *bamboo, const BambooCulm *culm) {
    const int32_t cols = bamboo->tiles_x * BAMBOO_TILE_M, rows = bamboo->tiles_y * BAMBOO_TILE_M;
    const int32_t reach = (int32_t)FALLEN_M, side = 2 * reach + 1;
    const int32_t x0 = floor_to_i32(culm->x_m) - reach, y0 = floor_to_i32(culm->y_m) - reach;
    for (int32_t i = 0; i < side * side; i++) {
        const int32_t x = x0 + i % side, y = y0 + i / side;
        const float off_m = hypotf((float)x - culm->x_m, (float)y - culm->y_m);
        if (x < 0 || y < 0 || x >= cols || y >= rows || off_m >= FALLEN_M) {
            continue;
        }
        uint8_t *lies = &bamboo->fallen[x + y * cols];
        *lies = (uint8_t)fminf(*lies + FALLEN_UNDER * (1 - off_m / FALLEN_M), 255);
    }
}

static void set_moving(Bamboo *bamboo, int32_t culm, Vec2 rest) {
    const BambooCulm *of = &bamboo->culms[culm];
    bamboo->rest_x[culm] = bamboo->lean_x[culm] = rest.x;
    bamboo->rest_y[culm] = bamboo->lean_y[culm] = rest.y;
    if (of->leaf_from < 1) { /* a shoot stands stiff: no push, no spring */
        const BambooBeam beam = bamboo_beam(of->height_m, of->radius_m, of->leaf_from);
        bamboo->spring[culm] = beam.spring_per_s2;
        bamboo->push[culm] = beam.push;
        bamboo->mobility[culm] = 1 / beam.inertia_kgm2;
    }
}

/* The first way of bending of a tapered tube, by Rayleigh's quotient with the slope s^2, which lies
 * within some 11 % of the exact first frequency for these sizes. Gravity takes some of the
 * stiffness away: the leaves hang over as it bends. */
BambooBeam bamboo_beam(float height_m, float radius_m, float leaf_from) {
    const float slice_m = height_m / BEAM_SLICES;
    float wood_kg = 0, inertia = 0, stiffness = 0, weight = 0, leaf_inertia = 0, leaf_weight = 0;
    int32_t leafy = 0;
    for (int32_t i = 0; i < BEAM_SLICES; i++) {
        const float s = ((float)i + 0.5f) / BEAM_SLICES;
        const float d = 2 * lerpf(radius_m, BAMBOO_TIP_RADIUS_M, s), d2 = d * d;
        const float in2 = INNER_PART * INNER_PART;
        const float kg = WOOD_KG_PER_M3 * PI_F / 4 * d2 * (1 - in2) * slice_m;
        const float bends = YOUNG_PA * PI_F / 64 * d2 * d2 * (1 - in2 * in2);
        const float aside = height_m * s * s * s / 3, drops = height_m * s * s * s * s * s / 5;
        const float curve = 2 * s / height_m;
        wood_kg += kg;
        inertia += kg * aside * aside;
        weight += kg * GRAVITY_MPS2 * drops;
        stiffness += bends * curve * curve * slice_m;
        if (s > leaf_from) {
            leafy++;
            leaf_inertia += aside * aside;
            leaf_weight += GRAVITY_MPS2 * drops;
        }
    }
    const float leaf_kg = LEAVES_PER_CULM * wood_kg / (float)(leafy > 0 ? leafy : 1);
    inertia += leaf_kg * leaf_inertia;
    weight += leaf_kg * leaf_weight;
    const float middle = (1 + leaf_from) / 2; /* where the wind has its hold */
    const float drag_n = 0.5f * AIR_DENSITY_KGM3 * DRAG_M2_PER_M * height_m * (1 - leaf_from);
    const float arm_m = bamboo_aside_m(height_m, middle * height_m);
    return (BambooBeam){ inertia, (stiffness - weight) / inertia, drag_n * arm_m / inertia };
}

/* each pair once, with the lower number of the two */
static void find_neighbours(Bamboo *bamboo) {
    int32_t used = 0;
    for (int32_t i = 0; i < bamboo->count; i++) {
        bamboo->near_first[i] = used;
        if (bamboo->mobility[i] > 0) {
            used += neighbours_of(bamboo, i, bamboo->near + used);
        }
    }
    bamboo->near_first[bamboo->count] = used;
}

static int32_t neighbours_of(const Bamboo *bamboo, int32_t culm, int32_t *out) {
    const BambooCulm *of = &bamboo->culms[culm];
    const int32_t x0 = floor_to_i32((of->x_m - KNOWS_M) / BAMBOO_TILE_M);
    const int32_t x1 = floor_to_i32((of->x_m + KNOWS_M) / BAMBOO_TILE_M);
    const int32_t y1 = floor_to_i32((of->y_m + KNOWS_M) / BAMBOO_TILE_M);
    int32_t count = 0;
    for (int32_t row = floor_to_i32(of->y_m / BAMBOO_TILE_M); row <= y1; row++) {
        const BambooRun run = bamboo_run(bamboo, row, x0, x1);
        for (int32_t i = run.from > culm ? run.from : culm + 1; i < run.to; i++) {
            const Vec2 apart = { bamboo->culms[i].x_m - of->x_m, bamboo->culms[i].y_m - of->y_m };
            if (bamboo->mobility[i] > 0 && vec2_dot(apart, apart) < KNOWS_M * KNOWS_M &&
                count < NEAR_PER_CULM) {
                out[count++] = i;
            }
        }
    }
    return count;
}

BambooRun bamboo_run(const Bamboo *bamboo, int32_t row, int32_t x0, int32_t x1) {
    x0 = x0 > 0 ? x0 : 0;
    x1 = x1 < bamboo->tiles_x - 1 ? x1 : bamboo->tiles_x - 1;
    if (row < 0 || row >= bamboo->tiles_y || x1 < x0) {
        return (BambooRun){ 0, 0 };
    }
    return (BambooRun){ bamboo->first[x0 + row * bamboo->tiles_x],
                        bamboo->first[x1 + 1 + row * bamboo->tiles_x] };
}

void bamboo_step(Bamboo *bamboo, const WindField *wind, Vec2 centre_m, float dt_s) {
    bamboo->step++;
    if (bamboo->count == 0) {
        return;
    }
    const int32_t x0 = floor_to_i32((centre_m.x - BAMBOO_AWAKE_M) / BAMBOO_TILE_M);
    const int32_t x1 = floor_to_i32((centre_m.x + BAMBOO_AWAKE_M) / BAMBOO_TILE_M);
    const int32_t y0 = floor_to_i32((centre_m.y - BAMBOO_AWAKE_M) / BAMBOO_TILE_M);
    const int32_t y1 = floor_to_i32((centre_m.y + BAMBOO_AWAKE_M) / BAMBOO_TILE_M);
    for (int32_t row = y0; row <= y1; row++) {
        sway(bamboo, wind, bamboo_run(bamboo, row, x0, x1), dt_s);
    }
    for (int32_t row = y0; row <= y1; row++) {
        knock(bamboo, bamboo_run(bamboo, row, x0, x1));
    }
}

static void sway(Bamboo *bamboo, const WindField *wind, BambooRun run, float dt_s) {
    for (int32_t i = run.from; i < run.to; i++) {
        const BambooCulm *culm = &bamboo->culms[i];
        const float spring = bamboo->spring[i];
        if (spring <= 0) {
            continue;
        }
        const float lean_x = bamboo->lean_x[i], lean_y = bamboo->lean_y[i];
        const float rate_x = bamboo->rate_x[i], rate_y = bamboo->rate_y[i];
        /* against the crown, which moves itself: so the air damps the sway */
        const float crown_m = culm->height_m * (1.0f / 6); /* aside for each radian */
        const Vec2 blows = wind_at_ref(wind, culm->x_m, culm->y_m);
        const float u = CROWN_WIND * blows.x - crown_m * rate_x;
        const float v = CROWN_WIND * blows.y - crown_m * rate_y;
        const float speed = sqrtf(u * u + v * v);
        const float push = bamboo->push[i] * speed / (1 + speed * (1 / FOLDING_MPS));
        const float bent2 = lean_x * lean_x + lean_y * lean_y;
        const float back = spring * (1 + bent2 * (1 / (STIFFER_RAD * STIFFER_RAD)));
        const float damping = 2 * DAMPING_RATIO * sqrtf(spring);
        const float turn_x = push * u - back * (lean_x - bamboo->rest_x[i]) - damping * rate_x;
        const float turn_y = push * v - back * (lean_y - bamboo->rest_y[i]) - damping * rate_y;
        bamboo->rate_x[i] = rate_x + turn_x * dt_s;
        bamboo->rate_y[i] = rate_y + turn_y * dt_s;
        bamboo->lean_x[i] = lean_x + bamboo->rate_x[i] * dt_s;
        bamboo->lean_y[i] = lean_y + bamboo->rate_y[i] * dt_s;
    }
}

static void knock(Bamboo *bamboo, BambooRun run) {
    for (int32_t i = run.from; i < run.to; i++) {
        for (int32_t k = bamboo->near_first[i]; k < bamboo->near_first[i + 1]; k++) {
            meet(bamboo, i, bamboo->near[k]);
        }
    }
}

/* Every culm is aside by its height cubed times a vector, so the way from one to the other grows
 * by the cube of the height too, along a straight line: the place where they are nearest is found
 * without a search. */
static void meet(Bamboo *bamboo, int32_t a, int32_t b) {
    const BambooCulm *one = &bamboo->culms[a], *other = &bamboo->culms[b];
    const float top_m = fminf(one->height_m, other->height_m);
    Touch touch = { .a = a, .b = b };
    touch.arm_a = bamboo_aside_m(one->height_m, top_m);
    touch.arm_b = bamboo_aside_m(other->height_m, top_m);
    const Vec2 feet = { other->x_m - one->x_m, other->y_m - one->y_m };
    const Vec2 by = { touch.arm_b * bamboo->lean_x[b] - touch.arm_a * bamboo->lean_x[a],
                      touch.arm_b * bamboo->lean_y[b] - touch.arm_a * bamboo->lean_y[a] };
    const float along = -vec2_dot(feet, by), way2 = vec2_dot(by, by);
    if (along <= 0) { /* they lean apart */
        return;
    }
    const float cubed = along < way2 ? along / way2 : 1;
    const Vec2 apart = vec2_add(feet, vec2_scale(by, cubed));
    const float dist2 = vec2_dot(apart, apart), thickest_m = one->radius_m + other->radius_m;
    if (dist2 >= thickest_m * thickest_m) {
        return;
    }
    touch.up_m = top_m * cbrtf(cubed);
    touch.reach_m = bamboo_radius_m(one, touch.up_m) + bamboo_radius_m(other, touch.up_m);
    touch.dist_m = sqrtf(dist2);
    if (touch.dist_m >= touch.reach_m) {
        return;
    }
    /* where the axes cross, the way between them is nothing but rounding: back to the own side */
    touch.to_other =
        touch.dist_m > CROSSING_M ? vec2_scale(apart, 1 / touch.dist_m) : vec2_norm(feet);
    touch.arm_a *= cubed;
    touch.arm_b *= cubed;
    part(bamboo, &touch);
}

/* They are set beside each other and thrown back, the lighter one more: what is pushed is the same
 * on both sides. */
static void part(Bamboo *bamboo, const Touch *touch) {
    const int32_t a = touch->a, b = touch->b;
    const float gives_a = touch->arm_a * bamboo->mobility[a];
    const float gives_b = touch->arm_b * bamboo->mobility[b];
    const float gives = touch->arm_a * gives_a + touch->arm_b * gives_b;
    const Vec2 rate = { touch->arm_b * bamboo->rate_x[b] - touch->arm_a * bamboo->rate_x[a],
                        touch->arm_b * bamboo->rate_y[b] - touch->arm_a * bamboo->rate_y[a] };
    const float closing_mps = -vec2_dot(rate, touch->to_other);
    const float blow = closing_mps > 0 ? (1 + KNOCK_BOUNCE) * closing_mps / gives : 0;
    const Vec2 moved = vec2_scale(touch->to_other, (touch->reach_m - touch->dist_m) / gives);
    const Vec2 thrown = vec2_scale(touch->to_other, blow);
    bamboo->lean_x[a] -= gives_a * moved.x;
    bamboo->lean_y[a] -= gives_a * moved.y;
    bamboo->lean_x[b] += gives_b * moved.x;
    bamboo->lean_y[b] += gives_b * moved.y;
    bamboo->rate_x[a] -= gives_a * thrown.x;
    bamboo->rate_y[a] -= gives_a * thrown.y;
    bamboo->rate_x[b] += gives_b * thrown.x;
    bamboo->rate_y[b] += gives_b * thrown.y;
    if (closing_mps > KNOCK_MPS) {
        const BambooCulm *one = &bamboo->culms[a];
        const Vec3 at = { one->x_m + touch->arm_a * bamboo->lean_x[a],
                          one->y_m + touch->arm_a * bamboo->lean_y[a],
                          one->ground_m + touch->up_m };
        bamboo->knocks[bamboo->knocked++ % BAMBOO_KNOCKS] =
            (BambooKnock){ at, closing_mps, touch->reach_m / 2, bamboo->step };
    }
}

static uint32_t planted_hash_of(const Bamboo *bamboo) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &bamboo->count, sizeof bamboo->count);
    for (int32_t i = 0; i < bamboo->count; i++) {
        const BambooCulm *culm = &bamboo->culms[i];
        const float form[] = { culm->x_m,      culm->y_m,      culm->ground_m,
                               culm->height_m, culm->radius_m, culm->leaf_from };
        hash = fnv1a_bytes(hash, form, sizeof form);
        hash = fnv1a_bytes(hash, &culm->seed, sizeof culm->seed);
    }
    return hash;
}

uint32_t bamboo_hash(const Bamboo *bamboo) {
    const size_t size = (size_t)bamboo->count * sizeof(float);
    uint32_t hash = fnv1a_bytes(bamboo->planted_hash, &bamboo->knocked, sizeof bamboo->knocked);
    if (bamboo->count > 0) {
        hash = fnv1a_bytes(hash, bamboo->lean_x, size);
        hash = fnv1a_bytes(hash, bamboo->lean_y, size);
        hash = fnv1a_bytes(hash, bamboo->rate_x, size);
        hash = fnv1a_bytes(hash, bamboo->rate_y, size);
    }
    return hash;
}
