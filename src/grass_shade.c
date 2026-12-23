/* what grass does to the ground under it in the picture from above: its shade, and the mat of the
 * shoots that were trodden flat */
#include "grass_draw.h"
#include "grass_trail.h"

/* the bare ground's own colour where nothing is drawn (eye.c), and how much of its light the grass
 * over it takes away. The shade is painted in this colour whatever the ground's is: once snow or
 * ash colour the ground, darken what is there instead. */
static const Rgb SOIL_COLOUR = { 28, 27, 24 };
#define CANOPY_SHADE 0.8f
/* flat shoots cover the soil and lie in the light: blades and the gaps between them */
static const Rgb MAT_COLOUR = { 22, 42, 17 };

enum { LEVELS = UINT8_MAX + 1 };

typedef struct {         /* by the byte that a field holds */
    Rgb soil[LEVELS];    /* the shaded soil, by the cover */
    float share[LEVELS]; /* of the shoots that lie, by the level */
} Tones;

static Tones tones_make(void);
static void shade_row(const Grass *grass, const ViewFrame *frame, Grid *world, int32_t row,
                      const Tones *tones);
static Rgb blend(Rgb a, Rgb b, float t);

void grass_shade_ground(const Grass *grass, const ViewFrame *frame, Grid *world) {
    if (!grass_has_blades_to_show(grass, frame)) {
        return;
    }
    const Tones tones = tones_make();
    for (int32_t row = 0; row < world->rows; row++) {
        shade_row(grass, frame, world, row, &tones);
    }
}

static Tones tones_make(void) {
    Tones tones;
    for (int32_t level = 0; level < LEVELS; level++) {
        const float light = 1 - CANOPY_SHADE * (float)level / UINT8_MAX;
        tones.soil[level] = rgb_scaled(SOIL_COLOUR, light);
        tones.share[level] = grass_lying_share((uint8_t)level);
    }
    return tones;
}

/* One sample for every two cells side by side: together they are as high as they are wide.
 * PERF: 0.30 -> 0.16 ms per frame against a sample for each. */
static void shade_row(const Grass *grass, const ViewFrame *frame, Grid *world, int32_t row,
                      const Tones *tones) {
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
        const float cover = ground_sample_u8(grass->cover, taps) * left;
        if (cover >= 1) {
            const float flat = tones->share[(int32_t)ground_sample_u8(grass->lying, taps)];
            const Rgb colour =
                blend(tones->soil[(int32_t)cover], MAT_COLOUR, flat * cover * (1.0f / UINT8_MAX));
            world->cells[west] = world->cells[east] = cell_glyph(GLYPH_FILL, colour);
        }
    }
}

static Rgb blend(Rgb a, Rgb b, float t) {
    return (Rgb){ (uint8_t)lerpf(a.r, b.r, t), (uint8_t)lerpf(a.g, b.g, t),
                  (uint8_t)lerpf(a.b, b.b, t) };
}
