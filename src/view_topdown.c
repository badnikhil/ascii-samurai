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

#define SLOPE_SHADE_PER_M 0.7f /* brightness per metre of north-south slope: lit from the south */
#define SHADE_STEPS 64         /* brightness levels in the ground palette */
#define SHADE_STEP 0.01f       /* brightness between two levels: less than one colour level */
#define NO_POSTS (-2)          /* PostRows.near_post before anything is loaded */

static const Rgb GROUND_DARK = { 34, 38, 34 };
static const Rgb GROUND_LIGHT = { 58, 66, 58 };

/* PERF: the ground pass is the largest CPU cost of a frame, so it is shaped around its two inner
 * loops: the whole top-down draw went from 0.456 ms to 0.157 ms at 321x91 cells with the depth
 * plane included (make bench, 2026-12-23). The comments on fill_height_row and draw_ground_row
 * give each step. */
typedef struct { /* two rows of terrain posts resampled at the grid's columns */
    const Terrain *terrain;
    const ViewFrame *frame;
    float *near_posts, *far_posts; /* terrain rows near_post and near_post + 1 */
    int32_t near_post;
} PostRows;

typedef struct {
    Cell cells[2][SHADE_STEPS]; /* [light square][brightness level] */
} GroundPalette;

typedef struct { /* one ground pass: what its row loop reads and writes */
    const ViewFrame *frame;
    Grid *grid;
    int32_t *top_rows;      /* per column: the highest grid row filled so far */
    const int32_t *x_cells; /* per column: whole metres of x */
    const GroundPalette *palette;
    const float *south, *here, *north; /* heights on the sample row drawn and its neighbours */
} GroundPass;

static void draw_ground(const Terrain *t, const ViewFrame *f, ViewOut *out);
static void ground_palette_make(GroundPalette *palette);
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
    stones_draw_topdown(&scene->sim->stones, frame, out);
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
 * slope.
 * ponytail: the rows sampled beyond the screen grow with the tallest and lowest terrain anywhere
 * (7 rows per zoom step for the 2.5 m hill); with real relief, bound them by the heights near
 * the view (a coarse max-height map) instead. */
static void draw_ground(const Terrain *t, const ViewFrame *f, ViewOut *out) {
    Grid *g = &out->world;
    int32_t cols = g->cols;
    float *south = out->height_rows, *here = south + cols, *north = here + cols;
    PostRows posts = { t, f, north + cols, north + 2 * cols, NO_POSTS };
    GroundPalette palette;
    ground_palette_make(&palette);
    for (int32_t col = 0; col < cols; col++) {
        out->top_rows[col] = g->rows;
        out->x_cells[col] = floor_to_i32(view_column_x(f, col));
    }
    int32_t nearest = g->rows - 1 + (int32_t)ceilf(t->max_height_m * f->row_per_z_m);
    int32_t farthest = (int32_t)ceilf(t->min_height_m * f->row_per_z_m - 0.5f);
    fill_height_row(&posts, nearest + 1, south);
    fill_height_row(&posts, nearest, here);
    for (int32_t row = nearest; row >= farthest; row--) {
        fill_height_row(&posts, row - 1, north);
        draw_ground_row(
            &(GroundPass){ f, g, out->top_rows, out->x_cells, &palette, south, here, north }, row);
        float *recycled = south;
        south = here;
        here = north;
        north = recycled;
    }
}

/* the checker stand-in for terrain materials, brighter on a slope that faces south */
static void ground_palette_make(GroundPalette *palette) {
    for (int32_t light = 0; light < 2; light++) {
        Rgb c = light ? GROUND_LIGHT : GROUND_DARK;
        char glyph = light ? ':' : '.';
        for (int32_t step = 0; step < SHADE_STEPS; step++) {
            float shade = 1 + (float)(step - SHADE_STEPS / 2) * SHADE_STEP;
            Rgb shaded = { (uint8_t)clampf((float)c.r * shade, 0, 255),
                           (uint8_t)clampf((float)c.g * shade, 0, 255),
                           (uint8_t)clampf((float)c.b * shade, 0, 255) };
            palette->cells[light][step] = cell_of(glyph, shaded);
        }
    }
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
    const float steps_per_m = SLOPE_SHADE_PER_M / SHADE_STEP;
    const float row_at_sea_level = (float)row + 0.5f;
    const float y = f->origin.y - row_at_sea_level / f->rpm, row_m = 1 / f->rpm;
    const int32_t y_cell = floor_to_i32(y), cols = g->cols;
    for (int32_t col = 0; col < cols; col++) {
        int32_t top = pass->top_rows[col];
        int32_t landed = (int32_t)(row_at_sea_level - here[col] * row_per_z);
        if (landed >= top) {
            continue;
        }
        landed = landed < 0 ? 0 : landed;
        int32_t step = (int32_t)((north[col] - south[col]) * steps_per_m + SHADE_STEPS / 2 + 0.5f);
        step = step < 0 ? 0 : step >= SHADE_STEPS ? SHADE_STEPS - 1 : step;
        Cell cell = pass->palette->cells[(pass->x_cells[col] + y_cell) & 1][step];
        float depth_m = y + here[col] * depth_per_z;
        float depth_south = y - row_m + south[col] * depth_per_z;
        float depth_north = y + row_m + north[col] * depth_per_z;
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
        FigureBox box = { entity_at(e, f->alpha), e->radius_m, e->height_m, 1, 0 };
        draw_figure_box(hero ? &out->hero : &out->fine, hero ? &hero_frame : f, box);
    }
}
