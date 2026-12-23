/* sky_view: where a direction of the sky lies on the screen of the side view, and the one way to
 * write into ViewOut.sky. The sky is infinitely far: it does not scroll with the camera and does
 * not grow with the zoom, and its horizon stands at the height of the ground under the hero.
 *
 * The projection is stereographic, looking due north at the horizon: the horizon is a straight
 * line, due east and west lie on the screen's edges, groups of stars keep their shape as they turn,
 * and the sky fills the corners. */
#ifndef SKY_VIEW_H
#define SKY_VIEW_H
#include <stdint.h>

#include "grid.h"
#include "vec.h"
#include "view.h"
#include "view_side.h"

typedef struct { /* one frame's sky: the screen point of due north on the horizon, and the scale */
    float col, row;
    float cols_per_unit; /* columns from there to due east */
} SkyFrame;

static inline SkyFrame sky_frame_of(const ViewFrame *f) {
    const float half = (float)(f->cols - 1) * 0.5f; /* without the spare column */
    return (SkyFrame){ half, floorf((float)f->rows * HORIZON_FRACTION), half };
}

/* `toward` is a unit vector, x east, y north, z up; not for due south, which has no place */
static inline ScreenPos sky_project(SkyFrame sky, Vec3 toward, float depth_m) {
    const float cols_per_metre = sky.cols_per_unit / (1 + toward.y);
    return (ScreenPos){ sky.col + toward.x * cols_per_metre,
                        sky.row - toward.z * cols_per_metre / CELL_ASPECT, depth_m };
}

/* the way back from sky_project */
static inline Vec3 sky_direction_at(SkyFrame sky, ScreenPos at) {
    const float right = (at.col - sky.col) / sky.cols_per_unit;
    const float up = (sky.row - at.row) * CELL_ASPECT / sky.cols_per_unit;
    const float north = 2 / (1 + right * right + up * up) - 1;
    return (Vec3){ right * (1 + north), north, up * (1 + north) };
}

static inline void sky_mark_reached(Cell *cell);

/* Puts a glyph with its top left corner at `at`. The nearer one keeps a cell. One that finds its
 * cell taken by a thing as far away is kept in the cell to the left, above or both, with the place
 * noted (grid.h), and looks the same, so stars that pass close by each other do not blink; a fifth
 * one is dropped. The grid's last column and row are off the screen and stay empty. */
static inline void sky_put(Grid *sky, ScreenPos at, Cell cell) {
    const int32_t col = floor_to_i32(at.col), row = floor_to_i32(at.row);
    if (col < 0 || row < 0 || col >= sky->cols - 1 || row >= sky->rows - 1) {
        return;
    }
    const int32_t home = col + row * sky->cols;
    const int32_t left = col > 0, above = row > 0 ? sky->cols : 0;
    const int32_t kept_in[SKY_PLACES] = { home, home - left, home - above, home - left - above };
    int32_t place = 0;
    while (at.depth_m >= sky->depth_m[kept_in[place]]) {
        if (++place == SKY_PLACES) {
            return;
        }
    }
    const int32_t steps_x = (int32_t)((at.col - (float)col) * SKY_STEPS_X);
    const int32_t steps_y = (int32_t)((at.row - (float)row) * SKY_STEPS_Y);
    const int32_t i = kept_in[place];
    const bool diagonal = place == SKY_PLACES - 1;
    sky->cells[i] = cell;
    sky->cells[i].glyph |= diagonal ? SKY_DIAGONAL : 0;
    sky->depth_m[i] = at.depth_m;
    sky->flags[i] = (uint8_t)((diagonal ? 0 : place) * SKY_STEPS + steps_y * SKY_STEPS_X + steps_x);
    sky_mark_reached(&sky->cells[home + 1]);
    sky_mark_reached(&sky->cells[home + sky->cols]);
    sky_mark_reached(&sky->cells[home + sky->cols + 1]);
}

static inline void sky_mark_reached(Cell *cell) {
    cell->glyph |= (uint8_t)(cell->glyph == GLYPH_NONE ? GLYPH_REACHED : 0);
}
#endif
