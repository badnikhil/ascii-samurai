/* view_occlusion_fixture: what the tests of view_occlusion share: test_view_occlusion.c,
 * test_view_slab.c, test_view_occlusion_side.c. */
#ifndef VIEW_OCCLUSION_FIXTURE_H
#define VIEW_OCCLUSION_FIXTURE_H
#include <math.h>

#include "view.h"
#include "view_grounds.h"

#define SCREEN_COLS 120
#define SCREEN_ROWS 60
#define ZOOM_STEPS 3
#define FIGURE_RADIUS_M 0.3f
#define FIGURE_HEIGHT_M 1.7f
#define LOW_HEIGHT_M 0.5f /* under FOREGROUND_MAX_HEIGHT_M: never a ghost */
#define CLIFF_FOOT_Y_M 60.0f

typedef struct { /* how draw_one_figure looks at its figure */
    ViewKind kind;
    float cpm;
    float height_m;
} Shot;

static const float ZOOM_CPM[ZOOM_STEPS] = { 8, 16, 32 };

static const Cell INK = { 'x' - GLYPH_FIRST, 9, 9, 9 };

static inline ViewScene scene_looking_at(const Sim *sim, const Camera *camera, Vec3 focus);
static inline int32_t ink_count(const Grid *g);
static inline int32_t draw_one_figure(Sim *sim, Shot shot, Vec3 feet, ViewOut *out);
static inline int32_t bare_figure_cells(Shot shot, ViewOut *out);

static inline ViewScene scene_looking_at(const Sim *sim, const Camera *camera, Vec3 focus) {
    return (ViewScene){ sim, camera, 1.0f, focus, 0 };
}

/* of the figures */
static inline int32_t ink_count(const Grid *g) {
    int32_t ink = 0;
    for (int32_t i = 0; i < g->cols * g->rows; i++) {
        const uint8_t glyph = g->cells[i].glyph;
        ink += glyph != GLYPH_NONE && !is_ground_on_figure_grid(glyph);
    }
    return ink;
}

/* the world's only entity, looked straight at; returns how many of its cells are left */
static inline int32_t draw_one_figure(Sim *sim, Shot shot, Vec3 feet, ViewOut *out) {
    sim->world.nents = 0;
    world_add_entity(&sim->world, feet, FIGURE_RADIUS_M, shot.height_m);
    Camera camera = { feet, feet, shot.cpm };
    ViewScene scene = scene_looking_at(sim, &camera, feet);
    view_draw(shot.kind, &scene, out);
    return ink_count(&out->fine);
}

/* the same figure with no ground and no resolve: every cell of its box */
static inline int32_t bare_figure_cells(Shot shot, ViewOut *out) {
    Vec3 feet = { 40, 40, 0 };
    Camera camera = { feet, feet, shot.cpm };
    ViewScene scene = scene_looking_at(level_ground(), &camera, feet);
    ViewFrame f = view_frame_make(shot.kind, &scene, &out->world);
    grid_clear(&out->fine);
    draw_figure_box(&out->fine, &f,
                    (FigureBox){ feet, FIGURE_RADIUS_M, shot.height_m, 1, 0, FIGURE_PERSON });
    return ink_count(&out->fine);
}
#endif
