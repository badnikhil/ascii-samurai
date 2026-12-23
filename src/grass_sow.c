#include "grass_sow.h"

#include "ground_material.h"
#include "hash.h"
#include "noise.h"

/* where grass can grow at all: not on what ground_material_at calls sand or rock, and in each kind
 * of country as BIOME_DENSITY says */
#define PLAIN_M 1.5f /* from here on the salt does not matter any more */
#define STEEP_SLOPE 0.4f
#define BROOK_ROOT_M 45.0f   /* root of the area that drains through a place: water now and then */
#define STREAM_ROOT_M 70.0f  /* half a hectare: always water, a bed of stones */
#define HEIGHTS_FROM_M 12.0f /* the ridge: wind and thin soil */
#define HEIGHTS_M 40.0f
#define HEIGHTS_GROWTH 0.7f
/* and how tall */
#define MOIST_FROM_ROOT_M 4.0f
#define MOIST_ROOT_M 30.0f
#define MOIST_TALLER 0.08f /* added to the noise that chooses between tall and short */
#define HEIGHTS_SHORTER 0.25f

/* the meadow's pattern: sizes in metres, thresholds on noise that is 0.5 +- 0.16 */
#define STRETCH_M 13.0f /* tall grass here, short turf there */
#define SHORT_BELOW 0.42f
#define PATCH_M 4.5f /* bare patches */
#define PATCH_SHARE 0.6f
#define CLUMP_M 0.9f /* clumps: thicker and taller together */
#define BARE_BELOW 0.36f
#define FULL_ABOVE 0.52f
#define POOR_GROUND 0.35f /* what ground without any growth takes from the patches' noise */
#define CLUMP_LOW 0.25f   /* the clump noise that gives the shortest and the longest shoots */
#define CLUMP_HIGH 0.75f
#define LENGTH_SCATTER 0.2f /* from one tuft to the next */
#define MIN_COVER 24        /* of 255: below it the cell counts as bare */

enum {
    SOW_COLS = GROUND_TILE_CELLS, /* cells sown at a time: the grid is a whole number of them */
    SALT_STRETCH = 1,             /* added to the seed: independent patterns */
    SALT_PATCH,
    SALT_CLUMP,
    SALT_LENGTH,
    SALT_BORDER
};

typedef struct {
    float growth; /* 0 nothing grows .. 1 as well as it can */
    float taller; /* moist hollows above 0, windy heights below */
} Site;

typedef struct { /* one for each of SOW_COLS cells */
    Site site[SOW_COLS];
    float stretch[SOW_COLS], patch[SOW_COLS], clump[SOW_COLS]; /* noise, 0..1 */
} Habitat;

static Site site_at(MappedLand land, Vec2 at, Biome biome);
static float ramp(float v, float from, float to);
static bool lay_sites(Habitat *habitat, const Grass *grass, MappedLand land, GroundCell west);
static void lay_pattern(Habitat *habitat, uint32_t seed, GroundCell west);
static void sow_cell(Grass *grass, GroundCell cell, const Habitat *habitat, int32_t col);
static uint8_t length_cm_of(GrassSpecies species, float vigour);

void grass_sow(Grass *grass, MappedLand land) {
    const GroundRect all = ground_bounds(grass->grid);
    for (int32_t iy = all.iy0; iy < all.iy1; iy++) {
        for (int32_t ix = all.ix0; ix < all.ix1; ix += SOW_COLS) {
            Habitat habitat;
            const bool can_grow = lay_sites(&habitat, grass, land, (GroundCell){ ix, iy });
            if (can_grow) { /* not in the sea, which is half of the map */
                lay_pattern(&habitat, grass->seed, (GroundCell){ ix, iy });
            }
            for (int32_t col = 0; col < SOW_COLS; col++) {
                sow_cell(grass, (GroundCell){ ix + col, iy }, can_grow ? &habitat : NULL, col);
            }
        }
    }
    grass_fields_changed(grass);
    grass->is_sown = true;
}

void grass_clear(Grass *grass, Vec2 min, Vec2 max) {
    const GroundRect rect = ground_prepare_write(grass->grid, ground_rect_covering(min, max));
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            grass_make_bare(grass, ground_index(grass->grid, ix, iy));
        }
    }
    grass_fields_changed(grass);
}

/* THE RULE: how well grass grows at a place, from its height, its slope, the water that comes by
 * and the kind of country. Everything else here is pattern. */
static Site site_at(MappedLand land, Vec2 at, Biome biome) {
    const Terrain *t = land.terrain;
    const BiomeDensity *density = &BIOME_DENSITY[biome];
    const TerrainSample ground = terrain_sample(t, at.x, at.y);
    const float height_m = (float)ground.height_m, above_sea_m = height_m - t->sea_level_m;
    const bool is_marsh = biome == BIOME_WETLAND; /* low, but behind the beach: no salt */
    if (above_sea_m < (is_marsh ? GROUND_WET_SAND_M : GROUND_SHORE_M)) {
        return (Site){ 0, 0 };
    }
    const float slope = vec2_len((Vec2){ ground.slope_x, ground.slope_y });
    const float drained_root_m = sqrtf(terrain_catchment_m2(t, at.x, at.y));
    const float heights = ramp(height_m, HEIGHTS_FROM_M, HEIGHTS_M);
    const float moist = ramp(drained_root_m, MOIST_FROM_ROOT_M, MOIST_ROOT_M);
    const float growth =
        density->grass_growth * (is_marsh ? 1 : ramp(above_sea_m, GROUND_SHORE_M, PLAIN_M)) *
        (1 - ramp(slope, STEEP_SLOPE, GROUND_ROCK_SLOPE)) *
        (1 - ramp(drained_root_m, BROOK_ROOT_M, STREAM_ROOT_M)) * lerpf(1, HEIGHTS_GROWTH, heights);
    return (Site){ growth,
                   moist * MOIST_TALLER - heights * HEIGHTS_SHORTER + density->grass_taller };
}

/* 0 up to from, 1 from to on */
static float ramp(float v, float from, float to) {
    return clampf((v - from) / (to - from), 0, 1);
}

/* false when nothing grows at any of the cells */
static bool lay_sites(Habitat *habitat, const Grass *grass, MappedLand land, GroundCell west) {
    float best = 0;
    for (int32_t col = 0; col < SOW_COLS; col++) {
        const GroundCell cell = { west.ix + col, west.iy };
        const Vec2 at = ground_cell_centre(cell);
        const uint32_t bits = hash2_u32(cell.ix, cell.iy, grass->seed + SALT_BORDER);
        habitat->site[col] = site_at(land, at, biomes_spot(land.biomes, at, bits));
        best = habitat->site[col].growth > best ? habitat->site[col].growth : best;
    }
    return best > 0;
}

static void lay_pattern(Habitat *habitat, uint32_t seed, GroundCell west) {
    const Vec2 at = ground_cell_centre(west);
    noise2_row(habitat->stretch, SOW_COLS,
               (NoiseRow){ at.x / STRETCH_M, at.y / STRETCH_M, GROUND_CELL_M / STRETCH_M,
                           seed + SALT_STRETCH });
    noise2_row(
        habitat->patch, SOW_COLS,
        (NoiseRow){ at.x / PATCH_M, at.y / PATCH_M, GROUND_CELL_M / PATCH_M, seed + SALT_PATCH });
    noise2_row(
        habitat->clump, SOW_COLS,
        (NoiseRow){ at.x / CLUMP_M, at.y / CLUMP_M, GROUND_CELL_M / CLUMP_M, seed + SALT_CLUMP });
}

/* habitat: NULL where nothing grows */
static void sow_cell(Grass *grass, GroundCell cell, const Habitat *habitat, int32_t col) {
    const int32_t i = ground_index(grass->grid, cell.ix, cell.iy);
    grass_make_bare(grass, i);
    if (!habitat || habitat->site[col].growth <= 0) {
        return;
    }
    const float patch = lerpf(habitat->clump[col], habitat->patch[col], PATCH_SHARE) -
                        (1 - habitat->site[col].growth) * POOR_GROUND;
    const uint8_t cover = (uint8_t)(ramp(patch, BARE_BELOW, FULL_ABOVE) * 255.0f + 0.5f);
    if (cover < MIN_COVER) {
        return;
    }
    const bool is_short = habitat->stretch[col] + habitat->site[col].taller < SHORT_BELOW;
    const GrassSpecies species = is_short ? GRASS_ZOYSIA : GRASS_IMPERATA;
    const float clump = ramp(habitat->clump[col], CLUMP_LOW, CLUMP_HIGH);
    const float scatter = hash_unit(cell.ix, cell.iy, grass->seed + SALT_LENGTH) - 0.5f;
    grass->species[i] = (uint8_t)species;
    grass->cover[i] = cover;
    grass->max_length_cm[i] = length_cm_of(species, clump + scatter * LENGTH_SCATTER);
    grass->length_cm[i] = grass->max_length_cm[i];
}

static uint8_t length_cm_of(GrassSpecies species, float vigour) {
    const GrassSpeciesRow *row = &GRASS_SPECIES[species];
    const float length_m = lerpf(row->min_length_m, row->max_length_m, clampf(vigour, 0, 1));
    return (uint8_t)(length_m / GRASS_M_PER_CM + 0.5f);
}
