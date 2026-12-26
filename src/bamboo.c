#include "bamboo.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bamboo_fall.h"
#include "fnv.h"
#include "hash.h"
#include "noise.h"
#include "physics_constants.h"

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
#define SHOOT_SOLID_M 0.4f  /* she steps over the lower ones; estimated */
/* moso sends its shoots up in spring: April to June */
#define SHOOTS_FIRST_DAY 91
#define SHOOTS_LAST_DAY 181
#define KNOWS_M 1.6f /* neighbours farther apart than this cannot meet */
#define NEAR_PER_CULM 12

typedef struct {
    Bamboo *bamboo;
    MappedLand land;
    Colliders *colliders;
    uint32_t seed;
} Planting;

static bool reserve(Bamboo *bamboo, const Biomes *map);
static void plant_tile(const Planting *planting, int32_t tile_x, int32_t tile_y);
static bool is_clear(const Biomes *map, Vec2 at_m);
static float group_at(Vec2 at_m, uint32_t seed);
static float edge_at(const Biomes *map, Vec2 at_m);
static ColliderId make_solid(const BambooCulm *culm, Colliders *colliders);
static void add_culm(const Planting *planting, Vec2 at_m, float edge, uint32_t bits);
static void add_shoot(const Planting *planting, Vec2 at_m, uint32_t bits);
static void append(Bamboo *bamboo, const BambooCulm *culm);
static void drop_leaves(Bamboo *bamboo, const BambooCulm *culm);
static void set_moving(Bamboo *bamboo, int32_t culm, Vec2 rest);
static void find_neighbours(Bamboo *bamboo);
static int32_t neighbours_of(const Bamboo *bamboo, int32_t culm, int32_t *out);
static uint32_t planted_hash_of(const Bamboo *bamboo);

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
    bamboo_settle(bamboo);
    return true;
}

void bamboo_settle(Bamboo *bamboo) {
    find_neighbours(bamboo);
    bamboo->planted_hash = planted_hash_of(bamboo);
}

/* Behind the others of its tile: all that come later in memory move on by one. */
bool bamboo_add(Bamboo *bamboo, const BambooCulm *culm, Vec2 rest, Colliders *colliders) {
    const int32_t x = floor_to_i32(culm->x_m / BAMBOO_TILE_M);
    const int32_t y = floor_to_i32(culm->y_m / BAMBOO_TILE_M);
    const int32_t count = bamboo->count, tiles = bamboo->tiles_x * bamboo->tiles_y;
    if (count == BAMBOO_MAX || x < 0 || y < 0 || x >= bamboo->tiles_x || y >= bamboo->tiles_y) {
        return false;
    }
    const int32_t tile = x + y * bamboo->tiles_x, to = bamboo->first[tile + 1];
    float *const FIELDS[] = { bamboo->lean_x, bamboo->lean_y, bamboo->rate_x,
                              bamboo->rate_y, bamboo->rest_x, bamboo->rest_y,
                              bamboo->spring, bamboo->push,   bamboo->mobility };
    append(bamboo, culm);
    set_moving(bamboo, count, rest);
    BambooCulm last = bamboo->culms[count];
    last.collider = make_solid(culm, colliders);
    memmove(&bamboo->culms[to + 1], &bamboo->culms[to], (size_t)(count - to) * sizeof last);
    bamboo->culms[to] = last;
    for (size_t i = 0; i < sizeof FIELDS / sizeof FIELDS[0]; i++) {
        const float value = FIELDS[i][count];
        memmove(&FIELDS[i][to + 1], &FIELDS[i][to], (size_t)(count - to) * sizeof value);
        FIELDS[i][to] = value;
    }
    for (int32_t i = tile + 1; i <= tiles; i++) {
        bamboo->first[i]++;
    }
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
    culm.collider = make_solid(&culm, planting->colliders);
    append(planting->bamboo, &culm);
}

/* up to the middle of its leaves */
static ColliderId make_solid(const BambooCulm *culm, Colliders *colliders) {
    const Shape shape = shape_post((Vec3){ culm->x_m, culm->y_m, culm->ground_m - culm->radius_m },
                                   culm->radius_m, culm->height_m * (culm->leaf_from + 1) / 2);
    return colliders_add(colliders, &shape, &SURFACE_BAMBOO);
}

/* as thick as it will be when it is grown; it stands there from bamboo_set_day on */
static void add_shoot(const Planting *planting, Vec2 at_m, uint32_t bits) {
    BambooCulm shoot = { .x_m = at_m.x, .y_m = at_m.y, .seed = bits };
    shoot.radius_m = 0.5f * lerpf(0.08f, 0.14f, part_of(bits, 4));
    shoot.height_m = lerpf(0.2f, 1.5f, part_of(bits, 5) * part_of(bits, 6));
    shoot.leaf_from = 1;
    shoot.ground_m = terrain_height(planting->land.terrain, at_m.x, at_m.y);
    shoot.collider = COLLIDER_NONE;
    append(planting->bamboo, &shoot);
}

static void append(Bamboo *bamboo, const BambooCulm *culm) {
    if (bamboo->count == BAMBOO_MAX) {
        return;
    }
    bamboo->culms[bamboo->count] = *culm;
    const float way = TAU_F * part_of(culm->seed, 8), part = part_of(culm->seed, 9);
    float rest_rad = bamboo_is_shoot(culm) ? 0 : lerpf(0.12f, 0.75f, part * part);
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
    if (!bamboo_is_shoot(of)) { /* a shoot stands stiff: no push, no spring */
        const BambooBeam beam = bamboo_beam(of->height_m, of->radius_m, of->leaf_from);
        bamboo->spring[culm] = beam.spring_per_s2;
        bamboo->push[culm] = beam.push;
        bamboo->mobility[culm] = 1 / beam.inertia_kgm2;
    }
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

void bamboo_set_day(Bamboo *bamboo, Colliders *colliders, int32_t day_of_year) {
    const bool stand = day_of_year >= SHOOTS_FIRST_DAY && day_of_year <= SHOOTS_LAST_DAY;
    if (stand == bamboo->shoots_stand) {
        return;
    }
    bamboo->shoots_stand = stand;
    for (int32_t i = 0; i < bamboo->count; i++) {
        BambooCulm *culm = &bamboo->culms[i];
        if (!bamboo_is_shoot(culm) || culm->height_m < SHOOT_SOLID_M || culm->cut_m > 0) {
            continue;
        }
        if (stand) {
            culm->collider = make_solid(culm, colliders);
        } else if (culm->collider != COLLIDER_NONE) {
            colliders_remove(colliders, culm->collider);
            culm->collider = COLLIDER_NONE;
        }
    }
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
    hash = fnv1a_bytes(hash, &bamboo->cuts_hash, sizeof bamboo->cuts_hash);
    hash = bamboo_parts_hash(bamboo, hash);
    if (bamboo->count > 0) {
        hash = fnv1a_bytes(hash, bamboo->lean_x, size);
        hash = fnv1a_bytes(hash, bamboo->lean_y, size);
        hash = fnv1a_bytes(hash, bamboo->rate_x, size);
        hash = fnv1a_bytes(hash, bamboo->rate_y, size);
    }
    return hash;
}
