#include "ground_look.h"

#include <math.h>
#include <string.h>

#include "hash.h"
#include "noise.h"

/* PERF: the loops over a row are built twice, as in noise.c */
#define ROW_CLONES __attribute__((target_clones("avx2", "default")))

/* The light on a slope, until each cell has its own: from the south, and half as much from the
 * west. A stop is twice the light. */
#define WEST_LIGHT 0.5f
#define SLOPE_STOPS 2.4f /* that a slope gains or loses at most */

/* Sizes in metres, right for this zoom and closer. Further out a pattern is drawn two, four ..
 * times as large, or its details would be smaller than a cell. */
#define FINE_M_PER_COL (1 / 8.0f)
#define RIPPLE_M_PER_COL (1 / 16.0f) /* ripples and crumbs are finer than the rest */
#define BROAD_M 1.9f                 /* the noise that bends the ripples and frays the borders */
#define BLOCK_M 1.3f                 /* blocks of rock */
#define RIPPLE_M 0.5f
#define RIPPLE_SLANT 0.18f /* metres north per metre east */
#define RIPPLE_BEND 3.2f   /* ripples that lie between the lowest and the highest broad noise */
#define CONTOUR_M 0.5f     /* from one height line to the next */
#define MAP_CONTOUR_M 10.0f
#define CONTOUR_SLOPE 0.12f /* on earth that is more level they mean nothing */
#define ROCK_CONTOUR 4.0f   /* times as far apart on rock, which is steep */
#define HUMP_SHADES 7.0f    /* for a rise of 1 of the noise in a block's length */
#define HUMP_SHADES_MOST 12.0f
#define CRACKS_BELOW 0.5f /* of the noise of the ledges */

/* how far the borders between materials wander with the broad noise and scatter from cell to cell
 */
#define FRAY_M 0.35f
#define SCATTER_M 0.05f
#define FRAY_SLOPE 0.5f
#define SCATTER_SLOPE 0.1f
#define BED_NARROWEST 0.6f /* parts of the stream's root */
#define BED_FRAY 0.8f
#define BED_SCATTER 0.3f

/* parts of 0 .. 1, thresholds on noise that is 0.5 +- 0.16 */
#define CRUMBS_FROM 0.3f
#define CRUMBS_MIN 0.04f
#define CRUMBS_MAX 0.35f
#define LITTER_SHARE 0.25f
#define PEBBLE_SHARE 0.0015f
#define FLAT_SAND_ABOVE 0.6f
#define GRAIN_SHARE 0.024f
#define DIM_GRAIN_SHARE 0.055f
#define SHELL_SHARE 0.02f
#define SHEEN_SHARE 0.1f
#define LICHEN_SHARE 0.024f
#define CONTOURS_ABOVE 0.42f

/* the cut: how thick the soil lies on the rock, on average, and how much that wanders */
#define TOPSOIL_M 0.3f
#define TOPSOIL_FRAY_M 0.6f
#define TOPSOIL_SHADES 5       /* it is darker than the soil below */
#define SOIL_FRAY 1.5f         /* of its thickness */
#define SHADES_PER_DEEP_M 8.0f /* it gets darker downwards */
#define WATER_TABLE_M 0.1f     /* above the sea: sand below it is wet */

#define WAVE_LOOP_S 64
#define SWASH_M 0.04f /* the edge of the sea rises and falls by this */
#define TIDAL_UNITS_PER_M 4096.0f
#define TIDAL_HEIGHT_BITS 16 /* of a tidal code; above them the shade it has when dry .. */
#define TIDAL_NOISE_SHIFT 22 /* .. and the noise, in 8 bits */
#define TIDAL_NOISE_MAX 255.0f
#define SEA_SHADES_PER_M 8.0f
#define SWAY_SHADES 2.5f /* by which the light in the water moves up and down */
#define FOAM_M 0.022f    /* water shallower than this */
#define SURF_M 0.05f
#define EDGE_M 0.10f

enum { SALT_BROAD = 0x67726f31, SALT_LEDGES, SALT_CLEFTS, SALT_GRAIN };

#define RIPPLE_STEPS 8
#define CRUMB_KINDS 6
#define LITTER_KINDS 7
#define PLAIN_SUBSOIL (1 << 5 | 1 << 6) /* its marks that are only another paper */

/* the bits of a CutCode */
#define CUT_WET_SAND_SHIFT 4 /* after the 4 bits of the rock's mark */
#define CUT_GRAIN_SHIFT 6
#define CUT_PEBBLES_SHIFT 7
#define CUT_EARTH_SHIFT 10
#define CUT_SUBSOIL_SHIFT 13
#define CUT_NOISE_SHIFT 16
#define CUT_NOISE_MAX 1023.0f
#define CUT_SCATTER_SHIFT 26
#define CUT_SCATTER_STEPS 64
#define GLINT_STEPS 2 /* of the scatter: that share of the water glints */

/* Two noises make the relief of rock: ledges, and what stands across them. On the ground they are
 * about as long as they are wide; the cut shows a wall, with clefts that run down. */
static const Vec2 GROUND_BLOCKS_M[2] = { { BLOCK_M * 1.5f, BLOCK_M * 0.9f },
                                         { BLOCK_M * 0.7f, BLOCK_M * 0.6f } };
static const Vec2 CUT_BLOCKS_M[2] = { { BLOCK_M * 1.7f, BLOCK_M * 0.6f },
                                      { BLOCK_M * 0.5f, BLOCK_M * 1.5f } };

typedef struct {     /* what the marks of a material need to know of a cell */
    Vec2 at;         /* metres, over how much the patterns are enlarged */
    float broad;     /* noise, 0..1 */
    uint32_t chance; /* random bits */
} Spot;

typedef struct { /* a span of cells, field by field */
    float broad[GROUND_LOOK_COLS], scatter[GROUND_LOOK_COLS];
    float to_north[GROUND_LOOK_COLS], to_east[GROUND_LOOK_COLS]; /* rise over run */
    float slope[GROUND_LOOK_COLS]; /* the steepest way, over a metre at least */
    uint32_t chance[GROUND_LOOK_COLS];
    float above_sea_m[GROUND_LOOK_COLS]; /* frayed */
    int32_t material[GROUND_LOOK_COLS], shade[GROUND_LOOK_COLS];
    int32_t shows_soil[GROUND_LOOK_COLS]; /* else the map has no say */
    LookCode tidal[GROUND_LOOK_COLS];     /* 0: dry at any time */
} Places;

static float pattern_scale(const LookLattice *lattice, float finest_m_per_col);
static void lay_noise(Places *places, const LookLattice *lattice, LookSpan span);
static void judge_places(Places *restrict places, const LookLattice *lattice, float sea_level_m,
                         LookSpan span, const LookRelief *restrict relief);
static void put_soil(Places *places, LookSpan span, const LookRelief *relief);
static int32_t look_cell(int32_t paper, int32_t mark, int32_t shade);
static int32_t sea_on_map(float above_sea_m);
static int32_t mark_of(GroundMaterial material, Spot spot);
static bool has_contours(GroundMaterial material);
static int32_t earth_mark(Spot spot);
static int32_t litter_mark(Spot spot);
static int32_t sand_mark(Spot spot);
static int32_t wet_sand_mark(Spot spot);
static int32_t subsoil_mark(Spot spot);
static bool is_below(uint32_t bits, float share);
static void remember_blocks(LookMemory *memory, const LookLattice *lattice, LookSpan span,
                            const Vec2 sizes_m[2], float south_blocks[2][GROUND_LOOK_COLS + 1]);
static void lay_blocks(float out_blocks[2][GROUND_LOOK_COLS + 1], const LookLattice *lattice,
                       LookSpan span, const Vec2 sizes_m[2]);
static float hump_shades(const LookMemory *memory, float south_blocks[2][GROUND_LOOK_COLS + 1],
                         int32_t i, Vec2 cells_per_block);
static int32_t ground_rock_mark(const LookMemory *memory,
                                float south_blocks[2][GROUND_LOOK_COLS + 1], int32_t i,
                                uint32_t chance);
static int32_t rock_mark(const LookMemory *memory, float south_blocks[2][GROUND_LOOK_COLS + 1],
                         int32_t i, uint32_t chance);
static int32_t contour_mark(float height, float up_north, float up_east);
static int32_t line_mark(float up_north, float up_east);
static float cut_noise(int32_t code);
static float smooth_wave(float cycles);

float ground_wave_s(const SimClock *clock, float alpha) {
    return ((float)(clock->step % (WAVE_LOOP_S * SIM_HZ)) + alpha) * SIM_DT_S;
}

void ground_look_row(const LookLattice *lattice, float sea_level_m, LookSpan span,
                     const LookRelief *relief, LookMemory *memory, LookCode *out_codes) {
    Places places;
    lay_noise(&places, lattice, span);
    judge_places(&places, lattice, sea_level_m, span, relief);
    if (relief->lay_soil) {
        relief->lay_soil(relief->from, span.row, places.shows_soil);
    }
    float south_blocks[2][GROUND_LOOK_COLS + 1];
    const bool is_map = look_is_map(lattice);
    if (!is_map) {
        put_soil(&places, span, relief);
    }
    const float scale = 1 / pattern_scale(lattice, RIPPLE_M_PER_COL);
    const float y = look_y(lattice, span.row) * scale;
    const float lines_per_m =
        is_map ? 1 / MAP_CONTOUR_M : 1 / (CONTOUR_M * pattern_scale(lattice, FINE_M_PER_COL));
    const float lines_per_row = lines_per_m * lattice->m_per_row;
    const float lines_per_col = lines_per_m * lattice->m_per_col * (float)span.stride;
    const Vec2 cells_per_block = { BLOCK_M / (lattice->m_per_col * (float)span.stride),
                                   BLOCK_M / lattice->m_per_row };
    for (int32_t i = 0; i < span.count; i++) {
        if (places.tidal[i]) {
            out_codes[i] =
                is_map ? (LookCode)sea_on_map(relief->here[i + 1] - sea_level_m) : places.tidal[i];
            continue;
        }
        const GroundMaterial material = (GroundMaterial)places.material[i];
        const Spot spot = { { look_x(lattice, span.col + i * span.stride) * scale, y },
                            places.broad[i],
                            places.chance[i] };
        int32_t paper = (int32_t)material, mark = MARK_PLAIN;
        float shade = (float)places.shade[i], line_every = 1;
        if (is_map) {
            paper = relief->soil[i] != GROUND_EARTH ? relief->soil[i]
                    : material == GROUND_EARTH      ? GROUND_TURF
                                                    : paper;
        } else if (material == GROUND_ROCK) {
            if (memory->row != span.row) {
                remember_blocks(memory, lattice, span, GROUND_BLOCKS_M, south_blocks);
            }
            mark = ground_rock_mark(memory, south_blocks, i, spot.chance);
            shade += hump_shades(memory, south_blocks, i, cells_per_block);
            line_every = ROCK_CONTOUR;
        } else {
            mark = mark_of(material, spot);
        }
        const bool is_slope = is_map || places.slope[i] > CONTOUR_SLOPE;
        if (material == GROUND_ROCK ||
            (has_contours(material) && is_slope && spot.broad > CONTOURS_ABOVE)) {
            const int32_t line = contour_mark(relief->here[i + 1] * lines_per_m / line_every,
                                              places.to_north[i] * lines_per_row / line_every,
                                              places.to_east[i] * lines_per_col / line_every);
            mark = line ? line : mark;
        }
        out_codes[i] =
            (LookCode)look_cell(paper, mark, (int32_t)clampf(shade, 0, GROUND_SHADES - 1));
    }
}

static int32_t look_cell(int32_t paper, int32_t mark, int32_t shade) {
    return (paper * GROUND_MARKS + mark) * GROUND_SHADES + shade;
}

static int32_t sea_on_map(float above_sea_m) {
    const float shade = clampf(-above_sea_m * SEA_SHADES_PER_M, 0, GROUND_SHADES - 1);
    return look_cell(GROUND_SEA, MARK_CALM_SEA, (int32_t)shade);
}

/* 1 as long as a cell is not wider than that, then 2, 4 .. */
static float pattern_scale(const LookLattice *lattice, float finest_m_per_col) {
    float scale = 1;
    while (scale * finest_m_per_col < lattice->m_per_col * 0.999f) {
        scale *= 2;
    }
    return scale;
}

ROW_CLONES static void lay_noise(Places *places, const LookLattice *lattice, LookSpan span) {
    const float size_m = BROAD_M * pattern_scale(lattice, FINE_M_PER_COL);
    const float x = look_x(lattice, span.col), y = look_y(lattice, span.row);
    const float m_per_cell = lattice->m_per_col * (float)span.stride;
    noise2_row(places->broad, span.count,
               (NoiseRow){ x / size_m, y / size_m, m_per_cell / size_m, SALT_BROAD });
    const uint32_t row_key = hash_u32((uint32_t)span.row + SALT_GRAIN * HASH_SALT_MUL);
    const bool is_map = look_is_map(lattice);
    for (int32_t i = 0; i < span.count; i++) {
        const uint32_t bits = hash_u32((uint32_t)(span.col + i * span.stride) + row_key);
        places->chance[i] = bits;
        places->scatter[i] = is_map ? 0 : unit_from_u32(bits << 8) - 0.5f;
        places->broad[i] = is_map ? 0.5f : places->broad[i];
    }
}

ROW_CLONES static void judge_places(Places *restrict places, const LookLattice *lattice,
                                    float sea_level_m, LookSpan span,
                                    const LookRelief *restrict relief) {
    const float north_per_m = 0.5f / lattice->m_per_row,
                east_per_m = 0.5f / (lattice->m_per_col * (float)span.stride);
    const float *south = relief->south, *here = relief->here, *north = relief->north;
    const float *rise_north = relief->rise_north, *rise_east = relief->rise_east;
    const bool is_map = look_is_map(lattice);
    for (int32_t i = 0; i < span.count; i++) {
        const float above_sea_m = here[i + 1] - sea_level_m;
        const float to_north = (north[i + 1] - south[i + 1]) * north_per_m;
        const float to_east = (here[i + 2] - here[i]) * east_per_m;
        const float up_north = is_map ? to_north : rise_north[i];
        const float up_east = is_map ? to_east : rise_east[i];
        const float slope = sqrtf(up_north * up_north + up_east * up_east);
        const float broad = places->broad[i], fray = broad - 0.5f, scatter = places->scatter[i];
        const GroundPlace place = { above_sea_m + fray * FRAY_M + scatter * SCATTER_M,
                                    slope + fray * FRAY_SLOPE + scatter * SCATTER_SLOPE,
                                    relief->stream_root_m[i] *
                                        (BED_NARROWEST + BED_FRAY * broad + BED_SCATTER * scatter),
                                    GROUND_EARTH };
        const float light = to_north + WEST_LIGHT * to_east;
        const float stops = SLOPE_STOPS * light / (1 + fabsf(light));
        const float shade = stops * GROUND_SHADES_PER_STOP + GROUND_LEVEL_SHADE + 0.5f + scatter;
        const int32_t dry_shade = (int32_t)clampf(shade, 0, GROUND_SHADES - 1);
        const float units =
            clampf((SWASH_M - above_sea_m) * TIDAL_UNITS_PER_M, 0, (1 << TIDAL_HEIGHT_BITS) - 1);
        const LookCode tidal = GROUND_TIDAL | (uint32_t)(int32_t)units |
                               (uint32_t)(int32_t)(broad * TIDAL_NOISE_MAX) << TIDAL_NOISE_SHIFT |
                               (uint32_t)dry_shade << TIDAL_HEIGHT_BITS;
        const int32_t material = (int32_t)ground_material_at(place);
        const bool is_bare = (material == GROUND_ROCK) | (material == GROUND_PEBBLES);
        places->above_sea_m[i] = place.above_sea_m;
        places->material[i] = material;
        places->shows_soil[i] = (above_sea_m >= SWASH_M) & (is_map | !is_bare);
        places->shade[i] = dry_shade;
        places->tidal[i] = above_sea_m < SWASH_M ? tidal : 0;
        places->slope[i] = slope;
        places->to_north[i] = to_north;
        places->to_east[i] = to_east;
    }
}

/* the slope and the stream have had their say: 0 for both */
static void put_soil(Places *places, LookSpan span, const LookRelief *relief) {
    for (int32_t i = 0; i < span.count; i++) {
        if (places->shows_soil[i]) {
            places->material[i] = (int32_t)ground_material_at(
                (GroundPlace){ places->above_sea_m[i], 0, 0, relief->soil[i] });
        }
    }
}

void ground_cut_row(const LookLattice *lattice, LookSpan span, LookMemory *memory,
                    CutCode *out_codes) {
    Places places;
    float south_blocks[2][GROUND_LOOK_COLS + 1];
    lay_noise(&places, lattice, span);
    remember_blocks(memory, lattice, span, CUT_BLOCKS_M, south_blocks);
    for (int32_t i = 0; i < span.count; i++) {
        const Spot spot = { { 0, 0 }, places.broad[i], places.chance[i] };
        const int32_t is_grain = is_below(spot.chance, DIM_GRAIN_SHARE);
        const uint32_t marks =
            (uint32_t)(rock_mark(memory, south_blocks, i, spot.chance) |
                       wet_sand_mark(spot) << CUT_WET_SAND_SHIFT | is_grain << CUT_GRAIN_SHIFT |
                       mark_of(GROUND_PEBBLES, spot) << CUT_PEBBLES_SHIFT |
                       mark_of(GROUND_EARTH, spot) << CUT_EARTH_SHIFT |
                       subsoil_mark(spot) << CUT_SUBSOIL_SHIFT);
        const uint32_t noise = (uint32_t)(spot.broad * CUT_NOISE_MAX);
        const uint32_t scatter = (uint32_t)((places.scatter[i] + 0.5f) * (CUT_SCATTER_STEPS - 1));
        out_codes[i] = marks | noise << CUT_NOISE_SHIFT | scatter << CUT_SCATTER_SHIFT;
    }
}

/* PERF: all by arithmetic, so that eight cells are done at a time */
ROW_CLONES void ground_section_row(const LookLattice *lattice, float sea_level_m, LookSpan span,
                                   CutRow row, int32_t *cells) {
    const float *restrict deep = row.deep_m, *restrict soil = row.soil_m;
    const int32_t *restrict material = row.material;
    const CutCode *restrict codes = row.codes;
    int32_t *restrict out = cells;
    const float above_sea_m = look_y(lattice, span.row) - sea_level_m;
    for (int32_t i = 0; i < span.count; i++) {
        const int32_t code = (int32_t)codes[i];
        const float fray = cut_noise(code) - 0.5f, deep_m = deep[i];
        const int32_t is_rock = deep_m > soil[i] * (1 + fray * SOIL_FRAY);
        const int32_t is_beach = (material[i] == GROUND_SAND) | (material[i] == GROUND_WET_SAND);
        const int32_t is_sand =
            is_beach | ((deep_m > TOPSOIL_M) & (above_sea_m + deep_m < GROUND_SHORE_M));
        const int32_t is_wet = above_sea_m + fray * FRAY_M < WATER_TABLE_M;
        const int32_t is_topsoil = deep_m < TOPSOIL_M + fray * TOPSOIL_FRAY_M;

        const int32_t top_mark = material[i] == GROUND_PEBBLES ? code >> CUT_PEBBLES_SHIFT & 7
                                                               : code >> CUT_EARTH_SHIFT & 7;
        const int32_t top = look_cell(material[i], top_mark, -TOPSOIL_SHADES);
        const int32_t subsoil = look_cell(GROUND_SUBSOIL, code >> CUT_SUBSOIL_SHIFT & 7, 0);
        const int32_t grain = (code >> CUT_GRAIN_SHIFT & 1) * (MARK_DIM_GRAIN - MARK_FLAT_SAND);
        const int32_t dry = look_cell(GROUND_SAND, MARK_FLAT_SAND + grain, 0);
        const int32_t wet = look_cell(GROUND_WET_SAND, code >> CUT_WET_SAND_SHIFT & 3, 0);
        const int32_t rock = look_cell(GROUND_ROCK, code & 15, 0);
        const int32_t earth = is_topsoil ? top : subsoil, sand = is_wet ? wet : dry;
        const int32_t soft = is_sand ? sand : earth, look = is_rock ? rock : soft;

        const float scatter = (float)(code >> CUT_SCATTER_SHIFT & (CUT_SCATTER_STEPS - 1));
        const float shade =
            GROUND_LEVEL_SHADE + scatter * (1.0f / CUT_SCATTER_STEPS) - deep_m * SHADES_PER_DEEP_M;
        const int32_t cell = look + (int32_t)clampf(shade, TOPSOIL_SHADES, GROUND_SHADES - 1);
        out[i] = deep_m > 0 ? cell : out[i];
    }
}

static float cut_noise(int32_t code) {
    return (float)(code >> CUT_NOISE_SHIFT & (int32_t)CUT_NOISE_MAX) * (1 / CUT_NOISE_MAX);
}

/* a stone or a crumb in one cell of eight, and lighter and darker clods */
static int32_t subsoil_mark(Spot spot) {
    const int32_t mark = (int32_t)(spot.chance >> 29);
    const bool is_plain = mark == MARK_PLAIN || PLAIN_SUBSOIL >> mark & 1;
    return is_plain || (spot.chance >> 27 & 3) == 0 ? mark : MARK_PLAIN;
}

ROW_CLONES void ground_section_sea(const LookLattice *lattice, float wave_s, LookSpan span,
                                   CutRow row, int32_t *cells) {
    const float *restrict deep = row.deep_m;
    const CutCode *restrict codes = row.codes;
    int32_t *restrict out = cells;
    const float loop = wave_s / WAVE_LOOP_S;
    const float down = 0.4f * (float)span.row * lattice->m_per_row;
    for (int32_t i = 0; i < span.count; i++) {
        const int32_t code = (int32_t)codes[i];
        const float x = look_x(lattice, span.col + i), deep_m = deep[i];
        const float sway = smooth_wave(0.05f * x + down + 2 * cut_noise(code) - 6 * loop);
        const int32_t is_glint =
            (sway > 0.4f) & ((code >> CUT_SCATTER_SHIFT & (CUT_SCATTER_STEPS - 1)) < GLINT_STEPS);
        const int32_t mark = is_glint ? MARK_WAVELET : MARK_CALM_SEA;
        const float shade = deep_m * SEA_SHADES_PER_M + (1 - sway) * SWAY_SHADES;
        const int32_t cell =
            look_cell(GROUND_SEA, mark, (int32_t)clampf(shade, 0, GROUND_SHADES - 1));
        out[i] = deep_m > 0 ? cell : out[i];
    }
}

void ground_section_waves(const LookLattice *lattice, float wave_s, LookSpan span, CutRow row,
                          int32_t *cells) {
    const float loop = wave_s / WAVE_LOOP_S;
    for (int32_t i = 0; i < span.count; i++) {
        const float x = look_x(lattice, span.col + i);
        const float swell = smooth_wave(0.21f * x - 9 * loop) + smooth_wave(0.34f * x + 7 * loop);
        const int32_t crest = (swell > 0 ? MARK_BRIGHT_CREST : MARK_CREST) + 1;
        cells[i] = row.deep_m[i] > 0 ? look_cell(GROUND_SEA, crest, 0) : cells[i];
    }
}

Rgb ground_sea_colour(const GroundPalette *palette, float deep_m) {
    const float shade = clampf(deep_m * SEA_SHADES_PER_M, 0, GROUND_SHADES - 1);
    const FlaggedCell water = palette->cells[look_cell(GROUND_SEA, MARK_CALM_SEA, (int32_t)shade)];
    const float part = (float)(water.flags >> CELL_PAPER_SHIFT) / CELL_PAPER_STEPS;
    const Rgb ink = { water.cell.r, water.cell.g, water.cell.b };
    return rgb_scaled(ink, powf(part, 2 / 2.2f));
}

static int32_t mark_of(GroundMaterial material, Spot spot) {
    switch (material) {
    case GROUND_EARTH: return earth_mark(spot);
    case GROUND_SAND: return sand_mark(spot);
    case GROUND_WET_SAND: return wet_sand_mark(spot);
    case GROUND_PEBBLES: return (int32_t)(spot.chance >> 29); /* one of the first 8 */
    case GROUND_LITTER:
    case GROUND_SHEATHS: return litter_mark(spot);
    case GROUND_MUD:
    case GROUND_TRODDEN: return earth_mark(spot);
    default: return MARK_PLAIN;
    }
}

/* crumbs, thick in some places and thin in others */
static int32_t earth_mark(Spot spot) {
    const float share = spot.broad - CRUMBS_FROM;
    if (is_below(~spot.chance, PEBBLE_SHARE)) {
        return MARK_PEBBLE;
    }
    return is_below(spot.chance, clampf(share, CRUMBS_MIN, CRUMBS_MAX))
               ? MARK_CRUMBS + (int32_t)(spot.chance % CRUMB_KINDS)
               : MARK_PLAIN;
}

/* more leaves than bare ground */
static int32_t litter_mark(Spot spot) {
    return is_below(spot.chance, LITTER_SHARE) ? 1 + (int32_t)(spot.chance % LITTER_KINDS)
                                               : MARK_PLAIN;
}

/* where the lie of the land can be read from lines: not on sand, pebbles and mud, which are level
 */
static bool has_contours(GroundMaterial material) {
    return material == GROUND_EARTH || material == GROUND_LITTER || material == GROUND_SHEATHS ||
           material == GROUND_TRODDEN;
}

/* The wind lays ripples; the noise bends them and leaves flat places between them. */
static int32_t sand_mark(Spot spot) {
    const float ripples =
        (spot.at.y + spot.at.x * RIPPLE_SLANT) / RIPPLE_M + spot.broad * RIPPLE_BEND;
    const int32_t from_crest =
        (int32_t)((ripples - (float)floor_to_i32(ripples)) * RIPPLE_STEPS) % RIPPLE_STEPS;
    const bool is_flat = spot.broad > FLAT_SAND_ABOVE;
    if (!is_flat && (from_crest == 0 || from_crest == RIPPLE_STEPS - 1)) {
        return from_crest;
    }
    if (is_below(spot.chance, DIM_GRAIN_SHARE + GRAIN_SHARE)) {
        return is_below(spot.chance, GRAIN_SHARE) ? MARK_GRAIN : MARK_DIM_GRAIN;
    }
    return is_flat ? MARK_FLAT_SAND : from_crest;
}

static int32_t wet_sand_mark(Spot spot) {
    if (is_below(spot.chance, SHELL_SHARE)) {
        return MARK_SHELL;
    }
    return is_below(~spot.chance, SHEEN_SHARE) && spot.broad > 0.5f ? MARK_SHEEN : MARK_PLAIN;
}

/* true for that share of all random numbers */
static bool is_below(uint32_t bits, float share) {
    return unit_from_u32(bits) < share;
}

/* works out the blocks of this row, and hands back those of the row south of it */
static void remember_blocks(LookMemory *memory, const LookLattice *lattice, LookSpan span,
                            const Vec2 sizes_m[2], float south_blocks[2][GROUND_LOOK_COLS + 1]) {
    const LookSpan south = { span.col, span.row + 1, span.count, span.stride };
    if (memory->row == south.row) {
        memcpy(south_blocks, memory->blocks, sizeof memory->blocks);
    } else {
        lay_blocks(south_blocks, lattice, south, sizes_m);
    }
    lay_blocks(memory->blocks, lattice, span, sizes_m);
    memory->row = span.row;
}

static void lay_blocks(float out_blocks[2][GROUND_LOOK_COLS + 1], const LookLattice *lattice,
                       LookSpan span, const Vec2 sizes_m[2]) {
    const float x = look_x(lattice, span.col), y = look_y(lattice, span.row);
    const float scale = pattern_scale(lattice, FINE_M_PER_COL);
    for (uint32_t i = 0; i < 2; i++) {
        const Vec2 size_m = vec2_scale(sizes_m[i], scale);
        noise2_row(out_blocks[i], span.count + 1,
                   (NoiseRow){ x / size_m.x, y / size_m.y,
                               lattice->m_per_col * (float)span.stride / size_m.x,
                               SALT_LEDGES + i });
    }
}

/* Rock seen from above is rough: its height is how far each noise is from 0.5, so there are humps
 * with a sharp notch where a noise passes 0.5. They are lit like the slope they lie on, bright
 * towards the south-west and dark behind. How many shades brighter the cell is. */
static float hump_shades(const LookMemory *memory, float south_blocks[2][GROUND_LOOK_COLS + 1],
                         int32_t i, Vec2 cells_per_block) {
    float light = 0;
    for (int32_t k = 0; k < 2; k++) {
        const float here = memory->blocks[k][i], up = here > 0.5f ? 1 : -1;
        light += up * ((here - south_blocks[k][i]) * cells_per_block.y +
                       WEST_LIGHT * (memory->blocks[k][i + 1] - here) * cells_per_block.x);
    }
    return clampf(light * HUMP_SHADES, -HUMP_SHADES_MOST, HUMP_SHADES_MOST);
}

/* A crack runs along the notches of the second noise, as far as the first one lies low. */
static int32_t ground_rock_mark(const LookMemory *memory,
                                float south_blocks[2][GROUND_LOOK_COLS + 1], int32_t i,
                                uint32_t chance) {
    const float here = memory->blocks[1][i], east = memory->blocks[1][i + 1];
    const float south = south_blocks[1][i];
    const bool is_high = here > 0.5f;
    if (memory->blocks[0][i] < CRACKS_BELOW &&
        (is_high != (east > 0.5f) || is_high != (south > 0.5f))) {
        return MARK_CRACK + line_mark(here - south, east - here);
    }
    return is_below(chance, LICHEN_SHARE) ? MARK_LICHEN : MARK_ROCK;
}

/* in the cut: a crack where either passes 0.5, and four tones between them */
static int32_t rock_mark(const LookMemory *memory, float south_blocks[2][GROUND_LOOK_COLS + 1],
                         int32_t i, uint32_t chance) {
    int32_t tone = 0;
    for (int32_t k = 1; k >= 0; k--) {
        const float here = memory->blocks[k][i], east = memory->blocks[k][i + 1];
        const float south = south_blocks[k][i];
        const bool is_high = here > 0.5f;
        if (is_high != (east > 0.5f) || is_high != (south > 0.5f)) {
            return MARK_CRACK + line_mark(here - south, east - here);
        }
        tone = 2 * tone + is_high;
    }
    return is_below(chance, LICHEN_SHARE) ? MARK_LICHEN : tone;
}

/* 0 when no height line runs through the cell; the rises are from cell to cell, all in units of the
 * distance between two lines */
static int32_t contour_mark(float height, float up_north, float up_east) {
    const int32_t line = floor_to_i32(height);
    if (line == floor_to_i32(height - up_north) && line == floor_to_i32(height + up_east)) {
        return 0;
    }
    return MARK_CONTOUR + line_mark(up_north, up_east);
}

static int32_t line_mark(float up_north, float up_east) {
    const float level = fabsf(up_north), upright = fabsf(up_east);
    if (level > 2 * upright) {
        return 0;
    }
    if (upright > 2 * level) {
        return 2;
    }
    return up_north * up_east < 0 ? 1 : 3;
}

/* about cos(2 pi cycles) */
static float smooth_wave(float cycles) {
    const float part = cycles - (float)floor_to_i32(cycles), t = fabsf(2 * part - 1);
    return 2 * t * t * (3 - 2 * t) - 1;
}

/* Two trains of waves. The large one shows its crests, a line that wanders through its cells from
 * low to high, where the swell of two slow waves lifts it; the small one glints in the troughs.
 * All of them run a whole number of times in WAVE_LOOP_S. The numbers in here are waves per metre
 * to the east and to the north, and per loop. */
ROW_CLONES void ground_look_waves(const LookLattice *lattice, float wave_s, LookSpan span,
                                  const LookCode *codes, int32_t *out_cells) {
    LookCode any = 0;
    for (int32_t i = 0; i < span.count; i++) {
        any |= codes[i];
        out_cells[i] = (int32_t)codes[i];
    }
    if (!(any & GROUND_TIDAL)) {
        return;
    }
    const float per_scale = 1 / pattern_scale(lattice, FINE_M_PER_COL), loop = wave_s / WAVE_LOOP_S;
    const float y = look_y(lattice, span.row) * per_scale;
    for (int32_t i = 0; i < span.count; i++) {
        const int32_t code = (int32_t)codes[i], units = code & ((1 << TIDAL_HEIGHT_BITS) - 1);
        const float x = look_x(lattice, span.col + i) * per_scale;
        const float noise =
            (float)(code >> TIDAL_NOISE_SHIFT & (int32_t)TIDAL_NOISE_MAX) * (1 / TIDAL_NOISE_MAX);
        const int32_t dry_shade = code >> TIDAL_HEIGHT_BITS & (GROUND_SHADES - 1);
        const float swash = smooth_wave(8 * loop + 0.8f * noise + 0.07f * x);
        const float depth_m = (float)units * (1 / TIDAL_UNITS_PER_M) - SWASH_M * (1 + swash);

        const float train = 0.80f * y - 0.13f * x + 16 * loop + 1.5f * noise;
        const float small_train = 1.35f * y + 0.45f * x + 21 * loop - 1.2f * noise;
        const float swell = smooth_wave(0.10f * y + 0.16f * x - 5 * loop + 1.3f * noise) +
                            0.7f * smooth_wave(-0.21f * y + 0.07f * x + 4 * loop);
        const float phase = train - (float)floor_to_i32(train);
        const float small_phase = small_train - (float)floor_to_i32(small_train);
        const float from_crest = phase > 0.5f ? phase - 1 : phase; /* -0.5 .. 0.5 waves north */
        const int32_t up_in_cell = 1 - (from_crest > 0.033f) + (from_crest < -0.033f);
        const int32_t crest = (swell > 0.75f ? MARK_BRIGHT_CREST : MARK_CREST) + up_in_cell;
        int32_t mark = (int32_t)(phase * 4);
        mark = (small_phase < 0.17f) & (fabsf(swell + 0.4f) < 0.5f) ? MARK_WAVELET : mark;
        mark = (fabsf(from_crest) < 0.1f) & (swell > 0.1f) ? crest : mark;
        const int32_t shallow = (depth_m < EDGE_M) + (depth_m < SURF_M) + (depth_m < FOAM_M);
        mark = shallow > 0 ? MARK_EDGE - 1 + shallow : mark;
        const float shade = clampf(depth_m * SEA_SHADES_PER_M, 0, GROUND_SHADES - 1);
        const int32_t sea = look_cell(GROUND_SEA, mark, (int32_t)shade);
        const int32_t tidal = depth_m > 0 ? sea : look_cell(GROUND_WET_SAND, MARK_PLAIN, dry_shade);
        out_cells[i] = code & (int32_t)GROUND_TIDAL ? tidal : code;
    }
}
