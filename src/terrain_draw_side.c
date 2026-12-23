#include "terrain_draw.h"

#include <float.h>
#include <math.h>

#include "ground_look.h"
#include "hash.h"
#include "noise.h"

#define HIDDEN_VALLEY_M 1.5f /* land that comes back into sight after this has a ridge before */
#define PROFILE_EVERY_M 4    /* a line along the land where y is a multiple of this .. */
#define PROFILE_M 2.5f       /* .. broken into pieces of about this length */
#define PROFILE_CPM 16.0f    /* longer when the zoom is wider than this */
#define PROFILE_ABOVE 0.47f  /* noise */
#define TUFTS_TO_M 10.0f     /* farther behind the cut nothing single can be seen on the land */
#define TUFT_SHARE 0.12f
#define DOT_SHARE 0.05f
#define FRAY_SLOPE 0.15f
#define STREAM_BLEND 0.35f /* what blending would leave of a stream at its own post */
/* the light on the land behind: from the west, and on what is steep and so faces the viewer */
#define WEST_TONES 5.0f
#define STEEP_TONES 5.0f
#define LEVEL_TONE 2.0f
#define TONE_STEPS 256 /* in fixed point */
#define NO_CELL (-1)
#define NO_EDGE INT32_MIN
#define LEVEL_LINE ('_' - GLYPH_FIRST) /* its ink spans the cell along the lower edge */
#define SALT_BEHIND 0x62656869u
#define SALT_PROFILE 0x70726f66u

typedef struct {
    const Terrain *terrain;
    const Biomes *biomes;
    const ViewFrame *frame;
    Grid *grid, *fine;
    const GroundPalette *palette;
    const BehindPalette *behind;
    const GroundSheet *sheet; /* covers the rows of the cut */
    LookLattice lattice;
    float wave_s;
} SidePass;

/* Some columns side by side, worked on together. An edge is where land ends upwards, as the number
 * of the first row of the figure grid that lies under it: so it is at most half a figure row, 3
 * pixels, beside the true height. The world's rows are filled up to it, and where it runs through
 * the middle of one, figure cells fill the lower half. */
typedef struct {
    int32_t col, count; /* on the grid */
    /* the cut */
    float x[GROUND_LOOK_COLS], surface_m[GROUND_LOOK_COLS];
    float surface_row[GROUND_LOOK_COLS]; /* exact, of the ground, also under water */
    int32_t material[GROUND_LOOK_COLS];
    float soil_m[GROUND_LOOK_COLS];
    int32_t cut_edge[FINE_SCALE * GROUND_LOOK_COLS + 2]; /* with one more on each side */
    /* the land behind it, from near to far */
    float highest_m[GROUND_LOOK_COLS]; /* the highest thing so far */
    int32_t top_row[GROUND_LOOK_COLS]; /* the first row that is full of it */
    int32_t edge[GROUND_LOOK_COLS];  /* its edge; NO_EDGE: water, or the cut, whose line is drawn */
    float last_y[GROUND_LOOK_COLS];  /* how far north the land there is */
    int32_t paper[GROUND_LOOK_COLS]; /* what it is made of */
} SideColumns;

typedef struct { /* columns that lie between the same two posts, `west` and the one east of it */
    int32_t first, end, west;
    float lowest_m; /* the lowest of the highest things so far in them */
} PostGap;

typedef struct { /* one row of posts behind the cut, for some columns */
    float y;
    const float *part;   /* see find_gaps */
    const float *pieces; /* noise: above PROFILE_ABOVE a line runs along the land */
    uint32_t key; /* for its random numbers; these are the shares of them, see random_below: */
    uint32_t paler_below;             /* of cells that are drawn as if a metre farther off */
    uint32_t dots_below, tufts_below; /* of single things on turf */
    const FlaggedCell (*looks)[BEHIND_MARKS], (*paler)[BEHIND_MARKS]; /* [paper][mark] */
} PostRow;

typedef struct { /* a point of the land behind the cut and how it climbs there, per metre */
    Vec3 at;
    float to_east, to_north;
    uint32_t key;     /* for this place's own random numbers */
    bool has_profile; /* one of the lines along the land runs here */
} LandBehind;

static int32_t cut_top(const SidePass *pass);
static void cut_surface(const SidePass *pass, SideColumns *c);
static void draw_section(const SidePass *pass, const SideColumns *c);
static void draw_sea(const SidePass *pass, SideColumns *c);
static LookSpan span_of(const SidePass *pass, const SideColumns *c, int32_t row);
static const CutCode *codes_of(const SidePass *pass, const SideColumns *c, int32_t row);
static void put_row(const SidePass *pass, const SideColumns *c, int32_t row, const int32_t *cells);
static void draw_cut_line(const SidePass *pass, const SideColumns *c);
static void draw_land_behind(const SidePass *pass, SideColumns *c);
static int32_t find_gaps(const SidePass *pass, const SideColumns *c, PostGap *out_gaps,
                         float *out_part);
static void draw_gap(const SidePass *pass, SideColumns *c, PostGap *gap, const PostRow *row);
static PostRow post_row_at(const SidePass *pass, float y, const float *part, const float *pieces);
static void rise_to(const SidePass *pass, SideColumns *c, int32_t i, const PostRow *row,
                    LandBehind land);
static void fill_behind(const SidePass *pass, const SideColumns *c, int32_t i, const PostRow *row,
                        LandBehind land, int32_t top);
static uint32_t random_below(float share);
static void draw_crest(const SidePass *pass, const SideColumns *c, int32_t i);
static void lay_profile(const SidePass *pass, const SideColumns *c, float y, float *out_noise);
static void put_line(const SidePass *pass, CellPos at, float depth_m, Cell line);
static void fill_half_row(const SidePass *pass, CellPos from, int32_t top_row, float depth_m);
static FlaggedCell look_behind(const SidePass *pass, float behind_m, int32_t paper, int32_t mark);
static int32_t far_paper(GroundMaterial material);
static float row_of(const ViewFrame *f, float height_m);
static int32_t edge_of(const ViewFrame *f, float height_m);
static int32_t full_row_under(int32_t edge);

void terrain_draw_side(MappedLand land, const SimClock *clock, const ViewFrame *f, ViewOut *out) {
    const SidePass pass = {
        .terrain = land.terrain,
        .biomes = land.biomes,
        .frame = f,
        .grid = &out->world,
        .fine = &out->fine,
        .palette = out->ground_palette,
        .behind = out->behind_palette,
        .sheet = &out->cut_sheet,
        .lattice = { f->m_per_col,
                     1 / f->rpm,
                     { f->origin.x - (float)f->origin_col * f->m_per_col,
                       f->origin.z + (float)f->origin_row / f->rpm } },
        .wave_s = ground_wave_s(clock, f->alpha),
    };
    const int32_t top = cut_top(&pass);
    if (top < f->rows) {
        ground_sheet_cover_cut(&out->cut_sheet, &pass.lattice,
                               (SheetRect){ f->origin_col, f->origin_row + top,
                                            f->origin_col + f->cols, f->origin_row + f->rows });
    }
    SideColumns columns;
    for (columns.col = 0; columns.col < f->cols; columns.col += columns.count) {
        columns.count =
            ground_sheet_run(pass.sheet, f->origin_col + columns.col, f->cols - columns.col);
        cut_surface(&pass, &columns);
        draw_section(&pass, &columns);
        draw_sea(&pass, &columns);
        draw_cut_line(&pass, &columns);
        draw_land_behind(&pass, &columns);
    }
}

/* the highest row that the ground or the sea in the cut reaches */
static int32_t cut_top(const SidePass *pass) {
    const Terrain *t = pass->terrain;
    const ViewFrame *f = pass->frame;
    float highest_m = t->sea_level_m;
    for (int32_t col = 0; col < f->cols; col++) {
        const float x = look_x(&pass->lattice, f->origin_col + col);
        const float surface_m = terrain_height(t, x, f->focus.y);
        highest_m = surface_m > highest_m ? surface_m : highest_m;
    }
    const float top = view_project(f, (Vec3){ 0, f->focus.y, highest_m }).row;
    return (int32_t)clampf(top, 0, (float)f->rows);
}

static void cut_surface(const SidePass *pass, SideColumns *c) {
    const Terrain *t = pass->terrain;
    const ViewFrame *f = pass->frame;
    const float y = f->focus.y, fine_m = f->m_per_col / FINE_SCALE;
    for (int32_t k = 0; k < FINE_SCALE * c->count + 2; k++) {
        const float x = f->origin.x + ((float)(FINE_SCALE * c->col + k) - 0.5f) * fine_m;
        c->cut_edge[k] = edge_of(f, terrain_height(t, x, y));
    }
    for (int32_t i = 0; i < c->count; i++) {
        const float x = look_x(&pass->lattice, f->origin_col + c->col + i);
        const float to_east = terrain_height(t, x + 0.5f, y) - terrain_height(t, x - 0.5f, y);
        const float to_north = terrain_height(t, x, y + 0.5f) - terrain_height(t, x, y - 0.5f);
        const float surface_m = terrain_height(t, x, y);
        const GroundPlace place = { surface_m - t->sea_level_m,
                                    sqrtf(to_east * to_east + to_north * to_north),
                                    sqrtf(terrain_catchment_m2(t, x, y)) * STREAM_BLEND,
                                    BIOME_GROUND[biomes_at(pass->biomes, x, y)] };
        const int32_t west = c->cut_edge[2 * i + 1], east = c->cut_edge[2 * i + 2];
        c->x[i] = x;
        c->surface_m[i] = surface_m;
        c->surface_row[i] = row_of(f, surface_m);
        c->material[i] = (int32_t)ground_material_at(place);
        c->soil_m[i] = ground_soil_m(place);
        c->highest_m[i] = surface_m;
        c->top_row[i] = full_row_under(west > east ? west : east);
        c->edge[i] = NO_EDGE;
        c->last_y[i] = y;
        c->paper[i] = far_paper(ground_material_at(place));
    }
}

/* everything in the cut is at the depth of the focus */
static void draw_section(const SidePass *pass, const SideColumns *c) {
    const ViewFrame *f = pass->frame;
    int32_t top = f->rows;
    for (int32_t i = 0; i < c->count; i++) {
        top = c->top_row[i] < top ? c->top_row[i] : top;
    }
    top = top < 0 ? 0 : top;
    for (int32_t row = top; row < f->rows; row++) {
        float deep_m[GROUND_LOOK_COLS];
        int32_t cells[GROUND_LOOK_COLS];
        const float middle = (float)row + 0.5f, m_per_row = 1 / f->rpm;
        for (int32_t i = 0; i < c->count; i++) {
            deep_m[i] = row >= c->top_row[i] ? (middle - c->surface_row[i]) * m_per_row : 0;
            cells[i] = NO_CELL;
        }
        const CutRow cut = { deep_m, c->soil_m, c->material, codes_of(pass, c, row) };
        ground_section_row(&pass->lattice, pass->terrain->sea_level_m, span_of(pass, c, row), cut,
                           cells);
        put_row(pass, c, row, cells);
    }
}

/* From the surface down to the bed. All of it is solid, the row of the waves too, or stars would
 * shine under them. */
static void draw_sea(const SidePass *pass, SideColumns *c) {
    const ViewFrame *f = pass->frame;
    const float sea_level_m = pass->terrain->sea_level_m;
    int32_t bottom = -1; /* the first row under all of it */
    for (int32_t i = 0; i < c->count; i++) {
        if (c->surface_m[i] < sea_level_m) {
            bottom = c->top_row[i] > bottom ? c->top_row[i] : bottom;
        }
    }
    if (bottom < 0) {
        return;
    }
    const int32_t surface_row = floor_to_i32(row_of(f, sea_level_m));
    bottom = bottom < f->rows ? bottom : f->rows;
    for (int32_t row = surface_row < 0 ? 0 : surface_row; row < bottom; row++) {
        float deep_m[GROUND_LOOK_COLS];
        int32_t cells[GROUND_LOOK_COLS];
        for (int32_t i = 0; i < c->count; i++) {
            const bool is_water = c->surface_m[i] < sea_level_m && row < c->top_row[i];
            deep_m[i] = is_water ? ((float)(row - surface_row) + 0.5f) / f->rpm : 0;
            cells[i] = NO_CELL;
        }
        const CutRow water = { .deep_m = deep_m, .codes = codes_of(pass, c, row) };
        if (row == surface_row) {
            ground_section_waves(&pass->lattice, pass->wave_s, span_of(pass, c, row), water, cells);
        } else {
            ground_section_sea(&pass->lattice, pass->wave_s, span_of(pass, c, row), water, cells);
        }
        put_row(pass, c, row, cells);
    }
}

static LookSpan span_of(const SidePass *pass, const SideColumns *c, int32_t row) {
    return (LookSpan){ pass->frame->origin_col + c->col, pass->frame->origin_row + row, c->count,
                       1 };
}

static const CutCode *codes_of(const SidePass *pass, const SideColumns *c, int32_t row) {
    const LookSpan span = span_of(pass, c, row);
    return pass->sheet->code + ground_sheet_index(pass->sheet, span.col, span.row);
}

static void put_row(const SidePass *pass, const SideColumns *c, int32_t row, const int32_t *cells) {
    Grid *g = pass->grid;
    const int32_t first = c->col + row * g->cols;
    for (int32_t i = 0; i < c->count; i++) {
        if (cells[i] != NO_CELL) {
            g->cells[first + i] = pass->palette->cells[cells[i]].cell;
            g->flags[first + i] = pass->palette->cells[cells[i]].flags;
            g->depth_m[first + i] = pass->frame->focus.y;
        }
    }
}

/* The bright line along the cut, joined up where it climbs or falls, and the rest of the earth
 * under it. */
static void draw_cut_line(const SidePass *pass, const SideColumns *c) {
    const float depth_m = pass->frame->focus.y;
    for (int32_t k = 0; k < FINE_SCALE * c->count; k++) {
        const int32_t i = k / FINE_SCALE, col = FINE_SCALE * c->col + k;
        const int32_t west = c->cut_edge[k], here = c->cut_edge[k + 1], east = c->cut_edge[k + 2];
        const Cell ink = look_behind(pass, 0, c->paper[i], BEHIND_EDGE).cell;
        const Rgb colour = { ink.r, ink.g, ink.b };
        const uint8_t slant = east < here   ? GLYPH_STROKE_SLASH
                              : west < here ? GLYPH_STROKE_BACKSLASH
                                            : LEVEL_LINE;
        put_line(pass, (CellPos){ col, here - 1 }, depth_m, cell_glyph(slant, colour));
        const int32_t up_to = east < here ? east : west < here ? west : here;
        for (int32_t row = here - 2; row >= up_to && row >= 0; row--) { /* a face */
            put_line(pass, (CellPos){ col, row }, depth_m, cell_glyph(GLYPH_STROKE_BAR, colour));
        }
        fill_half_row(pass, (CellPos){ col, here }, c->top_row[i], depth_m);
    }
}

/* The land that rises above the cut further back, near to far, so a hill hides who stands behind
 * it. Between two rows of posts the height is linear in y, so its highest points are at the
 * posts: one sample per metre misses no ridge. A cell takes the depth of the first land to reach
 * it.
 * PERF: about 30 rows of posts a frame and most samples are not higher, so that is one float
 * compare before any projection. */
static void draw_land_behind(const SidePass *pass, SideColumns *c) {
    const float near_y = ceilf(pass->frame->focus.y), far_y = pass->frame->slab_far_y_m;
    const float sea_level_m = pass->terrain->sea_level_m;
    for (int32_t i = 0; i < c->count; i++) { /* land under water behind the cut is not seen */
        if (c->surface_m[i] < sea_level_m) {
            c->highest_m[i] = sea_level_m;
            c->top_row[i] = floor_to_i32(row_of(pass->frame, sea_level_m));
        }
    }
    PostGap gaps[GROUND_LOOK_COLS];
    float part[GROUND_LOOK_COLS];
    const int32_t gap_count = find_gaps(pass, c, gaps, part);
    for (float y = near_y; y <= far_y; y++) {
        float pieces[GROUND_LOOK_COLS] = { 0 };
        if ((int32_t)y % PROFILE_EVERY_M == 0) {
            lay_profile(pass, c, y, pieces);
        }
        const PostRow row = post_row_at(pass, y, part, pieces);
        for (int32_t i = 0; i < gap_count; i++) {
            draw_gap(pass, c, &gaps[i], &row);
        }
    }
    for (int32_t i = 0; i < c->count; i++) {
        draw_crest(pass, c, i);
    }
}

/* returns how many; out_part: 0..1, where each column lies on the way to the post east of it */
static int32_t find_gaps(const SidePass *pass, const SideColumns *c, PostGap *out_gaps,
                         float *out_part) {
    int32_t gaps = 0;
    for (int32_t i = 0; i < c->count; i++) {
        const float x = terrain_clamp(c->x[i], pass->terrain->last_x_m);
        const int32_t west = (int32_t)x;
        out_part[i] = x - (float)west;
        if (gaps == 0 || out_gaps[gaps - 1].west != west) {
            out_gaps[gaps++] = (PostGap){ i, i, west, c->highest_m[i] };
        }
        PostGap *gap = &out_gaps[gaps - 1];
        gap->end = i + 1;
        gap->lowest_m = fminf(gap->lowest_m, c->highest_m[i]);
    }
    return gaps;
}

/* PERF: between two posts no land is higher than the higher one, so most gaps are done with one
 * compare; with the early way out of rise_to 0.30 -> 0.27 ms for the side view of a meadow. */
static void draw_gap(const SidePass *pass, SideColumns *c, PostGap *gap, const PostRow *row) {
    const Terrain *t = pass->terrain;
    const int32_t post = (int32_t)clampf(row->y, 0, (float)(t->posts_y - 1));
    const float *posts = t->height + (ptrdiff_t)post * t->posts_x + gap->west;
    if (posts[0] <= gap->lowest_m && posts[1] <= gap->lowest_m) {
        return;
    }
    const float *south = post > 0 ? posts - t->posts_x : posts;
    const float rise = posts[1] - posts[0], south_rise = south[1] - south[0];
    /* blended from the slopes at the two posts, or the light would jump at every post */
    const float slope_west = gap->west > 0 ? (posts[1] - posts[-1]) / 2 : rise;
    const float slope_east = gap->west + 2 < t->posts_x ? (posts[2] - posts[0]) / 2 : rise;
    const uint32_t first_col = (uint32_t)(pass->frame->origin_col + c->col);
    gap->lowest_m = FLT_MAX;
    for (int32_t i = gap->first; i < gap->end; i++) {
        const float part = row->part[i], land_m = posts[0] + rise * part;
        if (land_m > c->highest_m[i]) {
            rise_to(pass, c, i, row,
                    (LandBehind){ .at = { c->x[i], row->y, land_m },
                                  .to_east = lerpf(slope_west, slope_east, part),
                                  .to_north = land_m - (south[0] + south_rise * part),
                                  .key = hash_u32(row->key + first_col + (uint32_t)i),
                                  .has_profile = row->pieces[i] > PROFILE_ABOVE });
        }
        gap->lowest_m = c->highest_m[i] < gap->lowest_m ? c->highest_m[i] : gap->lowest_m;
    }
}

static PostRow post_row_at(const SidePass *pass, float y, const float *part, const float *pieces) {
    const float behind_m = y - pass->frame->focus.y;
    /* none far off, or a hill looks like a sky of stars */
    const float near = 1 - behind_m / TUFTS_TO_M;
    const int32_t far_m = (int32_t)behind_m < BEHIND_MAX_M ? (int32_t)behind_m : BEHIND_MAX_M - 1;
    return (PostRow){ .y = y,
                      .part = part,
                      .pieces = pieces,
                      .key = hash_u32((uint32_t)y + SALT_BEHIND * HASH_SALT_MUL),
                      .paler_below = random_below(behind_m - (float)far_m),
                      .dots_below = random_below(DOT_SHARE * near),
                      .tufts_below = random_below((DOT_SHARE + TUFT_SHARE) * near),
                      .looks = pass->behind->cells[far_m],
                      .paler = pass->behind->cells[far_m + 1] };
}

/* Fills column i with land up to the point `land`. Often that is less than a row higher than the
 * land before it, and then there is nothing to fill. */
static void rise_to(const SidePass *pass, SideColumns *c, int32_t i, const PostRow *row,
                    LandBehind land) {
    const int32_t edge = edge_of(pass->frame, land.at.z), top = full_row_under(edge);
    if (land.at.y - c->last_y[i] > HIDDEN_VALLEY_M) {
        draw_crest(pass, c, i);
    }
    if (top < c->top_row[i]) {
        const float slope = sqrtf(land.to_east * land.to_east + land.to_north * land.to_north);
        const float frayed = slope + (unit_from_u32(land.key) - 0.5f) * FRAY_SLOPE;
        const Vec2 at_m = { land.at.x, land.at.y };
        /* PERF: rock whatever the map says, so not asked: 0.58 -> 0.47 ms for a picture of rock */
        const int32_t soil = frayed > GROUND_ROCK_SLOPE
                                 ? GROUND_EARTH
                                 : BIOME_GROUND[biomes_spot(pass->biomes, at_m, land.key)];
        const GroundPlace place = { land.at.z - pass->terrain->sea_level_m, frayed, 0, soil };
        c->paper[i] = far_paper(ground_material_at(place));
        fill_behind(pass, c, i, row, land, top);
        c->top_row[i] = top;
    }
    c->highest_m[i] = land.at.z;
    c->edge[i] = edge;
    c->last_y[i] = land.at.y;
    if (land.has_profile) {
        const Cell line = row->looks[c->paper[i]][BEHIND_PROFILE].cell;
        const int32_t col = FINE_SCALE * (c->col + i);
        put_line(pass, (CellPos){ col, edge - 1 }, land.at.y, line);
        put_line(pass, (CellPos){ col + 1, edge - 1 }, land.at.y, line);
    }
}

/* The rows from `top` to those that are full already. Each cell takes its next colour at a moment
 * of its own, or all the land would turn a shade paler in the same frame, once for every metre she
 * walks.
 * PERF: the random bits are compared as numbers, no float is made per cell. */
static void fill_behind(const SidePass *pass, const SideColumns *c, int32_t i, const PostRow *row,
                        LandBehind land, int32_t top) {
    Grid *g = pass->grid;
    const float tone = LEVEL_TONE + WEST_TONES * land.to_east + STEEP_TONES * land.to_north;
    const int32_t tone_steps = (int32_t)(clampf(tone, 0, BEHIND_TONES - 1) * TONE_STEPS);
    const bool is_turf = c->paper[i] == GROUND_TURF;
    const uint32_t tufts_below = is_turf ? row->tufts_below : 0;
    const uint32_t dots_below = is_turf ? row->dots_below : 0;
    const FlaggedCell *looks = row->looks[c->paper[i]], *paler = row->paler[c->paper[i]];
    const uint32_t key = land.key + (uint32_t)pass->frame->origin_row;
    const int32_t last = c->top_row[i] < g->rows ? c->top_row[i] : g->rows;
    for (int32_t at_row = top < 0 ? 0 : top; at_row < last; at_row++) {
        const uint32_t bits = hash_u32(key + (uint32_t)at_row), other_bits = ~bits;
        int32_t mark = (tone_steps + (int32_t)(bits & (TONE_STEPS - 1))) / TONE_STEPS;
        mark = other_bits < tufts_below ? BEHIND_TUFT : mark;
        mark = other_bits < dots_below ? BEHIND_DOT : mark;
        const FlaggedCell cell = (bits < row->paler_below ? paler : looks)[mark];
        const int32_t at = c->col + i + at_row * g->cols;
        g->cells[at] = cell.cell;
        g->flags[at] = cell.flags;
        g->depth_m[at] = land.at.y;
    }
}

/* all random numbers below it are that share of them */
static uint32_t random_below(float share) {
    return (uint32_t)(clampf(share, 0, UNIT_MAX) * (float)(1 << UNIT_BITS)) << (32 - UNIT_BITS);
}

/* The lines run along the land from west to east every few metres, as the furrows of a field would,
 * so they rise and fall with it and lie closer where it is farther off or flatter. The noise says
 * where there is a piece of one. */
static void lay_profile(const SidePass *pass, const SideColumns *c, float y, float *out_noise) {
    const float cells = PROFILE_M * fmaxf(pass->frame->cpm, PROFILE_CPM); /* long */
    noise2_row(out_noise, c->count,
               (NoiseRow){ c->x[0] * pass->frame->cpm / cells, y, 1 / cells, SALT_PROFILE });
}

/* the line along the upper edge of the land that column i shows last */
static void draw_crest(const SidePass *pass, const SideColumns *c, int32_t i) {
    if (c->edge[i] == NO_EDGE) {
        return;
    }
    const float behind_m = c->last_y[i] - pass->frame->focus.y;
    const Cell line = look_behind(pass, behind_m, c->paper[i], BEHIND_CREST).cell;
    for (int32_t k = 0; k < FINE_SCALE; k++) {
        const int32_t col = FINE_SCALE * (c->col + i) + k;
        put_line(pass, (CellPos){ col, c->edge[i] - 1 }, c->last_y[i], line);
        fill_half_row(pass, (CellPos){ col, c->edge[i] }, c->top_row[i], c->last_y[i]);
    }
}

/* On the figure grid; what lies behind it shows round it. Like the world's cells it hides only what
 * is farther off by more than DEPTH_EPSILON_M, or it would cut off the feet that stand on it. */
static void put_line(const SidePass *pass, CellPos at, float depth_m, Cell line) {
    grid_put_depth(pass->fine, at, depth_m + DEPTH_EPSILON_M, line);
}

/* figure cells from `from` down to the first full row, in the colour of what that row shows */
static void fill_half_row(const SidePass *pass, CellPos from, int32_t top_row, float depth_m) {
    const CellPos under = { from.col / FINE_SCALE, top_row };
    if (!grid_contains(pass->grid, under)) {
        return;
    }
    const int32_t index = under.col + under.row * pass->grid->cols;
    FlaggedCell earth = { pass->grid->cells[index], pass->grid->flags[index] };
    earth.cell.glyph = GLYPH_PAPER;
    for (int32_t row = from.row; row < FINE_SCALE * top_row; row++) {
        grid_put_flagged(pass->fine, (CellPos){ from.col, row }, depth_m + DEPTH_EPSILON_M, earth);
    }
}

static FlaggedCell look_behind(const SidePass *pass, float behind_m, int32_t paper, int32_t mark) {
    return pass->behind->cells[(int32_t)clampf(behind_m, 0, BEHIND_MAX_M)][paper][mark];
}

/* from the side grass covers the earth, and what grows under the trees their litter */
static int32_t far_paper(GroundMaterial material) {
    const bool is_green = material == GROUND_EARTH || material == GROUND_LITTER;
    return is_green ? GROUND_TURF : (int32_t)material;
}

/* exact, in rows of the world grid */
static float row_of(const ViewFrame *f, float height_m) {
    return view_project(f, (Vec3){ 0, f->focus.y, height_m }).row;
}

static int32_t edge_of(const ViewFrame *f, float height_m) {
    return floor_to_i32((f->origin.z - height_m) * f->row_per_z_m * FINE_SCALE + 0.5f);
}

static int32_t full_row_under(int32_t edge) {
    return floor_to_i32((float)(edge + 1) / FINE_SCALE);
}
