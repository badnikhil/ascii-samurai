#include "water_draw.h"

#include <math.h>

#include "ground_sea.h"

/* How much of a thing's colour comes through the water, red, green and blue: at once behind the
 * surface, and by what that shrinks with every metre below it. The rest is the water's own colour.
 * By eye; real water is clearer, but then nobody would see that she is in it. */
static const Rgbf SEEN_AT_SURFACE = { 0.42f, 0.56f, 0.62f };
static const Rgbf DIMMED_PER_M = { 0.45f, 0.22f, 0.16f };

typedef struct { /* a grid of figures over the cut */
    const Terrain *terrain;
    const ViewFrame *frame; /* of this grid */
    Grid *grid;
    int32_t scale;   /* it is so many times finer than the world grid */
    float nearest_m; /* all that is drawn at this depth or farther off is the ground's */
} FigureLayer;

typedef struct {       /* the row of the world grid that shows the surface */
    const Cell *cells; /* NULL: it is above the picture */
    int32_t cols;
    float middle_z_m, left_x_m;
} SurfaceRow;

typedef struct { /* how the water changes the colours in one row */
    Rgbf keeps, adds;
} Murk;

static void lay_water_over(const FigureLayer *layer, const SurfaceRow *surface,
                           const GroundPalette *palette);
static int32_t row_of_surface(const FigureLayer *layer, float z_m);
static bool has_figure(const FigureLayer *layer, int32_t row);
static bool is_in_water(const FigureLayer *layer, CellPos at);
static Cell surface_over(const FigureLayer *layer, const SurfaceRow *surface, int32_t col);
static Murk murk_at(const GroundPalette *palette, float deep_m);
static Cell seen_through(const Murk *murk, Cell cell);

void water_draw_side(const Terrain *t, const ViewFrame *f, ViewOut *out) {
    if (t->sea_level_m <= t->min_height_m) {
        return;
    }
    const int32_t row = floor_to_i32((f->origin.z - t->sea_level_m) * f->row_per_z_m);
    if (row >= f->rows) {
        return;
    }
    const Cell *cells = row < 0 ? NULL : out->world.cells + row * out->world.cols;
    const SurfaceRow surface = { cells, out->world.cols,
                                 f->origin.z - ((float)row + 0.5f) * f->z_per_row_m, f->origin.x };
    const float ground_m = f->focus.y + DEPTH_EPSILON_M; /* as terrain_draw_side draws its line */
    const ViewFrame hers = view_hero_frame(f);
    const FigureLayer figures = { t, f, &out->fine, FINE_SCALE, ground_m };
    const FigureLayer hero = { t, &hers, &out->hero, HERO_SCALE, ground_m };
    lay_water_over(&figures, &surface, out->ground_palette);
    lay_water_over(&hero, &surface, out->ground_palette);
}

/* PERF: rows without a figure are found by one vector compare per eight cells */
static void lay_water_over(const FigureLayer *layer, const SurfaceRow *surface,
                           const GroundPalette *palette) {
    const Grid *g = layer->grid;
    const float m_per_row = layer->frame->z_per_row_m / (float)layer->scale;
    const int32_t surface_row = row_of_surface(layer, surface->middle_z_m);
    for (int32_t row = surface_row < 0 ? 0 : surface_row; row < g->rows; row++) {
        if (!has_figure(layer, row)) {
            continue;
        }
        const Murk murk = murk_at(palette, (float)(row - surface_row) * m_per_row);
        for (int32_t col = 0; col < g->cols; col++) {
            Cell *cell = &g->cells[col + row * g->cols];
            if (cell->glyph != GLYPH_NONE && is_in_water(layer, (CellPos){ col, row })) {
                *cell = row == surface_row ? surface_over(layer, surface, col)
                                           : seen_through(&murk, *cell);
            }
        }
    }
}

/* the row whose middle is nearest */
static int32_t row_of_surface(const FigureLayer *layer, float z_m) {
    const ViewFrame *f = layer->frame;
    return floor_to_i32((f->origin.z - z_m) * f->row_per_z_m * (float)layer->scale);
}

static bool has_figure(const FigureLayer *layer, int32_t row) {
    const float *depth_m = layer->grid->depth_m + row * layer->grid->cols;
    const float nearest_m = layer->nearest_m;
    int32_t figures = 0;
    for (int32_t col = 0; col < layer->grid->cols; col++) {
        figures += depth_m[col] < nearest_m;
    }
    return figures > 0;
}

/* nearer than the ground of the cut, where that lies under water */
static bool is_in_water(const FigureLayer *layer, CellPos at) {
    const ViewFrame *f = layer->frame;
    const float x = f->origin.x + ((float)at.col + 0.5f) * f->m_per_col / (float)layer->scale;
    return layer->grid->depth_m[at.col + at.row * layer->grid->cols] < layer->nearest_m &&
           terrain_height(layer->terrain, x, f->focus.y) < layer->terrain->sea_level_m;
}

/* a piece of the line of the waves, as bright as the wave there */
static Cell surface_over(const FigureLayer *layer, const SurfaceRow *surface, int32_t col) {
    const ViewFrame *f = layer->frame;
    const float x = f->origin.x + ((float)col + 0.5f) * f->m_per_col / (float)layer->scale;
    const int32_t at = floor_to_i32((x - surface->left_x_m) * f->cpm);
    Cell wave = surface->cells[at < 0 ? 0 : at < surface->cols ? at : surface->cols - 1];
    wave.glyph = GLYPH_BOX_H;
    return wave;
}

static Murk murk_at(const GroundPalette *palette, float deep_m) {
    const Rgb water = ground_sea_colour(palette, deep_m);
    const Rgbf keeps = { SEEN_AT_SURFACE.r * expf(-DIMMED_PER_M.r * deep_m),
                         SEEN_AT_SURFACE.g * expf(-DIMMED_PER_M.g * deep_m),
                         SEEN_AT_SURFACE.b * expf(-DIMMED_PER_M.b * deep_m) };
    return (Murk){ keeps,
                   { (float)water.r * (1 - keeps.r), (float)water.g * (1 - keeps.g),
                     (float)water.b * (1 - keeps.b) } };
}

static Cell seen_through(const Murk *murk, Cell cell) {
    const Rgb mixed = { (uint8_t)((float)cell.r * murk->keeps.r + murk->adds.r),
                        (uint8_t)((float)cell.g * murk->keeps.g + murk->adds.g),
                        (uint8_t)((float)cell.b * murk->keeps.b + murk->adds.b) };
    return cell_glyph(cell.glyph, mixed);
}
