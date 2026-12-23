#include "grass.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "noise.h"

/* the meadow's pattern: sizes in metres, thresholds on noise that is 0.5 +- 0.16 */
#define STRETCH_M 13.0f /* tall grass here, short turf there */
#define SHORT_BELOW 0.42f
#define PATCH_M 4.5f /* bare patches */
#define PATCH_SHARE 0.6f
#define CLUMP_M 0.9f /* clumps: thicker and taller together */
#define BARE_BELOW 0.41f
#define FULL_ABOVE 0.56f
#define CLUMP_LOW 0.25f /* the clump noise that gives the shortest and the longest shoots */
#define CLUMP_HIGH 0.75f
#define LENGTH_SCATTER 0.2f /* from one tuft to the next */
#define MAX_SLOPE 1.2f      /* 50 degrees: loose soil slides off, and grass with it */
#define SLOPE_REACH_M 0.5f  /* the slope is taken over a metre */
#define MIN_COVER 24        /* of 255: below it the cell counts as bare */

/* a tuft this close to its target and this slow is put at rest: no denormals, and no last wobble */
#define STILL_LEAN_RAD 2e-4f
#define STILL_RATE_RAD_S 1e-3f

enum {
    SOW_COLS = GROUND_TILE_CELLS, /* cells sown at a time: the grid is a whole number of them */
    SWAY_CELLS = GROUND_ACTIVE_COLS * GROUND_ACTIVE_ROWS,
    SALT_STRETCH = 1, /* added to the seed: independent patterns */
    SALT_PATCH,
    SALT_CLUMP,
    SALT_LENGTH
};

typedef struct {
    float stretch[SOW_COLS], patch[SOW_COLS], clump[SOW_COLS]; /* 0..1 */
} Habitat;

/* Zoysia: culms to 0.2 m (Flora of Taiwan), 15 000 standing tillers per m^2 where it is grazed.
 * Imperata: 0.9 m in June (Kii-Oshima), up to 729 tillers per m^2 (Kuju-Aso). */
const GrassSpeciesRow GRASS_SPECIES[GRASS_SPECIES_COUNT] = {
    [GRASS_ZOYSIA] = { 0.05f, 0.20f, 15000.0f },
    [GRASS_IMPERATA] = { 0.40f, 0.90f, 700.0f },
};

static Habitat habitat_of(uint32_t seed, GroundCell west);
static void sow_cell(Grass *grass, const Terrain *terrain, GroundCell cell, const Habitat *habitat,
                     int32_t col);
static bool can_grow(const Terrain *terrain, Vec2 at);
static uint8_t length_cm_of(GrassSpecies species, float vigour);
static uint32_t sown_hash_of(const Grass *grass);
static void follow_active_rect(Grass *grass);
static void move_field(float **field, float **scratch, GroundRect from, GroundRect to);
static void step_row(const Grass *grass, int32_t iy, GroundRect rect, float dt_s);
static void sway_row(float *restrict lean_x, float *restrict lean_y, float *restrict rate_x,
                     float *restrict rate_y, const float *restrict target_x,
                     const float *restrict target_y, const uint8_t *restrict length_cm,
                     const uint8_t *restrict max_length_cm, int32_t cols, float dt_s);
static void fill(float *field, float value);
static uint64_t hash_words(uint64_t hash, const void *data, size_t bytes);
static uint32_t folded(uint64_t hash);

bool grass_init(Grass *grass, const GroundGrid *grid, uint32_t seed) {
    *grass = (Grass){ .grid = grid, .seed = seed };
    uint8_t **bytes[] = { &grass->species, &grass->cover, &grass->length_cm,
                          &grass->max_length_cm };
    for (size_t i = 0; i < sizeof bytes / sizeof bytes[0]; i++) {
        *bytes[i] = ground_field_alloc(grid, sizeof(uint8_t));
        if (!*bytes[i]) {
            goto fail;
        }
    }
    float **floats[] = { &grass->lean_x,   &grass->lean_y,   &grass->rate_x, &grass->rate_y,
                         &grass->target_x, &grass->target_y, &grass->scratch };
    for (size_t i = 0; i < sizeof floats / sizeof floats[0]; i++) {
        *floats[i] = malloc(SWAY_CELLS * sizeof(float));
        if (!*floats[i]) {
            fprintf(stderr, "grass: cannot allocate the sway of %d tufts\n", SWAY_CELLS);
            goto fail;
        }
        fill(*floats[i], 0);
    }
    grass->sown_hash = sown_hash_of(grass);
    return true;
fail:
    grass_shutdown(grass);
    return false;
}

void grass_shutdown(Grass *grass) {
    ground_field_free(grass->species);
    ground_field_free(grass->cover);
    ground_field_free(grass->length_cm);
    ground_field_free(grass->max_length_cm);
    free(grass->lean_x);
    free(grass->lean_y);
    free(grass->rate_x);
    free(grass->rate_y);
    free(grass->target_x);
    free(grass->target_y);
    free(grass->scratch);
    *grass = (Grass){ 0 };
}

void grass_sow(Grass *grass, const Terrain *terrain) {
    const GroundRect all = ground_bounds(grass->grid);
    for (int32_t iy = all.iy0; iy < all.iy1; iy++) {
        for (int32_t ix = all.ix0; ix < all.ix1; ix += SOW_COLS) {
            const Habitat habitat = habitat_of(grass->seed, (GroundCell){ ix, iy });
            for (int32_t col = 0; col < SOW_COLS; col++) {
                sow_cell(grass, terrain, (GroundCell){ ix + col, iy }, &habitat, col);
            }
        }
    }
    grass->sown_hash = sown_hash_of(grass);
    grass->is_sown = true;
}

void grass_step(Grass *grass, float dt_s) {
    if (!grass->is_sown) {
        return;
    }
    follow_active_rect(grass);
    const GroundRect rect = ground_clip(grass->grid, grass->sway_rect);
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        step_row(grass, iy, rect, dt_s);
    }
}

void grass_pluck(Grass *grass, Vec2 lean_rad) {
    fill(grass->lean_x, lean_rad.x);
    fill(grass->lean_y, lean_rad.y);
    fill(grass->rate_x, 0);
    fill(grass->rate_y, 0);
}

void grass_set_target(Grass *grass, Vec2 lean_rad) {
    fill(grass->target_x, lean_rad.x);
    fill(grass->target_y, lean_rad.y);
}

/* The four fields where the ground is awake, which is where grass changes, the hash of all of them
 * from when they were sown, and the sway. Not every field cell: they are 64 MB on a 1 km island. */
uint32_t grass_hash(const Grass *grass) {
    uint64_t hash = grass->sown_hash;
    hash = hash_words(hash, &grass->sway_rect, sizeof grass->sway_rect);
    const uint8_t *fields[] = { grass->species, grass->cover, grass->length_cm,
                                grass->max_length_cm };
    const GroundRect rect = ground_clip(grass->grid, grass->sway_rect);
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        const int32_t west = ground_index(grass->grid, rect.ix0, iy);
        for (size_t i = 0; i < sizeof fields / sizeof fields[0]; i++) {
            hash = hash_words(hash, fields[i] + west, (size_t)(rect.ix1 - rect.ix0));
        }
    }
    const float *sway[] = { grass->lean_x, grass->lean_y,   grass->rate_x,
                            grass->rate_y, grass->target_x, grass->target_y };
    for (size_t i = 0; i < sizeof sway / sizeof sway[0]; i++) {
        hash = hash_words(hash, sway[i], SWAY_CELLS * sizeof(float));
    }
    return folded(hash);
}

/* SOW_COLS cells from `west` to the east */
static Habitat habitat_of(uint32_t seed, GroundCell west) {
    Habitat habitat;
    const Vec2 at = ground_cell_centre(west);
    noise2_row(habitat.stretch, SOW_COLS,
               (NoiseRow){ at.x / STRETCH_M, at.y / STRETCH_M, GROUND_CELL_M / STRETCH_M,
                           seed + SALT_STRETCH });
    noise2_row(
        habitat.patch, SOW_COLS,
        (NoiseRow){ at.x / PATCH_M, at.y / PATCH_M, GROUND_CELL_M / PATCH_M, seed + SALT_PATCH });
    noise2_row(
        habitat.clump, SOW_COLS,
        (NoiseRow){ at.x / CLUMP_M, at.y / CLUMP_M, GROUND_CELL_M / CLUMP_M, seed + SALT_CLUMP });
    for (int32_t col = 0; col < SOW_COLS; col++) {
        habitat.patch[col] = lerpf(habitat.clump[col], habitat.patch[col], PATCH_SHARE);
    }
    return habitat;
}

static void sow_cell(Grass *grass, const Terrain *terrain, GroundCell cell, const Habitat *habitat,
                     int32_t col) {
    const int32_t i = ground_index(grass->grid, cell.ix, cell.iy);
    const float cover =
        clampf((habitat->patch[col] - BARE_BELOW) / (FULL_ABOVE - BARE_BELOW), 0, 1);
    const uint8_t cover_255 = (uint8_t)(cover * 255.0f + 0.5f);
    grass->species[i] = grass->cover[i] = grass->length_cm[i] = grass->max_length_cm[i] = 0;
    if (cover_255 < MIN_COVER || !can_grow(terrain, ground_cell_centre(cell))) {
        return;
    }
    const bool is_short = habitat->stretch[col] < SHORT_BELOW;
    const GrassSpecies species = is_short ? GRASS_ZOYSIA : GRASS_IMPERATA;
    const float clump = clampf((habitat->clump[col] - CLUMP_LOW) / (CLUMP_HIGH - CLUMP_LOW), 0, 1);
    const float scatter = hash_unit(cell.ix, cell.iy, grass->seed + SALT_LENGTH) - 0.5f;
    grass->species[i] = (uint8_t)species;
    grass->cover[i] = cover_255;
    grass->max_length_cm[i] = length_cm_of(species, clump + scatter * LENGTH_SCATTER);
    grass->length_cm[i] = grass->max_length_cm[i];
}

static bool can_grow(const Terrain *terrain, Vec2 at) {
    const float reach = SLOPE_REACH_M;
    const float east = terrain_height(terrain, at.x + reach, at.y);
    const float west = terrain_height(terrain, at.x - reach, at.y);
    const float north = terrain_height(terrain, at.x, at.y + reach);
    const float south = terrain_height(terrain, at.x, at.y - reach);
    const Vec2 slope = { (east - west) / (2 * reach), (north - south) / (2 * reach) };
    return terrain_height(terrain, at.x, at.y) >= 0 &&
           vec2_dot(slope, slope) < MAX_SLOPE * MAX_SLOPE;
}

static uint8_t length_cm_of(GrassSpecies species, float vigour) {
    const GrassSpeciesRow *row = &GRASS_SPECIES[species];
    const float length_m = lerpf(row->min_length_m, row->max_length_m, clampf(vigour, 0, 1));
    return (uint8_t)(length_m / GRASS_M_PER_CM + 0.5f);
}

static uint32_t sown_hash_of(const Grass *grass) {
    const size_t cells = (size_t)grass->grid->cols * (size_t)grass->grid->rows;
    uint64_t hash = hash_words(0, grass->species, cells);
    hash = hash_words(hash, grass->cover, cells);
    hash = hash_words(hash, grass->length_cm, cells);
    return folded(hash_words(hash, grass->max_length_cm, cells));
}

/* Tufts that stay in the rect keep their motion; the ones that come in are at rest. It copies
 * 1 MB when the hero has walked 4 m and nothing in every other step. */
static void follow_active_rect(Grass *grass) {
    const GroundRect from = grass->sway_rect, to = grass->grid->active;
    if (from.ix0 == to.ix0 && from.iy0 == to.iy0 && from.ix1 == to.ix1) {
        return;
    }
    float **fields[] = { &grass->lean_x, &grass->lean_y,   &grass->rate_x,
                         &grass->rate_y, &grass->target_x, &grass->target_y };
    for (size_t i = 0; i < sizeof fields / sizeof fields[0]; i++) {
        move_field(fields[i], &grass->scratch, from, to);
    }
    grass->sway_rect = to;
}

/* builds the moved field in the scratch, then swaps the two */
static void move_field(float **field, float **scratch, GroundRect from, GroundRect to) {
    const GroundRect kept = ground_rect_intersect(from, to);
    float *moved = *scratch;
    fill(moved, 0);
    if (kept.ix0 < kept.ix1) {
        for (int32_t iy = kept.iy0; iy < kept.iy1; iy++) {
            memcpy(moved + (iy - to.iy0) * GROUND_ACTIVE_COLS + (kept.ix0 - to.ix0),
                   *field + (iy - from.iy0) * GROUND_ACTIVE_COLS + (kept.ix0 - from.ix0),
                   (size_t)(kept.ix1 - kept.ix0) * sizeof *moved);
        }
    }
    *scratch = *field;
    *field = moved;
}

static void step_row(const Grass *grass, int32_t iy, GroundRect rect, float dt_s) {
    const int32_t stored = ground_index(grass->grid, rect.ix0, iy);
    const int32_t awake = grass_sway_index(grass, (GroundCell){ rect.ix0, iy });
    sway_row(grass->lean_x + awake, grass->lean_y + awake, grass->rate_x + awake,
             grass->rate_y + awake, grass->target_x + awake, grass->target_y + awake,
             grass->length_cm + stored, grass->max_length_cm + stored, rect.ix1 - rect.ix0, dt_s);
}

/* Semi-implicit Euler, the damping taken at the middle of the step: one step shrinks the swing by
 * (1 - h) / (1 + h), h = damping * w * dt, against exp(-2 h) exactly (0.5 % off at 6 Hz).
 * A tuft that reaches the ground stops there: the lean is mirrored back inside the limit.
 * PERF: grass_step 0.55 -> 0.12 ms vectorised (make bench, 49k tufts, 2026-12-23), which gcc does
 * only with the fields as restrict parameters, not out of a struct, and with -fno-trapping-math. */
static void sway_row(float *restrict lean_x, float *restrict lean_y, float *restrict rate_x,
                     float *restrict rate_y, const float *restrict target_x,
                     const float *restrict target_y, const uint8_t *restrict length_cm,
                     const uint8_t *restrict max_length_cm, int32_t cols, float dt_s) {
    const float limit_sq = GRASS_MAX_LEAN_RAD * GRASS_MAX_LEAN_RAD;
    for (int32_t col = 0; col < cols; col++) {
        const float w = grass_frequency_rad_s((float)length_cm[col] * GRASS_M_PER_CM,
                                              (float)max_length_cm[col] * GRASS_M_PER_CM);
        const float h = GRASS_DAMPING * w * dt_s, slowed = 1.0f / (1.0f + h);
        const float keep = (1.0f - h) * slowed, pull = w * w * dt_s * slowed;
        const float to_x = target_x[col], to_y = target_y[col];
        const float vx = rate_x[col] * keep - (lean_x[col] - to_x) * pull;
        const float vy = rate_y[col] * keep - (lean_y[col] - to_y) * pull;
        const float x = lean_x[col] + vx * dt_s, y = lean_y[col] + vy * dt_s;
        const float lean_sq = x * x + y * y;
        const float mirror = lean_sq > limit_sq ? limit_sq / lean_sq : 1.0f;
        const float goes_on = lean_sq > limit_sq ? 0.0f : 1.0f;
        const float left_x = x - to_x, left_y = y - to_y;
        /* both below 0 once the tuft is as good as at rest */
        const float left = left_x * left_x + left_y * left_y - STILL_LEAN_RAD * STILL_LEAN_RAD;
        const float speed = vx * vx + vy * vy - STILL_RATE_RAD_S * STILL_RATE_RAD_S;
        const float unrest = left > speed ? left : speed;
        lean_x[col] = unrest < 0.0f ? to_x : x * mirror;
        lean_y[col] = unrest < 0.0f ? to_y : y * mirror;
        rate_x[col] = unrest < 0.0f ? 0.0f : vx * goes_on;
        rate_y[col] = unrest < 0.0f ? 0.0f : vy * goes_on;
    }
}

static void fill(float *field, float value) {
    for (int32_t i = 0; i < SWAY_CELLS; i++) {
        field[i] = value;
    }
}

/* FNV-1a over 8 bytes at a time; bytes is a multiple of 8.
 * PERF: 1 MB a call in grass_hash; byte by byte it takes 8 times as long. */
static uint64_t hash_words(uint64_t hash, const void *data, size_t bytes) {
    const uint64_t prime = 1099511628211u;
    const uint8_t *at = data;
    for (size_t i = 0; i < bytes; i += sizeof hash) {
        uint64_t word;
        memcpy(&word, at + i, sizeof word);
        hash = (hash ^ word) * prime;
        hash ^= hash >> 32; /* the multiply only carries upwards */
    }
    return hash;
}

static uint32_t folded(uint64_t hash) {
    return (uint32_t)(hash ^ (hash >> 32));
}
