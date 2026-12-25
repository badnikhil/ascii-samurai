#include "view.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "fnv.h"
#include "hero_draw.h"
#include "hero_sword_draw.h"
#include "sim.h"
#include "view_shadows.h"
#include "view_side.h"
#include "view_topdown.h"

#define FIGURE_MIN_CELLS 3
#define SIGHT_ROUNDS 3 /* more rounds save hardly a row */
#define TOPDOWN_HERO_ROW 0.5f
/* Where in a cell of her grid the hero's feet are. Not near an edge, or rounding would move her
 * by a cell now and then; and a whole number of pixels at every cell size there are glyphs for, so
 * she does not sit between two: half of 2x4 and of 4x8. */
#define HERO_CELL_PART 0.5f

static const View VIEWS[VIEW_KIND_COUNT] = {
    [VIEW_TOPDOWN] = { "topdown", view_topdown_frame, view_topdown_draw, TOPDOWN_HERO_ROW },
    [VIEW_SIDE] = { "side", view_side_frame, view_side_draw, HORIZON_FRACTION },
    /* its picture is look_scene.h's; the grids stay as they are */
    [VIEW_WORLD] = { "world", view_topdown_frame, view_topdown_draw, TOPDOWN_HERO_ROW },
};
static const struct {
    Rgb edge, fill;
} FIGURE_COLOURS[FIGURE_STUFF_COUNT] = {
    [FIGURE_PERSON] = { { 235, 60, 60 }, { 235, 235, 240 } },
    [FIGURE_WOOD] = { { 120, 78, 44 }, { 176, 124, 74 } },
};

typedef struct { /* another layer of the picture, seen from the cells of the hero's grid */
    const Grid *grid;
    Vec2 first;     /* where on it the middle of her cell (0, 0) lies */
    float per_cell; /* and how far on the next one */
    float slack_m;  /* so much nearer than she it has to be to hide her */
} LayerUnder;

static void draw_frame(ViewKind kind, const ViewScene *scene, const ViewFrame *frame, ViewOut *out);
static void move_grid(ViewFrame *f, Vec2 cells);
static LayerUnder layer_under(const ViewOut *out, const Grid *grid, int32_t scale, float slack_m);
static inline CellPos cell_under(const LayerUnder *under, CellPos hers);
static CellRect box_of_ink(const Grid *g);
static void clear_box(Grid *g, CellRect box);
static void hide_hero_behind(Grid *hero, CellRect box, LayerUnder under);
static void lay_hero_over_figures(ViewOut *out);
static uint32_t air_hash(const SkyAir *air);
static void resolve_row(Grid world, Grid fine, int32_t row);
static inline void clear_hidden_fine_cells(Grid fine, CellPos first, float limit_m);
static inline void clear_cell(Grid g, int32_t i);
static HeightRange heights_within(const Terrain *t, WorldRect rect, HeightRange known);
static CellRect figure_rect(ScreenPos feet, ScreenPos head, float width_cells);
static CellRect on_grid(CellRect r, const Grid *g);

const View *view_of(ViewKind kind) {
    return &VIEWS[kind];
}

bool view_out_init(ViewOut *out, int32_t cols, int32_t rows) {
    *out = (ViewOut){ 0 };
    if (!grid_init_with_depth(&out->world, cols + 1, rows + 1)) {
        return false;
    }
    if (!grid_init_with_depth(&out->sky, cols + 1, rows + 1)) {
        view_out_free(out);
        return false;
    }
    int32_t fine_cols = out->world.cols * FINE_SCALE, fine_rows = out->world.rows * FINE_SCALE;
    if (!grid_init_with_depth(&out->fine, fine_cols, fine_rows) ||
        !grid_init_with_depth(&out->hero, out->world.cols * HERO_SCALE,
                              out->world.rows * HERO_SCALE)) {
        view_out_free(out);
        return false;
    }
    out->top_rows = calloc((size_t)out->world.cols, sizeof *out->top_rows);
    out->ground_palette = malloc(sizeof *out->ground_palette);
    out->behind_palette = malloc(sizeof *out->behind_palette);
    if (!out->top_rows || !out->ground_palette || !out->behind_palette) {
        fprintf(stderr, "view: cannot allocate the ground pass scratch\n");
        view_out_free(out);
        return false;
    }
    if (!ground_sheet_init(&out->ground_sheet, out->world.cols) ||
        !ground_sheet_init(&out->cut_sheet, out->world.cols)) {
        view_out_free(out);
        return false;
    }
    ground_palette_make(out->ground_palette);
    ground_behind_make(out->behind_palette);
    return true;
}

void view_out_free(ViewOut *out) {
    grid_free(&out->world);
    grid_free(&out->fine);
    grid_free(&out->hero);
    grid_free(&out->sky);
    ground_sheet_free(&out->ground_sheet);
    ground_sheet_free(&out->cut_sheet);
    free(out->top_rows);
    free(out->ground_palette);
    free(out->behind_palette);
    out->top_rows = NULL;
    out->ground_palette = NULL;
    out->behind_palette = NULL;
}

/* the horizontal half is the same in every view; the table row adds the vertical half */
ViewFrame view_frame_make(ViewKind kind, const ViewScene *scene, const Grid *world_grid) {
    ViewFrame f = { .alpha = scene->alpha,
                    .focus = scene->focus,
                    .cols = world_grid->cols,
                    .rows = world_grid->rows };
    f.cpm = scene->camera->cells_per_metre;
    f.rpm = f.cpm / CELL_ASPECT;
    f.m_per_col = 1 / f.cpm;
    f.focus_ground_m = terrain_height(&scene->sim->terrain, scene->focus.x, scene->focus.y);
    Vec3 look_at = camera_at(scene->camera, scene->alpha);
    GridSnap col = grid_snap(look_at.x * f.cpm);
    f.origin_col = col.cell - f.cols / 2;
    f.scroll.x = col.scroll;
    f.origin.x = (float)f.origin_col * f.m_per_col;
    VIEWS[kind].frame(&f, look_at);
    f.z_per_row_m = 1 / (f.row_per_z_m - f.row_per_y_m * f.depth_per_z_m);
    return f;
}

void view_draw(ViewKind kind, const ViewScene *scene, ViewOut *out) {
    ViewFrame frame = view_frame_make(kind, scene, &out->world);
    draw_frame(kind, scene, &frame, out);
}

void view_draw_gliding(ViewKind kind, const ViewScene *scene, const Camera *grid_camera,
                       ViewOut *out) {
    ViewFrame frame = view_frame_gliding(kind, scene, grid_camera, &out->world);
    draw_frame(kind, scene, &frame, out);
}

ViewFrame view_frame_gliding(ViewKind kind, const ViewScene *scene, const Camera *grid_camera,
                             const Grid *world_grid) {
    ViewScene at_the_end = *scene;
    at_the_end.camera = grid_camera;
    ViewFrame end = view_frame_make(kind, &at_the_end, world_grid);
    ViewFrame frame = view_frame_make(kind, scene, world_grid);
    move_grid(&frame, vec2_sub(frame.scroll, end.scroll));
    frame.origin_col = end.origin_col;
    frame.origin_row = end.origin_row;
    return frame;
}

uint32_t view_out_hash(const ViewOut *out) {
    return grid_hash(&out->world) ^ (grid_hash(&out->fine) * 31u) ^ (grid_hash(&out->hero) * 961u) ^
           (grid_hash(&out->sky) * 29791u) ^ (air_hash(&out->air) * 923521u);
}

static uint32_t air_hash(const SkyAir *air) {
    if (air->horizon == 0) {
        return 0; /* the rest is of an earlier frame */
    }
    uint32_t h = fnv1a_bytes(FNV1A_OFFSET_BASIS, air->light, sizeof air->light);
    h = fnv1a_bytes(h, air->patches, sizeof air->patches);
    h = fnv1a_bytes(h, air->far_land, sizeof air->far_land);
    h = fnv1a_bytes(h, air->patch_at, sizeof air->patch_at);
    h = fnv1a_bytes(h, &air->horizon, sizeof air->horizon);
    h = fnv1a_bytes(h, &air->grain, sizeof air->grain);
    return fnv1a_bytes(h, &air->sea, sizeof air->sea);
}

ViewFrame view_hero_frame(const ViewFrame *frame) {
    ViewFrame hero = *frame;
    ScreenPos feet = view_project(frame, frame->focus);
    float col = grid_snap(feet.col * HERO_SCALE).scroll,
          row = grid_snap(feet.row * HERO_SCALE).scroll;
    move_grid(&hero,
              (Vec2){ (col - HERO_CELL_PART) / HERO_SCALE, (row - HERO_CELL_PART) / HERO_SCALE });
    return hero;
}

void view_draw_hero(const ViewScene *scene, const ViewFrame *frame, ViewOut *out) {
    if (scene->sim->hero_entity == SIM_NO_HERO) {
        return;
    }
    const ViewFrame hers = view_hero_frame(frame);
    const HeroGait *gait = &scene->sim->gait;
    const HeroSword *sword = &scene->sim->sword;
    if (scene->debug_layers & DEBUG_LAYER_BONES) {
        hero_draw_bones(gait, sword, &hers, &out->hero);
    } else {
        const HeroFigure her = { gait, &scene->sim->outfit, sword, NULL, NULL, false };
        hero_draw(&her, &hers, &out->hero);
    }
    sword_trail_draw(sword, &hers, &out->hero);
    if (scene->debug_layers & DEBUG_LAYER_SWEEPS) {
        sword_sweeps_draw(sword, frame, &out->fine);
    }
}

static void draw_frame(ViewKind kind, const ViewScene *scene, const ViewFrame *frame,
                       ViewOut *out) {
    out->scroll = frame->scroll;
    out->hero_scroll = view_hero_frame(frame).scroll;
    grid_clear(&out->world);
    grid_clear(&out->fine);
    clear_box(&out->hero, out->hero_ink);
    grid_clear(&out->sky);
    out->air.horizon = 0;
    VIEWS[kind].draw(scene, frame, out);
    view_cast_shadows(scene, frame, &out->shadows);
    view_resolve_occlusion(out);
}

/* Moves the grid under the picture, right and down by a part of a cell; the picture stays where
 * it is on the screen. */
static void move_grid(ViewFrame *f, Vec2 cells) {
    f->scroll = vec2_sub(f->scroll, cells);
    f->origin.x += cells.x * f->m_per_col;
    if (f->row_per_y_m > 0) {
        f->origin.y -= cells.y / f->row_per_y_m;
    } else {
        f->origin.z -= cells.y / f->row_per_z_m;
    }
}

void view_resolve_occlusion(ViewOut *out) {
    out->hero_ink = box_of_ink(&out->hero);
    hide_hero_behind(&out->hero, out->hero_ink, layer_under(out, &out->fine, FINE_SCALE, 0));
    lay_hero_over_figures(out);
    for (int32_t row = 0; row < out->world.rows; row++) {
        resolve_row(out->world, out->fine, row);
    }
    hide_hero_behind(&out->hero, out->hero_ink, layer_under(out, &out->world, 1, DEPTH_EPSILON_M));
}

static LayerUnder layer_under(const ViewOut *out, const Grid *grid, int32_t scale, float slack_m) {
    const Vec2 apart = vec2_sub(out->scroll, out->hero_scroll);
    const float per_cell = (float)scale / HERO_SCALE; /* its cells are this much of a hero cell */
    return (LayerUnder){ grid,
                         { apart.x * (float)scale + per_cell / 2,
                           apart.y * (float)scale + per_cell / 2 },
                         per_cell,
                         slack_m };
}

/* the cell of the layer under the middle of a cell of hers; the grid may not contain it */
static inline CellPos cell_under(const LayerUnder *under, CellPos hers) {
    return (CellPos){ floor_to_i32(under->first.x + (float)hers.col * under->per_cell),
                      floor_to_i32(under->first.y + (float)hers.row * under->per_cell) };
}

/* PERF: she fills a small part of her grid, so it is searched once, a row at a time in a loop that
 * compiles to vector compares, and then only the box found is visited and, in the next frame,
 * cleared: 0.14 ms -> 0.03 ms per frame against visiting and clearing the whole grid. */
static CellRect box_of_ink(const Grid *g) {
    CellRect box = { g->cols, g->rows, -1, -1 };
    for (int32_t row = 0; row < g->rows; row++) {
        const float *depth_m = g->depth_m + row * g->cols;
        int32_t ink = 0;
        for (int32_t col = 0; col < g->cols; col++) {
            ink += depth_m[col] < DEPTH_FAR_M;
        }
        if (ink == 0) {
            continue;
        }
        int32_t left = 0, right = g->cols - 1;
        while (left < box.left && depth_m[left] >= DEPTH_FAR_M) {
            left++;
        }
        while (right > box.right && depth_m[right] >= DEPTH_FAR_M) {
            right--;
        }
        box = (CellRect){ left, box.top < row ? box.top : row, right, row };
    }
    return box;
}

static void clear_box(Grid *g, CellRect box) {
    for (int32_t row = box.top; row <= box.bottom; row++) {
        for (int32_t i = box.left + row * g->cols; i <= box.right + row * g->cols; i++) {
            clear_cell(*g, i);
            g->flags[i] = 0;
        }
    }
}

/* All of her cells are hidden before any is laid over the figures: several share a figure cell, and
 * one that had already taken it would hide the others. */
static void hide_hero_behind(Grid *hero, CellRect box, LayerUnder under) {
    const Grid grid = *under.grid;
    for (int32_t row = box.top; row <= box.bottom; row++) {
        for (int32_t col = box.left; col <= box.right; col++) {
            const int32_t i = col + row * hero->cols;
            const CellPos at = cell_under(&under, (CellPos){ col, row });
            if (hero->depth_m[i] >= DEPTH_FAR_M || !grid_contains(&grid, at)) {
                continue;
            }
            if (hero->depth_m[i] > grid.depth_m[at.col + at.row * grid.cols] + under.slack_m) {
                clear_cell(*hero, i);
            }
        }
    }
}

/* What is left of her takes the figure cells under it: they keep no glyph but her nearest depth,
 * which makes resolve_row clear the world behind her. */
static void lay_hero_over_figures(ViewOut *out) {
    const Grid hero = out->hero, fine = out->fine;
    const CellRect box = out->hero_ink;
    const LayerUnder under = layer_under(out, &out->fine, FINE_SCALE, 0);
    for (int32_t row = box.top; row <= box.bottom; row++) {
        for (int32_t col = box.left; col <= box.right; col++) {
            const float depth_m = hero.depth_m[col + row * hero.cols];
            const CellPos at = cell_under(&under, (CellPos){ col, row });
            if (depth_m >= DEPTH_FAR_M || !grid_contains(&fine, at)) {
                continue;
            }
            const int32_t j = at.col + at.row * fine.cols;
            const float hers_m = fine.cells[j].glyph == GLYPH_NONE ? fine.depth_m[j] : DEPTH_FAR_M;
            clear_cell(fine, j);
            fine.depth_m[j] = fminf(hers_m, depth_m);
        }
    }
}

/* PERF: the grids come by value so their plane pointers stay in registers (a Cell store is a
 * byte store, after which a pointer read through Grid * must be reloaded). What most cells need,
 * nothing, is found out by arithmetic and one branch, whatever mixture of ink and gaps lies over
 * them: 0.27 -> 0.02 ms on top of a bare picture for a meadow, 0.02 ms more for the bare one. */
static void resolve_row(Grid world, Grid fine, int32_t row) {
    const float *upper = fine.depth_m + row * FINE_SCALE * fine.cols, *lower = upper + fine.cols;
    for (int32_t col = 0; col < world.cols; col++) {
        const int32_t i = col + row * world.cols, at = col * FINE_SCALE;
        const float limit_m = world.depth_m[i] + DEPTH_EPSILON_M;
        const float over[] = { upper[at], upper[at + 1], lower[at], lower[at + 1] };
        int32_t farther = 0, empty = 0;
        for (int32_t k = 0; k < FINE_SCALE * FINE_SCALE; k++) {
            farther += over[k] > limit_m;
            empty += over[k] >= DEPTH_FAR_M;
        }
        if (farther > 0) { /* a gap or a hidden cell: they do not cover the world cell */
            if (farther > empty) {
                clear_hidden_fine_cells(fine, (CellPos){ at, row * FINE_SCALE }, limit_m);
            }
            continue;
        }
        if (world.flags[i] & CELL_PAPER) {
            world.cells[i].glyph = GLYPH_PAPER; /* it shows between the strokes in front of it */
        } else if (world.cells[i].glyph != GLYPH_NONE) {
            clear_cell(world, i);
        }
    }
}

/* of the FINE_SCALE x FINE_SCALE fine cells over one world cell */
static inline void clear_hidden_fine_cells(Grid fine, CellPos first, float limit_m) {
    for (int32_t row = first.row; row < first.row + FINE_SCALE; row++) {
        int32_t row_start = first.col + row * fine.cols;
        for (int32_t i = row_start; i < row_start + FINE_SCALE; i++) {
            if (fine.depth_m[i] > limit_m && fine.cells[i].glyph != GLYPH_NONE) {
                clear_cell(fine, i);
            }
        }
    }
}

static inline void clear_cell(Grid g, int32_t i) {
    g.cells[i] = (Cell){ 0 };
    g.depth_m[i] = DEPTH_FAR_M;
    g.flags[i] &= CELL_SOLID; /* what filled the cell still stands behind the thing in front */
}

WorldRect view_world_rect(const ViewFrame *f, float z_min_m, float z_max_m) {
    WorldRect r = { f->origin.x, f->slab_near_y_m, f->origin.x + (float)f->cols * f->m_per_col,
                    f->slab_far_y_m };
    if (f->row_per_y_m > 0) { /* looking down on the ground: the grid's rows bound y */
        float bottom_rows = (f->origin.z - z_max_m) * f->row_per_z_m - (float)f->rows;
        float top_rows = (f->origin.z - z_min_m) * f->row_per_z_m;
        r.y0 = fmaxf(r.y0, f->origin.y + bottom_rows / f->row_per_y_m);
        r.y1 = fminf(r.y1, f->origin.y + top_rows / f->row_per_y_m);
    }
    return r;
}

/* A height range says which posts can be on the picture, and those posts have a narrower range, so
 * a few rounds close in on it. PERF: without it the ridge costs every frame its height in extra
 * rows, wherever she stands. */
HeightRange view_heights_in_sight(const Terrain *t, const ViewFrame *f, float standing_m) {
    HeightRange range = { fmaxf(t->min_height_m, t->sea_level_m),
                          fmaxf(t->max_height_m, t->sea_level_m) };
    for (int32_t round = 0; round < SIGHT_ROUNDS; round++) {
        range = heights_within(t, view_world_rect(f, range.lowest_m, range.highest_m + standing_m),
                               range);
    }
    return range;
}

/* of the posts in and around `rect`; `known` holds for all of them already */
static HeightRange heights_within(const Terrain *t, WorldRect rect, HeightRange known) {
    /* one post more on every side, for the samples between posts */
    int32_t x0 = (int32_t)terrain_clamp(rect.x0 - 1, t->last_x_m);
    int32_t y0 = (int32_t)terrain_clamp(rect.y0 - 1, t->last_y_m);
    int32_t x1 = (int32_t)terrain_clamp(rect.x1 + 1, t->last_x_m) + 1;
    int32_t y1 = (int32_t)terrain_clamp(rect.y1 + 1, t->last_y_m) + 1;
    if (x0 == 0 && y0 == 0 && x1 == t->posts_x - 1 && y1 == t->posts_y - 1) {
        return known; /* the map: a look at a million posts would cost more than it saves */
    }
    float lowest_m = known.highest_m, highest_m = known.lowest_m;
    for (int32_t y = y0; y <= y1; y++) {
        const float *row = t->height + (ptrdiff_t)y * t->posts_x;
        for (int32_t x = x0; x <= x1; x++) {
            lowest_m = row[x] < lowest_m ? row[x] : lowest_m;
            highest_m = row[x] > highest_m ? row[x] : highest_m;
        }
    }
    return (HeightRange){ fmaxf(lowest_m, known.lowest_m), fminf(highest_m, known.highest_m) };
}

Vec3 camera_at(const Camera *c, float alpha) {
    return vec3_lerp(c->prev_look_at, c->look_at, alpha);
}

Vec3 entity_at(const Entity *e, float alpha) {
    return vec3_lerp(e->prev, e->pos, alpha);
}

/* Its depth is the box's centre line: the feet's at the bottom row, nearer towards the head in
 * the view that looks down, the same on every row in the side view. */
void draw_figure_box(Grid *fine, const ViewFrame *frame, FigureBox box) {
    Vec3 top_of_head = { box.feet.x, box.feet.y, box.feet.z + box.height_m };
    ScreenPos feet = view_project(frame, box.feet), head = view_project(frame, top_of_head);
    CellRect r = figure_rect(feet, head, box.radius_m * 2 * frame->cpm);
    float rows_tall = (feet.row - head.row) * FINE_SCALE;
    float depth_per_row_m = rows_tall > 0 ? (feet.depth_m - head.depth_m) / rows_tall : 0;
    bool ghost = (box.flags & CELL_GHOST) != 0;
    uint8_t flags = ghost ? box.flags : box.flags | CELL_SOLID;
    FlaggedCell edge = { cell_of('#', rgb_scaled(FIGURE_COLOURS[box.stuff].edge, box.brightness)),
                         flags };
    FlaggedCell fill = { cell_of('@', rgb_scaled(FIGURE_COLOURS[box.stuff].fill, box.brightness)),
                         flags };
    const CellRect seen = on_grid(r, fine); /* most of a village is beside the picture */
    for (int32_t row = seen.top; row <= seen.bottom; row++) {
        float rows_above_feet = feet.row * FINE_SCALE - ((float)row + 0.5f);
        float depth_m = feet.depth_m - fmaxf(rows_above_feet, 0) * depth_per_row_m;
        for (int32_t col = seen.left; col <= seen.right; col++) {
            CellPos at = { col, row };
            if (ghost && !view_ghost_keeps(at)) {
                continue;
            }
            bool on_edge = col == r.left || col == r.right || row == r.top || row == r.bottom;
            grid_put_flagged(fine, at, depth_m, on_edge ? edge : fill);
        }
    }
}

void draw_figure_box_in_slab(Grid *fine, const ViewFrame *frame, FigureBox box) {
    SlabLook look = view_slab_look(frame, box.feet, box.height_m);
    if (look.slab != SLAB_OUT) {
        box.brightness = look.brightness;
        box.flags = look.flags;
        draw_figure_box(fine, frame, box);
    }
}

static CellRect on_grid(CellRect r, const Grid *g) {
    return (CellRect){ r.left > 0 ? r.left : 0, r.top > 0 ? r.top : 0,
                       r.right < g->cols ? r.right : g->cols - 1,
                       r.bottom < g->rows ? r.bottom : g->rows - 1 };
}

/* fine cells: centred on the feet, at least FIGURE_MIN_CELLS each way */
static CellRect figure_rect(ScreenPos feet, ScreenPos head, float width_cells) {
    int32_t w = (int32_t)ceilf(width_cells * FINE_SCALE);
    int32_t h = (int32_t)ceilf((feet.row - head.row) * FINE_SCALE);
    w = w < FIGURE_MIN_CELLS ? FIGURE_MIN_CELLS : w;
    h = h < FIGURE_MIN_CELLS ? FIGURE_MIN_CELLS : h;
    int32_t left = floor_to_i32(feet.col * FINE_SCALE) - w / 2;
    int32_t bottom = floor_to_i32(feet.row * FINE_SCALE);
    return (CellRect){ left, bottom - h + 1, left + w - 1, bottom };
}
