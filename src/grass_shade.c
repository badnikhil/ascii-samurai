/* what grass does to the ground under it in the picture from above: its shade, and the mat of the
 * shoots that were trodden flat */
#include "grass_draw.h"
#include "grass_trail.h"

/* how much of the light on the ground the grass over it takes away */
#define CANOPY_SHADE 0.8f
/* flat shoots cover the soil and lie in the light: blades and the gaps between them */
static const Rgb MAT_COLOUR = { 22, 42, 17 };

static void shade_row(const Grass *grass, const ViewFrame *frame, Grid *world, int32_t row);
static Cell shaded(Cell ground, float light, float mat);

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
        const float left = 1 - ground_sample_u8(grass->wear, taps) * (1.0f / UINT8_MAX);
        const float cover = ground_sample_u8(grass->cover, taps) * left * (1.0f / UINT8_MAX);
        if (cover > 0) {
            const float level = ground_sample_u8(grass->lying, taps);
            const float mat = level >= 1 ? cover * grass_lying_share((uint8_t)level) : 0;
            for (int32_t i = west; i <= east; i++) {
                world->cells[i] = shaded(world->cells[i], 1 - CANOPY_SHADE * cover, mat);
            }
        }
    }
}

static Cell shaded(Cell ground, float light, float mat) {
    const float bare = light * (1 - mat);
    return (Cell){ .glyph = ground.glyph,
                   .r = (uint8_t)((float)ground.r * bare + (float)MAT_COLOUR.r * mat),
                   .g = (uint8_t)((float)ground.g * bare + (float)MAT_COLOUR.g * mat),
                   .b = (uint8_t)((float)ground.b * bare + (float)MAT_COLOUR.b * mat) };
}
