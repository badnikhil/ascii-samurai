#include "view_topdown.h"

#include <math.h>

#define OBLIQUE_Z 0.7f         /* a metre of height rises this many metres of depth up the screen */
#define SLOPE_SHADE_PER_M 0.7f /* brightness per metre of north-south slope: lit from the south */
#define GROUND_ROWS_BELOW 8    /* world rows below the screen that a hill can still lift into it */

static const Rgb GROUND_DARK = { 34, 38, 34 };
static const Rgb GROUND_LIGHT = { 58, 66, 58 };

typedef struct {                  /* the projection for one frame */
    float cpm, rpm;               /* cells and rows per metre */
    float origin_col, origin_row; /* world cell at the screen's top-left */
} Projection;

static Projection projection_of(const ViewScene *scene, const Grid *g, Vec2 *out_scroll);
static void draw_ground(const ViewScene *scene, const Projection *p, ViewOut *out);
static void fill_height_row(const Terrain *t, const Projection *p, int32_t row, float *out_heights,
                            int32_t cols);
static void draw_ground_row(const Projection *p, Grid *g, int32_t row, const float *const *heights);
static void draw_entities(const ViewScene *scene, const Projection *p, Grid *fine);
static Rgb shaded(Rgb c, float shade);

void view_topdown_draw(const ViewScene *scene, ViewOut *out) {
    Projection p = projection_of(scene, &out->world, &out->scroll);
    draw_ground(scene, &p, out);
    if (scene->ground_debug) {
        GroundTopdownFrame frame = { p.cpm, p.rpm, p.rpm * OBLIQUE_Z, p.origin_col, p.origin_row };
        ground_debug_draw_topdown(scene->ground_debug, &scene->world->terrain, frame, &out->world);
    }
    draw_entities(scene, &p, &out->fine);
}

static Projection projection_of(const ViewScene *scene, const Grid *g, Vec2 *out_scroll) {
    Projection p;
    p.cpm = scene->camera->cells_per_metre;
    p.rpm = p.cpm / CELL_ASPECT;
    Vec2 cam = camera_at(scene->camera, scene->alpha);
    float cam_col = cam.x * p.cpm, cam_row = -cam.y * p.rpm;
    p.origin_col = floorf(cam_col) - (float)(g->cols / 2);
    p.origin_row = floorf(cam_row) - (float)(g->rows / 2);
    *out_scroll = (Vec2){ cam_col - floorf(cam_col), cam_row - floorf(cam_row) };
    return p;
}

/* far (north) to near, so a hill overwrites what lies behind it; three height
 * rows ride along for the slope */
static void draw_ground(const ViewScene *scene, const Projection *p, ViewOut *out) {
    Grid *g = &out->world;
    int32_t cols = g->cols, first = -1, last = g->rows + GROUND_ROWS_BELOW;
    float *rows[HEIGHT_ROWS] = { out->height_rows, out->height_rows + cols,
                                 out->height_rows + 2 * cols };
    fill_height_row(&scene->world->terrain, p, first - 1, rows[0], cols);
    fill_height_row(&scene->world->terrain, p, first, rows[1], cols);
    for (int32_t row = first; row < last; row++) {
        fill_height_row(&scene->world->terrain, p, row + 1, rows[2], cols);
        draw_ground_row(p, g, row, (const float *const *)rows);
        float *north = rows[0];
        rows[0] = rows[1];
        rows[1] = rows[2];
        rows[2] = north;
    }
}

static void fill_height_row(const Terrain *t, const Projection *p, int32_t row, float *out_heights,
                            int32_t cols) {
    float y = -(p->origin_row + (float)row + 0.5f) / p->rpm;
    for (int32_t col = 0; col < cols; col++) {
        float x = (p->origin_col + (float)col + 0.5f) / p->cpm;
        out_heights[col] = terrain_height(t, x, y);
    }
}

static void draw_ground_row(const Projection *p, Grid *g, int32_t row,
                            const float *const *heights) {
    const float *north = heights[0], *here = heights[1], *south = heights[2];
    float y = -(p->origin_row + (float)row + 0.5f) / p->rpm;
    for (int32_t col = 0; col < g->cols; col++) {
        float x = (p->origin_col + (float)col + 0.5f) / p->cpm;
        float slope = north[col] - south[col];
        float shade = 1 + slope * SLOPE_SHADE_PER_M;
        int32_t screen_row = (int32_t)floorf((float)row - here[col] * p->rpm * OBLIQUE_Z);
        bool light = terrain_checker_light(x, y);
        Cell cell = light ? cell_of(':', shaded(GROUND_LIGHT, shade))
                          : cell_of('.', shaded(GROUND_DARK, shade));
        grid_put(g, (CellPos){ col, screen_row }, cell);
    }
}

static void draw_entities(const ViewScene *scene, const Projection *p, Grid *fine) {
    const World *w = scene->world;
    for (int32_t i = 0; i < w->nents; i++) {
        const Entity *e = &w->ents[i];
        Vec3 at = entity_at(e, scene->alpha);
        float col = at.x * p->cpm - p->origin_col;
        float row = -at.y * p->rpm - p->origin_row - at.z * p->rpm * OBLIQUE_Z;
        FigureBox box = { { col * FINE_SCALE, row * FINE_SCALE },
                          e->radius_m * 2 * p->cpm * FINE_SCALE,
                          e->height_m * p->rpm * OBLIQUE_Z * FINE_SCALE,
                          1.0f };
        draw_figure_box(fine, box);
    }
}

static Rgb shaded(Rgb c, float shade) {
    return (Rgb){ (uint8_t)clampf((float)c.r * shade, 0, 255),
                  (uint8_t)clampf((float)c.g * shade, 0, 255),
                  (uint8_t)clampf((float)c.b * shade, 0, 255) };
}
