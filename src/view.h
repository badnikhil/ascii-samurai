/* view: a projection is a pure function from world state (+ camera, + interpolation alpha) to the
 * two glyph grids. Each display frame builds one ViewFrame; every layer of the picture places
 * itself with view_project and can ask where a cell is in the world with view_unproject, so a
 * system draws itself in both views without touching the view files beyond one line in each
 * layer list. view_of(kind) is the one table that knows every projection; adding one is a new
 * file and a table row. The simulation never knows which view is active. */
#ifndef VIEW_H
#define VIEW_H
#include <stdbool.h>
#include <stdint.h>

#include "grid.h"
#include "vec.h"
#include "view_kind.h"
#include "world.h"

#define FINE_SCALE 2  /* the figure grid is this many times finer than the world grid */
#define HEIGHT_ROWS 5 /* ground-pass scratch: three sample rows and two rows of terrain posts */

typedef struct {
    Vec3 look_at, prev_look_at; /* x, y on the ground plane and the ground height there, metres */
    float cells_per_metre;
} Camera;

typedef struct { /* what a view sees for one display frame */
    const World *world;
    const Camera *camera;
    float alpha; /* 0..1 between the previous and the current sim step */
    Vec3 focus;  /* the point the picture is about (the hero), already interpolated */
} ViewScene;

/* A point on the world grid: cells from the grid's top-left corner, so the point lies in cell
 * (floor(col), floor(row)); the fine grid is the same times FINE_SCALE. depth_m orders things
 * that land on the same cell: smaller is nearer the camera. */
typedef struct {
    float col, row, depth_m;
} ScreenPos;

typedef struct { /* an axis-aligned rectangle on the ground plane, metres */
    float x0, y0, x1, y1;
} WorldRect;

/* The projection of one display frame, built by view_frame_make. In both views
 *     col   = (x - origin.x) * cpm
 *     row   = (origin.y - y) * row_per_y_m + (origin.z - z) * row_per_z_m
 *     depth = y + z * depth_per_z_m
 * top-down: a metre north is rpm rows up, a metre of height OBLIQUE_Z of that, and depth runs
 * along the view ray; side: y does not move a point on screen, it is the depth. */
typedef struct {
    float alpha;                    /* interpolate sim state between prev and current with this */
    float cpm, rpm;                 /* world-grid columns and rows per metre */
    int32_t cols, rows;             /* the world grid, spare column and row included */
    int32_t origin_col, origin_row; /* which world cell is the grid's top-left: grid cell
                                       (c, r) is always world cell (origin_col + c, origin_row + r),
                                       so a pattern keyed on that does not swim when scrolling */
    Vec2 scroll;                    /* sub-cell scroll, fraction of a world cell, 0..1 */
    Vec3 focus;                     /* ViewScene.focus */
    float slab_near_y_m, slab_far_y_m; /* side view: the range of y that is drawn */
    Vec3 origin;                       /* a world point on the grid's top-left corner */
    float row_per_y_m, row_per_z_m, depth_per_z_m;
    float m_per_col, z_per_row_m; /* the inverses view_unproject needs */
} ViewFrame;

typedef struct {        /* what a view produces; owned storage, init/free pair */
    Grid world, fine;   /* world has one spare column and row for the sub-cell scroll */
    float *height_rows; /* HEIGHT_ROWS * world.cols floats of scratch */
    int32_t *top_rows;  /* world.cols of scratch: the highest row each column has filled */
    int32_t *x_cells;   /* world.cols of scratch: the whole metres of each column's x */
    Vec2 scroll;        /* ViewFrame.scroll of the frame drawn last */
} ViewOut;

typedef void (*ViewFrameFn)(ViewFrame *frame, Vec3 look_at); /* the vertical half of the frame */
typedef void (*ViewDrawFn)(const ViewScene *scene, const ViewFrame *frame, ViewOut *out);
typedef struct {
    const char *name;
    ViewFrameFn frame;
    ViewDrawFn draw; /* the view's layer list */
} View;

typedef struct { /* the boxed stand-in for a figure: an upright box standing on its feet */
    Vec3 feet;   /* metres */
    float radius_m, height_m;
    float brightness; /* 0..1 */
} FigureBox;

typedef struct { /* a grid coordinate split for the sub-cell scroll */
    int32_t cell;
    float scroll; /* 0..1 */
} GridSnap;

const View *view_of(ViewKind kind);
MUST_CHECK bool view_out_init(ViewOut *out, int32_t cols,
                              int32_t rows); /* cols, rows = screen cells */
void view_out_free(ViewOut *out);
ViewFrame view_frame_make(ViewKind kind, const ViewScene *scene, const Grid *world_grid);
void view_draw(ViewKind kind, const ViewScene *scene, ViewOut *out);

/* the ground rectangle that holds every point with z_min_m <= z <= z_max_m that the frame can
 * show: iterate this, not the whole world */
WorldRect view_world_rect(const ViewFrame *frame, float z_min_m, float z_max_m);

void camera_follow(Camera *c, Vec3 target, float dt_s);
Vec3 camera_at(const Camera *c, float alpha);
Vec3 entity_at(const Entity *e, float alpha);
void draw_figure_box(Grid *fine, const ViewFrame *frame, FigureBox box);

static inline GridSnap grid_snap(float cell) {
    int32_t whole = floor_to_int(cell);
    return (GridSnap){ whole, cell - (float)whole };
}

/* world x at the centre of a grid column */
static inline float view_column_x(const ViewFrame *f, int32_t col) {
    return f->origin.x + ((float)col + 0.5f) * f->m_per_col;
}

/* inline: called per cell and per particle by every layer (P3) */
static inline ScreenPos view_project(const ViewFrame *f, Vec3 p) {
    return (ScreenPos){ (p.x - f->origin.x) * f->cpm,
                        (f->origin.y - p.y) * f->row_per_y_m + (f->origin.z - p.z) * f->row_per_z_m,
                        p.y + p.z * f->depth_per_z_m };
}

/* the world point that view_project sends to s: (col, row, depth) fix it in both views */
static inline Vec3 view_unproject(const ViewFrame *f, ScreenPos s) {
    float rows_up =
        (f->origin.y - s.depth_m) * f->row_per_y_m + f->origin.z * f->row_per_z_m - s.row;
    float z = rows_up * f->z_per_row_m;
    return (Vec3){ f->origin.x + s.col * f->m_per_col, s.depth_m - z * f->depth_per_z_m, z };
}
#endif
