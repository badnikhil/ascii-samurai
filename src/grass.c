#include "grass.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "grass_bodies.h"
#include "grass_growth.h"
#include "grass_wind.h"

/* PERF: built twice, the loader takes the AVX2 copy where the CPU has it; the bits are the same.
 * grass_step 0.125 -> 0.062 ms (make bench, 2026-12-23) */
#define ROW_CLONES __attribute__((target_clones("avx2", "default")))

/* a tuft this close to its target and this slow is put at rest: no denormals, and no last wobble */
#define STILL_LEAN_RAD 2e-4f
#define STILL_RATE_RAD_S 1e-3f

enum { SWAY_CELLS = GROUND_ACTIVE_COLS * GROUND_ACTIVE_ROWS };

/* Zoysia: culms to 0.2 m (Flora of Taiwan), 15 000 shoots in turf that is often cut. Imperata:
 * 0.9 m in June (Kii-Oshima), up to 729 shoots (Kuju). The sections are leaves with their sheaths,
 * estimated: 3 mm wide and 0.2 mm thick, 10 mm and 0.3 mm. */
const GrassSpeciesRow GRASS_SPECIES[GRASS_SPECIES_COUNT] = {
    [GRASS_ZOYSIA] = { 0.05f, 0.20f, 15000, 0.6e-6f },
    [GRASS_IMPERATA] = { 0.40f, 0.90f, 700, 3e-6f },
};

static void move_field(float **field, float **scratch, GroundRect from, GroundRect to);
static void step_row(const Grass *grass, int32_t iy, GroundRect rect, float dt_s);
static void sway_row(float *restrict lean_x, float *restrict lean_y, float *restrict rate_x,
                     float *restrict rate_y, const float *restrict target_x,
                     const float *restrict target_y, const float *restrict air_mps,
                     const uint8_t *restrict length_cm, const uint8_t *restrict max_length_cm,
                     int32_t cols, float dt_s);
static void fill(float *field, float value);
static uint64_t hash_treads(uint64_t hash, const Grass *grass);
static uint64_t hash_words(uint64_t hash, const void *data, size_t bytes);
static uint32_t folded(uint64_t hash);

bool grass_init(Grass *grass, GroundGrid *grid, uint32_t seed) {
    *grass = (Grass){ .grid = grid, .seed = seed };
    uint8_t **bytes[] = { &grass->species,       &grass->cover, &grass->length_cm,
                          &grass->max_length_cm, &grass->lying, &grass->lying_way,
                          &grass->wear };
    for (size_t i = 0; i < sizeof bytes / sizeof bytes[0]; i++) {
        *bytes[i] = ground_field_alloc(grid, sizeof(uint8_t));
        if (!*bytes[i]) {
            goto fail;
        }
    }
    float **floats[] = { &grass->lean_x,   &grass->lean_y,   &grass->rate_x,  &grass->rate_y,
                         &grass->target_x, &grass->target_y, &grass->air_mps, &grass->scratch };
    for (size_t i = 0; i < sizeof floats / sizeof floats[0]; i++) {
        *floats[i] = malloc(SWAY_CELLS * sizeof(float));
        if (!*floats[i]) {
            fprintf(stderr, "grass: cannot allocate the sway of %d tufts\n", SWAY_CELLS);
            goto fail;
        }
        fill(*floats[i], 0);
    }
    grass->eddies = malloc(sizeof(GrassEddies));
    grass->trodden = calloc(SWAY_CELLS, sizeof *grass->trodden);
    if (!grass->eddies || !grass->trodden) {
        fprintf(stderr, "grass: cannot allocate the eddies and the marks of treads\n");
        goto fail;
    }
    grass_eddies_init(grass->eddies, seed);
    if (!ground_layer_register(grid, (GroundLayer){ "trail", grass, grass_trail_catch_up }) ||
        !ground_layer_register(grid, (GroundLayer){ "growth", grass, grass_growth_catch_up })) {
        goto fail;
    }
    grass_fields_changed(grass);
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
    ground_field_free(grass->lying);
    ground_field_free(grass->lying_way);
    ground_field_free(grass->wear);
    free(grass->lean_x);
    free(grass->lean_y);
    free(grass->rate_x);
    free(grass->rate_y);
    free(grass->target_x);
    free(grass->target_y);
    free(grass->air_mps);
    free(grass->trodden);
    free(grass->scratch);
    free(grass->eddies);
    *grass = (Grass){ 0 };
}

void grass_fields_changed(Grass *grass) {
    const size_t cells = (size_t)grass->grid->cols * (size_t)grass->grid->rows;
    uint64_t hash = hash_words(0, grass->species, cells);
    hash = hash_words(hash, grass->cover, cells);
    hash = hash_words(hash, grass->length_cm, cells);
    grass->fields_hash = folded(hash_words(hash, grass->max_length_cm, cells));
}

/* Tufts that stay in the rect keep their motion; the ones that come in are at rest. The air is left
 * where it is: the wind writes it anew before the next grass_step. It copies 1 MB when the hero has
 * walked 4 m and nothing in every other step. */
void grass_follow_ground(Grass *grass) {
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

void grass_step(Grass *grass, float dt_s) {
    if (!grass->is_sown) {
        return;
    }
    grass_follow_ground(grass);
    const GroundRect rect = ground_clip(grass->grid, grass->sway_rect);
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        step_row(grass, iy, rect, dt_s);
    }
}

/* The fields where the ground is awake, which is where grass changes, the hash of what was sown
 * everywhere and of every tread since, and the sway. Not every field cell: they are 64 MB on a 1 km
 * island. */
uint32_t grass_hash(const Grass *grass) {
    uint64_t hash = (uint64_t)grass->fields_hash << 32 | grass->trail_hash;
    hash = hash_treads(hash, grass);
    hash = hash_words(hash, &grass->sway_rect, sizeof grass->sway_rect);
    const uint8_t *fields[] = { grass->species,       grass->cover, grass->length_cm,
                                grass->max_length_cm, grass->lying, grass->lying_way,
                                grass->wear };
    const GroundRect rect = ground_clip(grass->grid, grass->sway_rect);
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        const int32_t west = ground_index(grass->grid, rect.ix0, iy);
        for (size_t i = 0; i < sizeof fields / sizeof fields[0]; i++) {
            hash = hash_words(hash, fields[i] + west, (size_t)(rect.ix1 - rect.ix0));
        }
    }
    const float *sway[] = { grass->lean_x,   grass->lean_y,   grass->rate_x, grass->rate_y,
                            grass->target_x, grass->target_y, grass->air_mps };
    for (size_t i = 0; i < sizeof sway / sizeof sway[0]; i++) {
        hash = hash_words(hash, sway[i], SWAY_CELLS * sizeof(float));
    }
    return folded(hash);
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
             grass->air_mps + awake, grass->length_cm + stored, grass->max_length_cm + stored,
             rect.ix1 - rect.ix0, dt_s);
}

/* Semi-implicit Euler, the damping taken at the middle of the step: one step shrinks the swing by
 * (1 - h) / (1 + h), h = loss * dt, loss = damping * w, against exp(-2 h) exactly (0.5 % off at
 * 6 Hz).
 * A tuft that reaches the ground stops there: the lean is mirrored back inside the limit.
 * PERF: grass_step 0.55 -> 0.12 ms vectorised (make bench, 49k tufts, 2026-12-23), which gcc does
 * only with the fields as restrict parameters, not out of a struct, and with -fno-trapping-math. */
ROW_CLONES static void sway_row(float *restrict lean_x, float *restrict lean_y,
                                float *restrict rate_x, float *restrict rate_y,
                                const float *restrict target_x, const float *restrict target_y,
                                const float *restrict air_mps, const uint8_t *restrict length_cm,
                                const uint8_t *restrict max_length_cm, int32_t cols, float dt_s) {
    const float limit_sq = GRASS_MAX_LEAN_RAD * GRASS_MAX_LEAN_RAD;
    for (int32_t col = 0; col < cols; col++) {
        const float w = grass_frequency_rad_s((float)length_cm[col] * GRASS_M_PER_CM,
                                              (float)max_length_cm[col] * GRASS_M_PER_CM);
        const float rate_sq = rate_x[col] * rate_x[col] + rate_y[col] * rate_y[col];
        const float wide = GRASS_DRAG_PER_RAD * sqrtf(rate_sq), narrow = GRASS_DAMPING * w;
        const float loss =
            (wide > narrow ? wide : narrow) + GRASS_DAMPING_PER_MPS * air_mps[col] * w;
        const float h = loss * dt_s, slowed = 1.0f / (1.0f + h);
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

/* What the next step asks of the treads that go on: how much of a cell each has worn already. The
 * rounding of its wear comes from the step. */
static uint64_t hash_treads(uint64_t hash, const Grass *grass) {
    const uint64_t step = grass->step;
    hash = hash_words(hash, &step, sizeof step);
    for (int32_t i = 0; i < SWAY_CELLS; i++) {
        const GrassTrodden *t = &grass->trodden[i];
        if (t->step != 0 && grass->step - t->step <= 1) {
            const uint32_t words[] = { (uint32_t)i, t->from_step, t->step, 0 };
            const float covered[] = { t->covered, 0 }; /* hash_words takes 8 bytes at a time */
            hash = hash_words(hash, words, sizeof words);
            hash = hash_words(hash, covered, sizeof covered);
        }
    }
    return hash;
}

static uint32_t folded(uint64_t hash) {
    return (uint32_t)(hash ^ (hash >> 32));
}
