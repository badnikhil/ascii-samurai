#include "view_side.h"

#include <math.h>

#define HORIZON_FRACTION 0.72f     /* screen row of z = 0 as a fraction of the height */
#define SLOPE_GLYPH_THRESHOLD 0.3f /* metres of rise per metre before the surface shows / or \ */
#define DEPTH_FADE_M                                                           \
    20.0f /* an entity this far from the camera plane draws at half brightness \
           */

static const Rgb UNDERGROUND_DARK = { 30, 32, 30 };
static const Rgb UNDERGROUND_LIGHT = { 44, 48, 44 };
static const Rgb SURFACE = { 120, 140, 120 };

typedef struct {
    float cpm, rpm, origin_col;
    float cam_y; /* the depth plane the ground cross-section is cut at */
    int32_t horizon_row;
} Projection;

static Projection projection_of(const ViewScene *scene, const Grid *g, Vec2 *out_scroll);
static void draw_ground(const ViewScene *scene, const Projection *p, Grid *g);
static void draw_column(const Projection *p, Grid *g, int32_t col, float x, float height,
                        float slope);
static void draw_entities_far_to_near(const ViewScene *scene, const Projection *p, Grid *fine);
static void sort_by_depth(const Entity *ents, int32_t n, float alpha, int32_t *out_order);
static char surface_glyph(float slope);

void view_side_draw(const ViewScene *scene, ViewOut *out) {
    Projection p = projection_of(scene, &out->world, &out->scroll);
    draw_ground(scene, &p, &out->world);
    if (scene->ground_debug) {
        GroundSideFrame frame = { p.cpm, p.rpm, p.origin_col, p.cam_y, p.horizon_row };
        ground_debug_draw_side(scene->ground_debug, &scene->world->terrain, frame, &out->world);
    }
    draw_entities_far_to_near(scene, &p, &out->fine);
}

static Projection projection_of(const ViewScene *scene, const Grid *g, Vec2 *out_scroll) {
    Projection p;
    p.cpm = scene->camera->cells_per_metre;
    p.rpm = p.cpm / CELL_ASPECT;
    Vec2 cam = camera_at(scene->camera, scene->alpha);
    float cam_col = cam.x * p.cpm;
    p.origin_col = floorf(cam_col) - (float)(g->cols / 2);
    p.cam_y = cam.y;
    p.horizon_row = (int32_t)((float)g->rows * HORIZON_FRACTION);
    *out_scroll = (Vec2){ cam_col - floorf(cam_col), 0 };
    return p;
}

static void draw_ground(const ViewScene *scene, const Projection *p, Grid *g) {
    const Terrain *t = &scene->world->terrain;
    for (int32_t col = 0; col < g->cols; col++) {
        float x = (p->origin_col + (float)col + 0.5f) / p->cpm;
        float height = terrain_height(t, x, p->cam_y);
        float slope = terrain_height(t, x + 0.5f, p->cam_y) - terrain_height(t, x - 0.5f, p->cam_y);
        draw_column(p, g, col, x, height, slope);
    }
}

/* the surface cell, then the cross-section below it down to the bottom of the
 * screen */
static void draw_column(const Projection *p, Grid *g, int32_t col, float x, float height,
                        float slope) {
    int32_t surface_row = p->horizon_row - (int32_t)floorf(height * p->rpm);
    grid_put(g, (CellPos){ col, surface_row }, cell_of(surface_glyph(slope), SURFACE));
    for (int32_t row = surface_row + 1; row < g->rows; row++) {
        float depth_m = (float)(row - surface_row) / p->rpm;
        bool light = terrain_checker_light(x, depth_m);
        Cell cell = light ? cell_of(':', UNDERGROUND_LIGHT) : cell_of('.', UNDERGROUND_DARK);
        grid_put(g, (CellPos){ col, row }, cell);
    }
}

static void draw_entities_far_to_near(const ViewScene *scene, const Projection *p, Grid *fine) {
    const World *w = scene->world;
    int32_t order[MAX_ENTITIES];
    sort_by_depth(w->ents, w->nents, scene->alpha, order);
    for (int32_t k = 0; k < w->nents; k++) {
        const Entity *e = &w->ents[order[k]];
        Vec3 at = entity_at(e, scene->alpha);
        float col = at.x * p->cpm - p->origin_col, row = (float)p->horizon_row - at.z * p->rpm;
        float fade = 1 / (1 + fabsf(at.y - p->cam_y) / DEPTH_FADE_M);
        FigureBox box = { { col * FINE_SCALE, row * FINE_SCALE },
                          e->radius_m * 2 * p->cpm * FINE_SCALE,
                          e->height_m * p->rpm * FINE_SCALE,
                          fade };
        draw_figure_box(fine, box);
    }
}

/* insertion sort, deepest (largest y) first; MAX_ENTITIES is tens, not
 * thousands */
static void sort_by_depth(const Entity *ents, int32_t n, float alpha, int32_t *out_order) {
    float depth[MAX_ENTITIES];
    for (int32_t i = 0; i < n; i++) {
        out_order[i] = i;
        depth[i] = entity_at(&ents[i], alpha).y;
    }
    for (int32_t i = 1; i < n; i++) {
        for (int32_t j = i; j > 0 && depth[out_order[j]] > depth[out_order[j - 1]]; j--) {
            int32_t swap = out_order[j];
            out_order[j] = out_order[j - 1];
            out_order[j - 1] = swap;
        }
    }
}

static char surface_glyph(float slope) {
    if (slope > SLOPE_GLYPH_THRESHOLD) {
        return '/';
    }
    if (slope < -SLOPE_GLYPH_THRESHOLD) {
        return '\\';
    }
    return '_';
}
