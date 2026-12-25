#include "terrain_side.h"

#include <math.h>

#include "ground_sea.h"

#define STREAM_BLEND 0.35f /* what blending would leave of a stream at its own post */
#define NO_CELL (-1)
#define LEVEL_LINE ('_' - GLYPH_FIRST) /* its ink spans the cell along the lower edge */

static int32_t cut_top(const SidePass *pass);
static void cut_surface(const SidePass *pass, SideColumns *c);
static void draw_section(const SidePass *pass, const SideColumns *c);
static void draw_sea(const SidePass *pass, SideColumns *c);
static LookSpan span_of(const SidePass *pass, const SideColumns *c, int32_t row);
static const CutCode *codes_of(const SidePass *pass, const SideColumns *c, int32_t row);
static void put_row(const SidePass *pass, const SideColumns *c, int32_t row, const int32_t *cells);
static void draw_cut_line(const SidePass *pass, const SideColumns *c);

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
        terrain_draw_behind(&pass, &columns);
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
        c->cut_edge[k] = side_edge_of(f, terrain_height(t, x, y));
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
        c->surface_row[i] = side_row_of(f, surface_m);
        c->material[i] = (int32_t)ground_material_at(place);
        c->soil_m[i] = ground_soil_m(place);
        c->highest_m[i] = surface_m;
        c->top_row[i] = side_full_row_under(west > east ? west : east);
        c->edge[i] = NO_EDGE;
        c->last_y[i] = y;
        c->paper[i] = side_far_paper(ground_material_at(place));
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
    const int32_t surface_row = floor_to_i32(side_row_of(f, sea_level_m));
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
        const Cell ink = side_look_behind(pass, 0, c->paper[i], BEHIND_EDGE).cell;
        const Rgb colour = { ink.r, ink.g, ink.b };
        const uint8_t slant = east < here   ? GLYPH_STROKE_SLASH
                              : west < here ? GLYPH_STROKE_BACKSLASH
                                            : LEVEL_LINE;
        side_put_line(pass, (CellPos){ col, here - 1 }, depth_m, cell_glyph(slant, colour));
        const int32_t up_to = east < here ? east : west < here ? west : here;
        for (int32_t row = here - 2; row >= up_to && row >= 0; row--) { /* a face */
            side_put_line(pass, (CellPos){ col, row }, depth_m,
                          cell_glyph(GLYPH_STROKE_BAR, colour));
        }
        side_fill_half_row(pass, (CellPos){ col, here }, c->top_row[i], depth_m);
    }
}

void side_fill_half_row(const SidePass *pass, CellPos from, int32_t top_row, float depth_m) {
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
