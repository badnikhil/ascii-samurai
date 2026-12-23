/* view: a projection is a pure function from world state (+ camera, +
 * interpolation alpha) to the two glyph grids. view_of(kind) is the one table
 * that knows every projection; adding one is a new file and a table row. The
 * simulation never knows which view is active. */
#ifndef VIEW_H
#define VIEW_H
#include <stdbool.h>
#include <stdint.h>

#include "grid.h"
#include "ground_debug.h"
#include "vec.h"
#include "view_kind.h"
#include "world.h"

#define CELL_ASPECT 2.0f /* a cell is twice as tall as wide: rows per metre = cells / 2 */
#define FINE_SCALE 2     /* the figure grid is this many times finer than the world grid */
#define HEIGHT_ROWS 3    /* ground-pass scratch: the rows above, at and below the one drawn */

typedef struct {
    Vec2 look_at, prev_look_at; /* on the ground plane, metres */
    float cells_per_metre;
} Camera;

typedef struct { /* what a view sees for one display frame */
    const World *world;
    const Camera *camera;
    float alpha;                     /* 0..1 between the previous and the current sim step */
    const GroundDebug *ground_debug; /* borrowed; NULL = the ground debug layer is off */
} ViewScene;

typedef struct {        /* what a view produces; owned storage, init/free pair */
    Grid world, fine;   /* world has one spare column and row for the sub-cell scroll */
    float *height_rows; /* HEIGHT_ROWS * world.cols floats of scratch */
    Vec2 scroll;        /* sub-cell scroll, fraction of a world cell, 0..1 */
} ViewOut;

typedef void (*ViewDrawFn)(const ViewScene *scene, ViewOut *out);
typedef struct {
    const char *name;
    ViewDrawFn draw;
} View;

typedef struct {                    /* a boxed stand-in figure, feet at (col, row) of the fine grid
                                     */
    Vec2 feet;                      /* fine cells, fractional */
    float width_cells, height_rows; /* fine cells */
    float brightness;               /* 0..1 */
} FigureBox;

const View *view_of(ViewKind kind);
MUST_CHECK bool view_out_init(ViewOut *out, int32_t cols,
                              int32_t rows); /* cols, rows = screen cells */
void view_out_free(ViewOut *out);
void view_draw(const View *view, const ViewScene *scene, ViewOut *out);

void camera_follow(Camera *c, Vec2 target, float dt_s);
Vec2 camera_at(const Camera *c, float alpha);
Vec3 entity_at(const Entity *e, float alpha);
void draw_figure_box(Grid *fine, FigureBox box);
#endif
