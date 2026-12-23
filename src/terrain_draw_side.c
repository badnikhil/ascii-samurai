#include "terrain_draw.h"

#include <math.h>

#include "ground_look.h"
#include "hash.h"

#define SLOPE_GLYPH_THRESHOLD 0.3f /* metres of rise per metre before the surface shows / or \ */
#define HIDDEN_VALLEY_M 1.5f /* land that comes back into sight after this has a ridge before */
#define TUFT_SHARE 0.10f
#define MARKED_SHARE 0.16f /* the tufts, and the rest are dots */
#define PALE_ABOVE 0.6f
#define FRAY_SLOPE 0.15f
#define STREAM_BLEND 0.35f /* what blending would leave of a stream at its own post */
#define NO_CELL (-1)
#define NO_LINE (-1)
#define SALT_BEHIND 0x62656869u

typedef struct {
    const Terrain *terrain;
    const ViewFrame *frame;
    Grid *grid;
    const GroundPalette *palette;
    const BehindPalette *behind;
    const GroundSheet *sheet; /* covers the rows of the cut */
    LookLattice lattice;
    float wave_s;
} SidePass;

/* Some columns side by side, worked on together. The cut is made of the first fields; the last ones
 * follow the land behind it, from near to far. */
typedef struct {
    int32_t col, count; /* on the grid */
    float x[GROUND_LOOK_COLS], surface_m[GROUND_LOOK_COLS];
    int32_t surface_row[GROUND_LOOK_COLS]; /* of the ground, also under water */
    int32_t material[GROUND_LOOK_COLS];
    float soil_m[GROUND_LOOK_COLS];

    float highest_m[GROUND_LOOK_COLS]; /* the highest thing so far */
    int32_t top_row[GROUND_LOOK_COLS]; /* the row it reaches */
    float last_y[GROUND_LOOK_COLS];    /* how far north the land there is */
    int32_t paper[GROUND_LOOK_COLS];   /* what it is made of */
    int32_t line[GROUND_LOOK_COLS];    /* along its upper edge, 0 .. 3 */
} SideColumns;

typedef struct { /* where columns lie between the posts, with one column more on each side */
    int32_t count, west[GROUND_LOOK_COLS + 2];
    float part[GROUND_LOOK_COLS + 2]; /* 0..1 of the way to the post east of it */
} PostsOfColumns;

static int32_t cut_top(const SidePass *pass);
static void cut_surface(const SidePass *pass, SideColumns *c);
static void draw_section(const SidePass *pass, const SideColumns *c);
static void draw_sea(const SidePass *pass, SideColumns *c);
static LookSpan span_of(const SidePass *pass, const SideColumns *c, int32_t row);
static const CutCode *codes_of(const SidePass *pass, const SideColumns *c, int32_t row);
static void put_row(const SidePass *pass, const SideColumns *c, int32_t row, const int32_t *cells);
static void draw_land_behind(const SidePass *pass, SideColumns *c);
static void lay_heights_behind(const Terrain *t, const PostsOfColumns *at, float y,
                               float *out_heights);
static PostsOfColumns posts_of(const SidePass *pass, const SideColumns *c);
static void rise_to(const SidePass *pass, SideColumns *c, int32_t i, Vec3 land, Vec2 rise);
static int32_t mark_behind(uint32_t key);
static void draw_edge(const SidePass *pass, const SideColumns *c, int32_t i,
                      const FlaggedCell *beyond);
static int32_t far_paper(GroundMaterial material);
static int32_t line_of(float slope);
static int32_t row_of(const ViewFrame *f, float height_m);

void terrain_draw_side(const Terrain *t, const SimClock *clock, const ViewFrame *f, ViewOut *out) {
    const SidePass pass = {
        .terrain = t,
        .frame = f,
        .grid = &out->world,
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
    const float y = f->focus.y;
    for (int32_t i = 0; i < c->count; i++) {
        const float x = look_x(&pass->lattice, f->origin_col + c->col + i);
        const float to_east = terrain_height(t, x + 0.5f, y) - terrain_height(t, x - 0.5f, y);
        const float to_north = terrain_height(t, x, y + 0.5f) - terrain_height(t, x, y - 0.5f);
        const float surface_m = terrain_height(t, x, y);
        const GroundPlace place = { surface_m - t->sea_level_m,
                                    sqrtf(to_east * to_east + to_north * to_north),
                                    sqrtf(terrain_catchment_m2(t, x, y)) * STREAM_BLEND };
        c->x[i] = x;
        c->surface_m[i] = surface_m;
        c->surface_row[i] = row_of(f, surface_m);
        c->material[i] = (int32_t)ground_material_at(place);
        c->soil_m[i] = ground_soil_m(place);
        c->highest_m[i] = surface_m;
        c->top_row[i] = c->surface_row[i];
        c->last_y[i] = y;
        c->paper[i] = far_paper(ground_material_at(place));
        c->line[i] = line_of(to_east);
    }
}

/* everything in the cut is at the depth of the focus */
static void draw_section(const SidePass *pass, const SideColumns *c) {
    const ViewFrame *f = pass->frame;
    int32_t top = f->rows;
    for (int32_t i = 0; i < c->count; i++) {
        top = c->surface_row[i] + 1 < top ? c->surface_row[i] + 1 : top;
    }
    top = top < 0 ? 0 : top;
    for (int32_t row = top; row < f->rows; row++) {
        float deep_m[GROUND_LOOK_COLS];
        int32_t cells[GROUND_LOOK_COLS];
        for (int32_t i = 0; i < c->count; i++) {
            deep_m[i] = ((float)(row - c->surface_row[i]) - 0.5f) / f->rpm;
            cells[i] = NO_CELL;
        }
        const CutRow cut = { deep_m, c->soil_m, c->material, codes_of(pass, c, row) };
        ground_section_row(&pass->lattice, pass->terrain->sea_level_m, span_of(pass, c, row), cut,
                           cells);
        put_row(pass, c, row, cells);
    }
}

/* From the surface down to the row of the bed. All of it is
 * solid, the row of the waves too, or stars would shine under them. */
static void draw_sea(const SidePass *pass, SideColumns *c) {
    const ViewFrame *f = pass->frame;
    const float sea_level_m = pass->terrain->sea_level_m;
    int32_t bottom = -1;
    for (int32_t i = 0; i < c->count; i++) {
        if (c->surface_m[i] < sea_level_m) {
            bottom = c->surface_row[i] > bottom ? c->surface_row[i] : bottom;
        }
    }
    if (bottom < 0) {
        return;
    }
    const int32_t surface_row = row_of(f, sea_level_m);
    bottom = bottom < f->rows ? bottom : f->rows - 1;
    for (int32_t row = surface_row < 0 ? 0 : surface_row; row <= bottom; row++) {
        float deep_m[GROUND_LOOK_COLS];
        int32_t cells[GROUND_LOOK_COLS];
        for (int32_t i = 0; i < c->count; i++) {
            const bool is_water = c->surface_m[i] < sea_level_m && row <= c->surface_row[i];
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
    for (int32_t i = 0; i < c->count; i++) {
        if (c->surface_m[i] < sea_level_m) { /* the line of the bed, then only the land above */
            draw_edge(pass, c, i, pass->behind->cells[0][GROUND_SEA]);
            c->highest_m[i] = sea_level_m;
            c->top_row[i] = surface_row;
            c->line[i] = NO_LINE;
        }
    }
}

static LookSpan span_of(const SidePass *pass, const SideColumns *c, int32_t row) {
    return (LookSpan){ pass->frame->origin_col + c->col, pass->frame->origin_row + row, c->count };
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

/* The land that rises above the cut further back, near to far, so a hill hides who stands behind
 * it. Between two rows of posts the height is linear in y, so its highest points are at the
 * posts: one sample per metre misses no ridge. A cell takes the depth of the first land to reach
 * it.
 * PERF: about 30 rows of posts a frame and most samples are not higher, so that is one float
 * compare before any projection. */
static void draw_land_behind(const SidePass *pass, SideColumns *c) {
    const float near_y = ceilf(pass->frame->focus.y), far_y = pass->frame->slab_far_y_m;
    float rows[2][GROUND_LOOK_COLS + 2], *nearer = rows[0], *here = rows[1];
    const PostsOfColumns at = posts_of(pass, c);
    lay_heights_behind(pass->terrain, &at, near_y - 1, nearer);
    for (float y = near_y; y <= far_y; y++) {
        lay_heights_behind(pass->terrain, &at, y, here);
        for (int32_t i = 0; i < c->count; i++) {
            if (here[i + 1] > c->highest_m[i]) {
                const Vec2 rise = { (here[i + 2] - here[i]) * pass->frame->cpm / 2,
                                    here[i + 1] - nearer[i + 1] };
                rise_to(pass, c, i, (Vec3){ c->x[i], y, here[i + 1] }, rise);
            }
        }
        float *recycled = nearer;
        nearer = here;
        here = recycled;
    }
    for (int32_t i = 0; i < c->count; i++) {
        draw_edge(pass, c, i, NULL);
    }
}

/* Along the row of posts at y, a whole number of metres, so that the height is linear between two
 * posts. PERF: the whole side view 0.20 -> 0.17 ms against calling terrain_height. */
static void lay_heights_behind(const Terrain *t, const PostsOfColumns *at, float y,
                               float *out_heights) {
    const int32_t post = (int32_t)clampf(y, 0, (float)(t->posts_y - 1));
    const float *posts = t->height + (ptrdiff_t)post * t->posts_x;
    for (int32_t i = 0; i < at->count; i++) {
        const float west = posts[at->west[i]], east = posts[at->west[i] + 1];
        out_heights[i] = west + (east - west) * at->part[i];
    }
}

static PostsOfColumns posts_of(const SidePass *pass, const SideColumns *c) {
    PostsOfColumns at;
    at.count = c->count + 2;
    for (int32_t i = 0; i < at.count; i++) {
        const float x = look_x(&pass->lattice, pass->frame->origin_col + c->col - 1 + i);
        const float on_ground = terrain_clamp(x, pass->terrain->last_x_m);
        at.west[i] = (int32_t)on_ground;
        at.part[i] = on_ground - (float)at.west[i];
    }
    return at;
}

/* fills column i with land up to the point `land`, where it rises by `rise` a metre */
static void rise_to(const SidePass *pass, SideColumns *c, int32_t i, Vec3 land, Vec2 rise) {
    const ViewFrame *f = pass->frame;
    Grid *g = pass->grid;
    const int32_t col = c->col + i;
    const uint32_t key = hash2_u32(f->origin_col + col, (int32_t)land.y, SALT_BEHIND);
    const float fray = unit_from_u32(key) - 0.5f;
    const GroundPlace place = { land.z - pass->terrain->sea_level_m,
                                sqrtf(rise.x * rise.x + rise.y * rise.y) + fray * FRAY_SLOPE, 0 };
    const int32_t paper = far_paper(ground_material_at(place));
    const int32_t far_m = (int32_t)clampf(land.y - f->focus.y, 0, BEHIND_MAX_M);
    const FlaggedCell *looks = pass->behind->cells[far_m][paper];
    if (c->last_y[i] == f->focus.y || land.y - c->last_y[i] > HIDDEN_VALLEY_M) {
        draw_edge(pass, c, i, looks);
    }
    const int32_t landed = row_of(f, land.z);
    const int32_t last = c->top_row[i] < g->rows ? c->top_row[i] : g->rows;
    for (int32_t row = landed < 0 ? 0 : landed; row < last; row++) {
        const FlaggedCell cell = looks[mark_behind(key + (uint32_t)(f->origin_row + row))];
        const int32_t at = col + row * g->cols;
        g->cells[at] = cell.cell;
        g->flags[at] = cell.flags;
        g->depth_m[at] = land.y;
    }
    c->highest_m[i] = land.z;
    c->top_row[i] = landed < c->top_row[i] ? landed : c->top_row[i];
    c->last_y[i] = land.y;
    c->paper[i] = paper;
    c->line[i] = line_of(rise.x);
}

static int32_t mark_behind(uint32_t key) {
    const float chance = unit_from_u32(hash_u32(key));
    if (chance > MARKED_SHARE) {
        return chance > PALE_ABOVE ? BEHIND_PALE : BEHIND_PLAIN;
    }
    return chance < TUFT_SHARE ? BEHIND_TUFT : BEHIND_DOT;
}

/* The line along the upper edge of what column i shows so far: of the cut, a bright one, or of land
 * behind it. `beyond` are the looks of what shows above the line, NULL for the sky. */
static void draw_edge(const SidePass *pass, const SideColumns *c, int32_t i,
                      const FlaggedCell *beyond) {
    Grid *g = pass->grid;
    const CellPos at = { c->col + i, c->top_row[i] };
    if (c->line[i] == NO_LINE || !grid_contains(g, at)) {
        return;
    }
    const bool is_cut = c->last_y[i] == pass->frame->focus.y;
    const int32_t far_m = (int32_t)(c->last_y[i] - pass->frame->focus.y);
    const FlaggedCell *looks = beyond ? beyond : pass->behind->cells[far_m][c->paper[i]];
    const FlaggedCell line = looks[(is_cut ? BEHIND_EDGE : BEHIND_CREST) + c->line[i]];
    const int32_t index = at.col + at.row * g->cols;
    g->cells[index] = line.cell;
    g->flags[index] = beyond ? line.flags : 0;
    g->depth_m[index] = c->last_y[i];
}

/* from the side grass covers the earth */
static int32_t far_paper(GroundMaterial material) {
    return material == GROUND_EARTH ? GROUND_TURF : (int32_t)material;
}

static int32_t line_of(float slope) {
    const bool is_steep = fabsf(slope) > SLOPE_GLYPH_THRESHOLD;
    return !is_steep ? 0 : slope > 0 ? 1 : 3;
}

static int32_t row_of(const ViewFrame *f, float height_m) {
    return floor_to_i32(view_project(f, (Vec3){ 0, f->focus.y, height_m }).row);
}
