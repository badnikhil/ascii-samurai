#include "far_land.h"

#include <math.h>

#include "sky_view.h"

#define EYE_HEIGHT_M 1.6f /* of hers, over the ground she stands on */
#define STEP_GROWTH 0.05f /* of the distance: from 160 m on a step is longer than a coarse post */
#define REACH_M 1000.0f   /* about the length of the island */
/* the rise over run of a line that meets no land: far below the picture */
#define STRAIGHT_DOWN -1000.0f

typedef struct { /* rises over run from her eyes, of what stands in one direction */
    float top;   /* the highest land */
    float foot;  /* the first shore, when water lies in front of all of it */
} Outline;

static Outline look_along(const Terrain *t, Vec3 eye, Vec2 toward, float from_m);
static float rows_down(SkyFrame sky, Vec2 toward, float rise);

void far_land_draw_side(const Terrain *t, const ViewFrame *frame, SkyAir *air) {
    const SkyFrame sky = sky_frame_of(frame);
    const Vec3 eye = { frame->focus.x, frame->focus.y, frame->focus_ground_m + EYE_HEIGHT_M };
    const float cols = (float)(frame->cols - 1) / (SKY_AIR_COLS - 1);
    const float screen_rows = (float)(frame->rows - 1);
    for (int32_t col = 0; col < SKY_AIR_COLS; col++) {
        const Vec3 level = sky_direction_at(sky, (ScreenPos){ (float)col * cols, sky.row, 0 });
        const Vec2 toward = { level.x, level.y };
        const Outline land = look_along(t, eye, toward, frame->slab_far_y_m - frame->focus.y);
        air->far_land[col] = (Rgbf){ rows_down(sky, toward, land.top) / screen_rows,
                                     rows_down(sky, toward, land.foot) / screen_rows, 0 };
    }
}

/* A shore between two steps is found by its height, or the outline would jerk as she walks and the
 * steps move over the land with her. */
static Outline look_along(const Terrain *t, Vec3 eye, Vec2 toward, float from_m) {
    Outline land = { STRAIGHT_DOWN, STRAIGHT_DOWN };
    const float highest_m = t->max_height_m - eye.z, sea_m = t->sea_level_m;
    float before_m = NAN; /* the ground at the step before; compares false with everything */
    float step_m = 0;
    for (float away_m = from_m; away_m < REACH_M; away_m += step_m) {
        if (highest_m > 0 && highest_m < land.top * away_m) {
            break; /* nothing farther off is high enough to show over it */
        }
        const float height_m =
            terrain_coarse_height(t, eye.x + toward.x * away_m, eye.y + toward.y * away_m);
        const bool is_land = height_m > sea_m;
        if (is_land ? before_m <= sea_m : before_m > sea_m) {
            const float back = (height_m - sea_m) / (height_m - before_m); /* 0..1 of the step */
            const float shore = (sea_m - eye.z) / (away_m - back * step_m);
            land.foot = land.top == STRAIGHT_DOWN ? shore : land.foot;
            land.top = fmaxf(land.top, shore);
        }
        if (is_land) {
            land.top = fmaxf(land.top, (height_m - eye.z) / away_m);
        }
        before_m = height_m;
        step_m = fmaxf(TERRAIN_COARSE_M, STEP_GROWTH * away_m);
    }
    return land;
}

/* of a line of sight, where it meets the picture; the projection of sky_project */
static float rows_down(SkyFrame sky, Vec2 toward, float rise) {
    const float level = 1 / sqrtf(1 + rise * rise);
    const Vec3 up = { toward.x * level, toward.y * level, rise * level };
    return sky_project(sky, up, 0).row;
}
