/* view: a projection is a pure function from world state (+ camera, + interpolation alpha) to the
 * glyph grids: the world, the figures, the hero, the sky. Each display frame builds one ViewFrame;
 * every layer of the picture places itself with view_project and can ask where a cell is in the
 * world with view_unproject, so a system draws itself in both views from its own file. In each view
 * file it adds two lines, both under its slot's comment: the include and the call in the layer
 * list. view_of(kind) is the one table that knows every projection; adding one is a new file and a
 * table row. The simulation never knows which view is active. */
#ifndef VIEW_H
#define VIEW_H
#include <stdbool.h>
#include <stdint.h>

#include "grid.h"
#include "ground_look.h"
#include "ground_sheet.h"
#include "shadow.h"
#include "sky_air.h"
#include "vec.h"
#include "view_kind.h"
#include "world.h"

struct Sim; /* not its header: a system's header, which sim.h includes, includes this one */

/* The hero's grid is this many times finer than the world grid: 3 makes her characters 2x4 pixels
 * in cells of 6x12. The one place that says how big they are; with 2 they are those of every other
 * figure (tools/bake_atlas.py has to know the size, and HERO_CELL_PART in view.c to fit it). */
#define HERO_SCALE 3
#define FINE_SCALE 2 /* the figure grid is this many times finer than the world grid */

/* A figure cell is hidden by a world cell only when it is farther by more than this (half a
 * 0.25 m ground cell), so feet win the tie with the ground they stand on. */
#define DEPTH_EPSILON_M 0.125f

/* The side view draws a slab of the world around the focus. Things in front of the focus would
 * hide it, so those that reach high up the picture become ghosts: every other cell, dimmed. */
#define SLAB_NEAR_M 3.0f             /* drawn from this far in front of the focus ... */
#define SLAB_FAR_M 30.0f             /* ... to this far behind it */
#define SLAB_FADE_M 20.0f            /* this far behind the focus is half brightness */
#define FOREGROUND_MAX_HEIGHT_M 0.6f /* reaching higher than this over the focus's ground */
#define GHOST_BRIGHTNESS 0.35f

typedef struct {
    Vec3 look_at, prev_look_at; /* x, y on the ground plane and the ground height there, metres */
    float cells_per_metre;
} Camera;

/* the debug layers a scene can show; a new one takes the next bit */
#define DEBUG_LAYER_WIND 0x01u
#define DEBUG_LAYER_BONES 0x02u   /* the hero as a skeleton instead of a body */
#define DEBUG_LAYER_WEATHER 0x04u /* no drawing: the weather in figures over the picture */
#define DEBUG_LAYER_SWEEPS 0x08u  /* where her blade cut in the last half second */

typedef struct { /* what a view sees for one display frame */
    const struct Sim *sim;
    const Camera *camera;
    float alpha;           /* 0..1 between the previous and the current sim step */
    Vec3 focus;            /* the point the picture is about (the hero), already interpolated */
    uint32_t debug_layers; /* DEBUG_LAYER_* bits: what else is drawn besides the world itself */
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

typedef enum {
    SLAB_OUT,    /* outside the slab: not drawn */
    SLAB_FAR,    /* at or behind the focus: drawn, fading with distance */
    SLAB_OPAQUE, /* in front of the focus and low on the picture: drawn as it is */
    SLAB_GHOST,  /* in front of the focus and reaching high: drawn see-through */
} SlabClass;

typedef struct { /* how a side-view layer draws something of a given SlabClass */
    SlabClass slab;
    float brightness; /* 0..1, multiplies the colour */
    uint8_t flags;    /* CELL_GHOST for a ghost: keep only the cells view_ghost_keeps allows */
} SlabLook;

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
                                       so a pattern keyed on that does not swim when scrolling.
                                       While a zoom glides: the world cell it will be at the end */
    Vec2 scroll;                    /* sub-cell scroll, fraction of a world cell, 0..1 */
    Vec3 focus;                     /* ViewScene.focus */
    float focus_ground_m; /* height of the ground under the focus: it stays when she jumps */
    float slab_near_y_m, slab_far_y_m; /* side view: the range of y that is drawn */
    Vec3 origin;                       /* a world point on the grid's top-left corner */
    float row_per_y_m, row_per_z_m, depth_per_z_m;
    float m_per_col, z_per_row_m; /* the inverses view_unproject needs */
} ViewFrame;

typedef struct { /* inclusive, in cells; empty when right < left */
    int32_t left, top, right, bottom;
} CellRect;

typedef struct {      /* what a view produces; owned storage, init/free pair */
    Grid world, fine; /* world has one spare column and row for the sub-cell scroll */
    Grid hero; /* HERO_SCALE finer than world, and it moves with the hero: see view_hero_frame.
                * Write to it with a depth (grid_put_depth, grid_put_flagged): what has none is not
                * found, not hidden and not cleared for the next frame */
    CellRect hero_ink; /* the part of the hero grid that may hold anything */
    Grid sky;        /* the size of world, but it never scrolls; written by sky_put (sky_view.h) */
    SkyAir air;      /* the colours behind it, and the sun and the moon */
    Shadows shadows; /* what stands in the light; view_draw fills it */
    int32_t *top_rows;        /* world.cols of scratch: the highest row each column has filled */
    GroundSheet ground_sheet; /* the ground from above, kept from frame to frame, */
    GroundSheet cut_sheet;    /* and the pattern of the cut */
    GroundPalette *ground_palette; /* these two do not change */
    BehindPalette *behind_palette;
    Vec2 scroll;      /* ViewFrame.scroll of the frame drawn last */
    Vec2 hero_scroll; /* the same for the hero grid; may be a little outside 0..1 */
} ViewOut;

typedef void (*ViewFrameFn)(ViewFrame *frame, Vec3 look_at); /* the vertical half of the frame */
typedef void (*ViewDrawFn)(const ViewScene *scene, const ViewFrame *frame, ViewOut *out);
typedef struct {
    const char *name;
    ViewFrameFn frame;
    ViewDrawFn draw; /* the view's layer list */
    float hero_row;  /* how far down the screen a camera that looks at her feet shows them, 0..1 */
} View;

typedef enum { FIGURE_PERSON, FIGURE_WOOD, FIGURE_STUFF_COUNT } FigureStuff;

typedef struct { /* the boxed stand-in for a figure: an upright box standing on its feet */
    Vec3 feet;   /* metres */
    float radius_m, height_m;
    float brightness;  /* 0..1 */
    uint8_t flags;     /* CELL_* bits of its cells; CELL_GHOST draws every other cell */
    FigureStuff stuff; /* its colours */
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
/* For a zoom that glides: the frame, and view_draw with it, whose cells are where `grid_camera`,
 * the camera at the end of the glide, would have them on the screen. On its own each zoom puts
 * them elsewhere, by up to a whole cell from frame to frame, and the ground flickers. */
ViewFrame view_frame_gliding(ViewKind kind, const ViewScene *scene, const Camera *grid_camera,
                             const Grid *world_grid);
void view_draw_gliding(ViewKind kind, const ViewScene *scene, const Camera *grid_camera,
                       ViewOut *out);
uint32_t view_out_hash(const ViewOut *out); /* over the cells of all grids, and the sky */

/* The frame to draw the hero with, into ViewOut.hero. Its cells keep their place around her feet
 * (the scene's focus) instead of the world's, so she glides over the ground like the camera
 * does; on the fine grid she would hop from cell to cell and shake on the screen. */
ViewFrame view_hero_frame(const ViewFrame *frame);
/* the hero layer of both views: her body, or its bones where the scene shows them */
void view_draw_hero(const ViewScene *scene, const ViewFrame *frame, ViewOut *out);

/* After the opaque layers: a figure cell is cleared where the world cell under it is nearer, and
 * a world cell is cleared where figure cells in front of it cover it completely. A cleared cell
 * is empty: no glyph, DEPTH_FAR_M, no flags but CELL_SOLID. The hero's cells count as figure
 * cells; between her and another figure the nearer one stays. A figure
 * cell under one of hers has no glyph but keeps her depth. */
void view_resolve_occlusion(ViewOut *out);

/* the ground rectangle that holds every point with z_min_m <= z <= z_max_m that the frame can
 * show: iterate this, not the whole world. It is not clipped to the map: clip it to your own
 * grid, and widen it by the reach of things that lean or spread in from outside */
WorldRect view_world_rect(const ViewFrame *frame, float z_min_m, float z_max_m);

typedef struct {
    float lowest_m, highest_m;
} HeightRange;
/* The lowest and the highest surface, water counting as its surface, on which something up to
 * standing_m tall can reach into the picture; with 0 the surface itself. */
HeightRange view_heights_in_sight(const Terrain *t, const ViewFrame *frame, float standing_m);

Vec3 camera_at(const Camera *c, float alpha);
Vec3 entity_at(const Entity *e, float alpha);
void draw_figure_box(Grid *fine, const ViewFrame *frame, FigureBox box);
/* side view: the same with the brightness and flags of its place in the slab, or not at all */
void draw_figure_box_in_slab(Grid *fine, const ViewFrame *frame, FigureBox box);

static inline GridSnap grid_snap(float cell) {
    int32_t whole = floor_to_i32(cell);
    return (GridSnap){ whole, cell - (float)whole };
}

/* Which cells of a ghost are drawn: every other one. The pattern must be locked to the world or
 * it crawls over the ghost when the camera scrolls. On the figure grid pass the grid's own cell:
 * the origin moves by FINE_SCALE fine cells at a time, an even number. On the world grid it moves
 * by one, so pass the world cell there: { origin_col + col, origin_row + row }. */
static inline bool view_ghost_keeps(CellPos cell) {
    return ((cell.col + cell.row) & 1) == 0;
}

/* Side view only: where something standing at `foot`, height_m tall, belongs in the slab. In
 * front of the focus the measure is how far up over the focus's ground it reaches on screen, so
 * a low thing on ground that rises towards the camera is a ghost too. */
static inline SlabClass view_slab_class(const ViewFrame *f, Vec3 foot, float height_m) {
    if (foot.y < f->slab_near_y_m || foot.y > f->slab_far_y_m) {
        return SLAB_OUT;
    }
    if (foot.y >= f->focus.y) {
        return SLAB_FAR;
    }
    bool low = foot.z + height_m - f->focus_ground_m <= FOREGROUND_MAX_HEIGHT_M;
    return low ? SLAB_OPAQUE : SLAB_GHOST;
}

/* PERF: inline because grass and rain ask per blade and drop: 20 000 calls took 0.27 ms as a call
 * into another file and 0.08 ms inlined. */
static inline SlabLook view_slab_look(const ViewFrame *f, Vec3 foot, float height_m) {
    SlabLook look = { view_slab_class(f, foot, height_m), 1, 0 };
    if (look.slab == SLAB_FAR) {
        look.brightness = 1 / (1 + (foot.y - f->focus.y) / SLAB_FADE_M);
    } else if (look.slab == SLAB_GHOST) {
        look.brightness = GHOST_BRIGHTNESS;
        look.flags = CELL_GHOST;
    }
    return look;
}

/* world x at the centre of a grid column */
static inline float view_column_x(const ViewFrame *f, int32_t col) {
    return f->origin.x + ((float)col + 0.5f) * f->m_per_col;
}

/* inline: called per cell and per particle by every layer */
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
