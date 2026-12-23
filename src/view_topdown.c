#include "view_topdown.h"

#include <float.h>
#include <math.h>

#include "sim.h"

/* A system that draws itself here includes its header under its slot, the same slots as in the
 * layer list below. */
/*  0 terrain */
/*  1 clock and calendar */
/*  2 sky */
/*  3 atmosphere, clouds */
/*  4 wind field */
#include "wind_draw.h"
/*  5 agents decide */
/*  6 bodies */
#include "colliders_draw.h"
/*  7 hero body */
/*  8 vegetation */
#include "ground_debug.h"
/*  9 precipitation */
/* 10 water */
/* 11 ground */
/* 12 fire */
/* 13 objects */
/* 14 particles */
/* 15 light sources */

#define SLOPE_SHADE 1.4f /* brightness per metre risen in a metre north: lit from the south */
#define SHADE_STEPS 64   /* brightness levels in the ground palette */
#define SHADE_STEP 0.02f /* brightness between two levels: about one colour level */
#define SIGHT_ROUNDS 3   /* more rounds save hardly a row */
#define NO_POSTS (-2)    /* PostRows.near_post before anything is loaded */

#define MAP_SQUARE_M 100.0f
#define MAP_RIVER_SIDE_M 100 /* the map draws streams that drain a square of this side, 1 ha */
#define MAP_RIVER_LIFT_ROWS 2
#define SAND_TO_M 1.2f       /* above the sea */
#define ROCK_SLOPE 0.6f      /* 31 degrees */
#define WEST_LIGHT 0.5f      /* the light comes from the south, and this much of it from the west */
#define SEA_STEPS_PER_M 8.0f /* palette steps: the last one, SEA_DEEP, is 8 m down */

typedef enum { GROUND_EARTH, GROUND_SAND, GROUND_ROCK, GROUND_SEA, GROUND_KINDS } GroundKind;

/* the stand-in for terrain materials: glyph and colour of a dark and a light checker square */
static const struct {
    char glyph[2];
    Rgb colour[2];
} GROUND_LOOK[GROUND_SEA] = {
    [GROUND_EARTH] = { { '.', ':' }, { { 74, 110, 62 }, { 104, 150, 84 } } },
    [GROUND_SAND] = { { '.', ':' }, { { 160, 140, 98 }, { 192, 170, 120 } } },
    [GROUND_ROCK] = { { '%', '#' }, { { 92, 88, 84 }, { 118, 112, 106 } } },
};
static const Rgb SEA_SHALLOW = { 84, 176, 190 };
static const Rgb MAP_RIVER = { 140, 215, 255 };
static const Rgb SEA_DEEP = { 24, 58, 116 };

/* PERF: the ground pass is the largest CPU cost of a frame, so it is shaped around its two inner
 * loops: the whole top-down draw went from 0.456 ms to 0.157 ms at 321x91 cells with the depth
 * plane included (make bench, 2026-12-23). The comments on fill_height_row and draw_ground_row
 * give each step. */
typedef struct {
    float lowest_m, highest_m;
} HeightRange;

typedef struct { /* two rows of terrain posts resampled at the grid's columns */
    const Terrain *terrain;
    const ViewFrame *frame;
    float *near_posts, *far_posts; /* terrain rows near_post and near_post + 1 */
    int32_t near_post;
} PostRows;

typedef struct {
    Cell cells[GROUND_KINDS][2][SHADE_STEPS]; /* [light square][brightness]; of the sea: depth */
} GroundPalette;

typedef struct { /* one ground pass: what its row loop reads and writes */
    const ViewFrame *frame;
    Grid *grid;
    int32_t *top_rows;      /* per column: the highest grid row filled so far */
    const int32_t *x_cells; /* per column: whole metres of x */
    const GroundPalette *palette;
    float sea_level_m;
    const float *south, *here, *north; /* heights on the sample row drawn and its neighbours */
} GroundPass;

static void draw_ground(const Terrain *t, const ViewFrame *f, ViewOut *out);
static HeightRange heights_in_sight(const Terrain *t, const ViewFrame *f);
static HeightRange heights_within(const Terrain *t, WorldRect rect, HeightRange known);
static float checker_square_m(const ViewFrame *f);
static bool is_map(const ViewFrame *f);
static void draw_map_rivers(const Terrain *t, const ViewFrame *f, Grid *grid);
static void ground_palette_make(GroundPalette *palette);
static Rgb rgb_between(Rgb a, Rgb b, float t);
static void fill_height_row(PostRows *posts, int32_t row, float *out_heights);
static void load_posts(PostRows *posts, int32_t near_post);
static void fill_post_row(const PostRows *posts, int32_t post, float *out_heights);
static void draw_ground_row(const GroundPass *pass, int32_t row);
static void draw_entities(const Sim *sim, const ViewFrame *f, ViewOut *out);

void view_topdown_frame(ViewFrame *f, Vec3 look_at) {
    GridSnap row = grid_snap(-(look_at.y + look_at.z * OBLIQUE_Z) * f->rpm);
    f->origin_row = row.cell - f->rows / 2;
    f->scroll.y = row.scroll;
    f->origin.y = -(float)f->origin_row / f->rpm;
    f->origin.z = 0;
    f->row_per_y_m = f->rpm;
    f->row_per_z_m = f->rpm * OBLIQUE_Z;
    f->depth_per_z_m = -1 / OBLIQUE_Z;
    f->slab_near_y_m = -FLT_MAX;
    f->slab_far_y_m = FLT_MAX;
}

/* The layer list: one line per system that draws in this view, under the comment of its slot in
 * the simulation's step order, so that two systems added side by side merge without touching
 * each other. The comments stay, also when a slot is filled. The order does not decide who hides
 * whom: depth does. */
void view_topdown_draw(const ViewScene *scene, const ViewFrame *frame, ViewOut *out) {
    /*  0 terrain */
    draw_ground(&scene->sim->terrain, frame, out);
    if (is_map(frame)) {
        draw_map_rivers(&scene->sim->terrain, frame, &out->world);
    }
    /*  1 clock and calendar */
    /*  2 sky */
    /*  3 atmosphere, clouds */
    /*  4 wind field */
    if (scene->debug_layers & DEBUG_LAYER_WIND) {
        wind_draw_topdown(&scene->sim->wind, &scene->sim->terrain, frame, out);
    }
    /*  5 agents decide */
    /*  6 bodies */
    draw_entities(scene->sim, frame, out);
    stones_draw_topdown(&scene->sim->stones, &scene->sim->bodies, frame, out);
    colliders_draw_topdown(&scene->sim->colliders, &scene->sim->terrain, frame, out);
    /*  7 hero body */
    /*  8 vegetation */
    if (scene->ground_debug) {
        ground_debug_draw_topdown(scene->ground_debug, &scene->sim->terrain, frame, &out->world);
    }
    /*  9 precipitation */
    /* 10 water */
    /* 11 ground */
    /* 12 fire */
    /* 13 objects */
    /* 14 particles */
    /* 15 light sources */
}

/* Near (south) to far. Every column remembers the highest grid row it has filled. A sample that
 * lands above that mark fills down to it, so a slope facing the camera leaves no gap; one that
 * lands at or below it is hidden behind nearer ground and is skipped. Sample row r is the ground
 * that would fill grid row r if it were flat at sea level; three height rows ride along for the
 * slope. The rows sampled beyond the screen grow with the relief in sight, not with the peak at
 * the other end of the island. */
static void draw_ground(const Terrain *t, const ViewFrame *f, ViewOut *out) {
    Grid *g = &out->world;
    int32_t cols = g->cols;
    float *south = out->height_rows, *here = south + cols, *north = here + cols;
    PostRows posts = { t, f, north + cols, north + 2 * cols, NO_POSTS };
    GroundPalette palette;
    ground_palette_make(&palette);
    const float square_m = checker_square_m(f);
    for (int32_t col = 0; col < cols; col++) {
        out->top_rows[col] = g->rows;
        out->x_cells[col] = floor_to_i32(view_column_x(f, col) / square_m);
    }
    HeightRange heights = heights_in_sight(t, f);
    int32_t nearest = g->rows - 1 + (int32_t)ceilf(heights.highest_m * f->row_per_z_m);
    int32_t farthest = (int32_t)ceilf(heights.lowest_m * f->row_per_z_m - 0.5f);
    fill_height_row(&posts, nearest + 1, south);
    fill_height_row(&posts, nearest, here);
    for (int32_t row = nearest; row >= farthest; row--) {
        fill_height_row(&posts, row - 1, north);
        draw_ground_row(&(GroundPass){ f, g, out->top_rows, out->x_cells, &palette, t->sea_level_m,
                                       south, here, north },
                        row);
        float *recycled = south;
        south = here;
        here = north;
        north = recycled;
    }
}

/* The lowest and the highest surface the frame can show, water counting as its surface. A height
 * range says which posts can be on the picture, and those posts have a narrower range, so a few
 * rounds close in on it.
 * PERF: without it the ridge costs every frame its height in extra rows, wherever she stands. */
static HeightRange heights_in_sight(const Terrain *t, const ViewFrame *f) {
    HeightRange range = { fmaxf(t->min_height_m, t->sea_level_m),
                          fmaxf(t->max_height_m, t->sea_level_m) };
    for (int32_t round = 0; round < SIGHT_ROUNDS; round++) {
        range = heights_within(t, view_world_rect(f, range.lowest_m, range.highest_m), range);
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

/* 1 m; on the map, where a cell shows several metres, 100 m, or the squares would flicker */
static float checker_square_m(const ViewFrame *f) {
    return is_map(f) ? MAP_SQUARE_M : 1;
}

static bool is_map(const ViewFrame *f) {
    return f->rpm < 1;
}

/* A stream is one post wide and a cell of the map covers dozens, so the cells cannot look for the
 * streams: the streams look for their cells. */
static void draw_map_rivers(const Terrain *t, const ViewFrame *f, Grid *grid) {
    const Cell water = cell_of('~', MAP_RIVER);
    for (int32_t post = 0; t->catchment && post < t->posts_x * t->posts_y; post++) {
        if (t->catchment[post] < CATCHMENT_STEPS_PER_M * MAP_RIVER_SIDE_M ||
            t->height[post] < t->sea_level_m) {
            continue;
        }
        Vec3 at = { (float)(post % t->posts_x), (float)(post / t->posts_x), t->height[post] };
        ScreenPos on_screen = view_project(f, at);
        CellPos cell = { floor_to_i32(on_screen.col), floor_to_i32(on_screen.row) };
        /* in front of the ground of its own cell */
        grid_put_depth(grid, cell, on_screen.depth_m - MAP_RIVER_LIFT_ROWS / f->rpm, water);
    }
}

/* brighter on a slope that faces south; the sea darker with its depth */
static void ground_palette_make(GroundPalette *palette) {
    for (int32_t i = 0; i < GROUND_KINDS * 2 * SHADE_STEPS; i++) {
        int32_t kind = i / (2 * SHADE_STEPS), light = i / SHADE_STEPS % 2, step = i % SHADE_STEPS;
        float shade = 1 + (float)(step - SHADE_STEPS / 2) * SHADE_STEP;
        float depth = (float)step / (SHADE_STEPS - 1);
        palette->cells[kind][light][step] =
            kind == GROUND_SEA
                ? cell_of('~', rgb_between(SEA_SHALLOW, SEA_DEEP, depth))
                : cell_of(GROUND_LOOK[kind].glyph[light],
                          rgb_between((Rgb){ 0, 0, 0 }, GROUND_LOOK[kind].colour[light], shade));
    }
}

/* t = 0 is a, 1 is b, above 1 beyond it */
static Rgb rgb_between(Rgb a, Rgb b, float t) {
    return (Rgb){ (uint8_t)clampf(lerpf(a.r, b.r, t), 0, 255),
                  (uint8_t)clampf(lerpf(a.g, b.g, t), 0, 255),
                  (uint8_t)clampf(lerpf(a.b, b.b, t), 0, 255) };
}

/* The same bilinear sample as terrain_height, split in two: the two rows of posts around y are
 * resampled along x once and reused by every sample row between them (4 to 16 of them).
 * PERF: 0.100 ms -> 0.040 ms per frame against calling terrain_height per cell. */
static void fill_height_row(PostRows *posts, int32_t row, float *out_heights) {
    const ViewFrame *f = posts->frame;
    float y = clampf(f->origin.y - ((float)row + 0.5f) / f->rpm, 0, posts->terrain->last_y_m);
    int32_t near_post = (int32_t)y;
    if (near_post != posts->near_post) {
        load_posts(posts, near_post);
    }
    const float *near_posts = posts->near_posts, *far_posts = posts->far_posts;
    float along = y - (float)near_post;
    for (int32_t col = 0; col < f->cols; col++) {
        out_heights[col] = near_posts[col] + (far_posts[col] - near_posts[col]) * along;
    }
}

/* sample rows go north one at a time, so the far row usually becomes the near one */
static void load_posts(PostRows *posts, int32_t near_post) {
    if (near_post == posts->near_post + 1) {
        float *recycled = posts->near_posts;
        posts->near_posts = posts->far_posts;
        posts->far_posts = recycled;
    } else {
        fill_post_row(posts, near_post, posts->near_posts);
    }
    fill_post_row(posts, near_post + 1, posts->far_posts);
    posts->near_post = near_post;
}

static void fill_post_row(const PostRows *posts, int32_t post, float *out_heights) {
    const ViewFrame *f = posts->frame;
    for (int32_t col = 0; col < f->cols; col++) {
        out_heights[col] = terrain_height(posts->terrain, view_column_x(f, col), (float)post);
    }
}

/* The depth written is the farthest of this sample and its neighbours south and north, so the
 * cell is never nearer than any ground it shows and feet standing anywhere in it are not behind
 * it. Depth falls to the north on a face steeper than the view ray, so there the farthest ground
 * a filled span shows is the southern one.
 * `landed` is truncated, not floored: the two differ only above the grid's top row, and there
 * the row is clamped to 0 either way.
 * PERF: no libm call, float floor or colour maths per cell (a palette lookup instead):
 * 0.160 ms -> 0.075 ms per frame. */
static void draw_ground_row(const GroundPass *pass, int32_t row) {
    const ViewFrame *f = pass->frame;
    Grid *g = pass->grid;
    const float *south = pass->south, *here = pass->here, *north = pass->north;
    const float row_per_z = f->row_per_z_m, depth_per_z = f->depth_per_z_m;
    /* the two neighbours are two rows or columns apart */
    const float north_per_m = f->rpm / 2, east_per_m = f->cpm / 2;
    const float row_at_sea_level = (float)row + 0.5f;
    const float sea_level_m = pass->sea_level_m;
    const float y = f->origin.y - row_at_sea_level / f->rpm, row_m = 1 / f->rpm;
    const int32_t y_cell = floor_to_i32(y / checker_square_m(f)), cols = g->cols;
    for (int32_t col = 0; col < cols; col++) {
        int32_t top = pass->top_rows[col];
        float surface_m = here[col] > sea_level_m ? here[col] : sea_level_m;
        int32_t landed = (int32_t)(row_at_sea_level - surface_m * row_per_z);
        if (landed >= top) {
            continue;
        }
        landed = landed < 0 ? 0 : landed;
        bool sea = here[col] < sea_level_m;
        float above_sea_m = here[col] - sea_level_m;
        float to_north = (north[col] - south[col]) * north_per_m;
        float to_east =
            (here[col < cols - 1 ? col + 1 : col] - here[col > 0 ? col - 1 : 0]) * east_per_m;
        float shade_steps = sea ? -above_sea_m * SEA_STEPS_PER_M
                                : (to_north + WEST_LIGHT * to_east) * (SLOPE_SHADE / SHADE_STEP) +
                                      SHADE_STEPS / 2 + 0.5f;
        int32_t step = (int32_t)clampf(shade_steps, 0, SHADE_STEPS - 1);
        GroundKind kind = sea ? GROUND_SEA
                          : to_north * to_north + to_east * to_east > ROCK_SLOPE * ROCK_SLOPE
                              ? GROUND_ROCK
                          : above_sea_m < SAND_TO_M ? GROUND_SAND
                                                    : GROUND_EARTH;
        Cell cell = pass->palette->cells[kind][(pass->x_cells[col] + y_cell) & 1][step];
        float depth_m = y + surface_m * depth_per_z;
        float depth_south = sea ? depth_m : y - row_m + south[col] * depth_per_z;
        float depth_north = sea ? depth_m : y + row_m + north[col] * depth_per_z;
        depth_m = depth_south > depth_m ? depth_south : depth_m;
        depth_m = depth_north > depth_m ? depth_north : depth_m;
        for (int32_t i = col + landed * cols; i < col + top * cols; i += cols) {
            g->cells[i] = cell;
            g->depth_m[i] = depth_m;
        }
        pass->top_rows[col] = landed;
    }
}

static void draw_entities(const Sim *sim, const ViewFrame *f, ViewOut *out) {
    const World *w = &sim->world;
    const ViewFrame hero_frame = view_hero_frame(f);
    for (int32_t i = 0; i < w->nents; i++) {
        const Entity *e = &w->ents[i];
        bool hero = i == sim->hero_entity;
        FigureBox box = { entity_at(e, f->alpha), e->radius_m, e->height_m, 1, 0, FIGURE_PERSON };
        draw_figure_box(hero ? &out->hero : &out->fine, hero ? &hero_frame : f, box);
    }
}
