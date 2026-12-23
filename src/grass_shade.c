/* what grass does to the ground under it in the picture from above: its shade, and the mat of the
 * shoots that were trodden flat */
#include "grass_draw.h"
#include "grass_trail.h"

/* how much of the light on the ground the grass over it takes away */
#define CANOPY_SHADE 0.8f
/* flat shoots cover the soil and lie in the light: blades and the gaps between them */
static const Rgb MAT_COLOUR = { 22, 42, 17 };

typedef struct {
    float cover; /* share of it under grass, worn or not */
    float mat;   /* and under shoots that lie */
} Ground;

static void shade_row(const Grass *grass, const ViewFrame *frame, Grid *world, int32_t row);
static Ground ground_at(const Grass *grass, GroundTaps taps);
static bool is_any(const uint8_t *field, GroundTaps taps);
static Cell shaded(Cell cell, Ground ground);

void grass_shade_ground(const Grass *grass, const ViewFrame *frame, Grid *world) {
    if (!grass_has_blades_to_show(grass, frame)) {
        return;
    }
    for (int32_t row = 0; row < world->rows; row++) {
        shade_row(grass, frame, world, row);
    }
}

/* One sample for every two cells side by side: together they are as high as they are wide.
 * PERF: 0.30 -> 0.16 ms per frame against a sample for each. */
static void shade_row(const Grass *grass, const ViewFrame *frame, Grid *world, int32_t row) {
    const GroundRect bounds = ground_bounds(grass->grid);
    const int32_t row_start = row * world->cols;
    const int32_t first = -(frame->origin_col & 1); /* the same pairs wherever the picture begins */
    for (int32_t col = first; col < world->cols; col += 2) {
        const int32_t west = row_start + (col > 0 ? col : 0);
        const int32_t east = row_start + (col + 1 < world->cols ? col + 1 : col);
        const ScreenPos middle = { (float)col + 1, (float)row + 0.5f, world->depth_m[west] };
        const Vec3 at = view_unproject(frame, middle);
        const Vec2 pos = { at.x, at.y };
        if (!ground_rect_contains(bounds, ground_cell_of(pos))) {
            continue;
        }
        const GroundTaps taps = ground_taps(grass->grid, pos);
        const Ground ground = ground_at(grass, taps);
        if (ground.cover > 0) {
            for (int32_t i = west; i <= east; i++) {
                world->cells[i] = shaded(world->cells[i], ground);
            }
        }
    }
}

/* PERF: grass from above 1.20 -> 1.15 ms by blending the trail only where there is one. */
static Ground ground_at(const Grass *grass, GroundTaps taps) {
    const float cover = ground_sample_u8(grass->cover, taps) * (1.0f / UINT8_MAX);
    if (!is_any(grass->wear, taps) && !is_any(grass->lying, taps)) {
        return (Ground){ cover, 0 };
    }
    const float left = cover * (1 - ground_sample_u8(grass->wear, taps) * (1.0f / UINT8_MAX));
    return (Ground){ left,
                     left * grass_lying_share((uint8_t)ground_sample_u8(grass->lying, taps)) };
}

static bool is_any(const uint8_t *field, GroundTaps taps) {
    return (field[taps.sw] | field[taps.se] | field[taps.nw] | field[taps.ne]) != 0;
}

static Cell shaded(Cell cell, Ground ground) {
    const float light = (1 - CANOPY_SHADE * ground.cover) * (1 - ground.mat);
    return (Cell){ .glyph = cell.glyph,
                   .r = (uint8_t)((float)cell.r * light + (float)MAT_COLOUR.r * ground.mat),
                   .g = (uint8_t)((float)cell.g * light + (float)MAT_COLOUR.g * ground.mat),
                   .b = (uint8_t)((float)cell.b * light + (float)MAT_COLOUR.b * ground.mat) };
}
