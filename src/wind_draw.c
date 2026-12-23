#include "wind_draw.h"

#include <math.h>

#include "glyphs.h"

#define ARROW_SPACING_M 1.0f
#define ARROW_SECONDS 0.10f /* an arrow is as long as the air moves in this time */
#define ARROW_LIFT_M 0.3f   /* over the ground, so that a bump in it does not cut the arrow */
#define SPEED_STEP_MPS 3.0f /* between two colours */
#define SPEED_COLOURS 5
#define SIDE_HEIGHTS 5

static const Rgb SPEED_COLOUR[SPEED_COLOURS] = {
    { 70, 90, 190 },  /* calm */
    { 60, 190, 210 }, /* 3 m/s: leaves move */
    { 130, 230, 90 }, /* 6 m/s: small branches move */
    { 255, 205, 50 }, /* 9 m/s: small trees sway */
    { 255, 80, 60 },  /* 12 m/s and more: hard to hold an umbrella */
};
static const float SIDE_HEIGHT_M[SIDE_HEIGHTS] = { 0.5f, 1, 2, 4, 7 };

typedef struct {
    Vec3 middle_m;
    Vec2 velocity_mps;
} WindArrow;

static void draw_arrow(const ViewFrame *f, Grid *g, WindArrow arrow);
static char arrow_head(float dcol, float drow, Vec2 velocity_mps);
static FlaggedCell self_lit(char glyph, Rgb colour);
static Rgb speed_colour(float speed_mps);

void wind_draw_topdown(const WindField *wind, const Terrain *terrain, const ViewFrame *frame,
                       ViewOut *out) {
    WorldRect seen = view_world_rect(frame, terrain->min_height_m, terrain->max_height_m);
    for (float y = ceilf(seen.y0); y <= seen.y1; y += ARROW_SPACING_M) {
        for (float x = ceilf(seen.x0); x <= seen.x1; x += ARROW_SPACING_M) {
            Vec3 middle_m = { x, y, terrain_height(terrain, x, y) + ARROW_LIFT_M };
            draw_arrow(frame, &out->world, (WindArrow){ middle_m, wind_at_ref(wind, x, y) });
        }
    }
}

void wind_draw_side(const WindField *wind, const Terrain *terrain, const ViewFrame *frame,
                    ViewOut *out) {
    const float y = frame->focus.y;
    WorldRect seen = view_world_rect(frame, 0, 0);
    for (int32_t i = 0; i < SIDE_HEIGHTS; i++) {
        float factor = wind_height_factor(SIDE_HEIGHT_M[i], WIND_ROUGHNESS_SHORT_GRASS_M);
        for (float x = ceilf(seen.x0); x <= seen.x1; x += ARROW_SPACING_M) {
            Vec3 middle_m = { x, y, terrain_height(terrain, x, y) + SIDE_HEIGHT_M[i] };
            Vec2 velocity_mps = vec2_scale(wind_at_ref(wind, x, y), factor);
            draw_arrow(frame, &out->world, (WindArrow){ middle_m, velocity_mps });
        }
    }
}

/* a shaft of line glyphs from the tail to the head, one cell per step of the longer axis */
static void draw_arrow(const ViewFrame *f, Grid *g, WindArrow arrow) {
    Vec2 half_m = vec2_scale(arrow.velocity_mps, ARROW_SECONDS / 2);
    Vec3 middle = arrow.middle_m;
    ScreenPos tail = view_project(f, (Vec3){ middle.x - half_m.x, middle.y - half_m.y, middle.z });
    ScreenPos head = view_project(f, (Vec3){ middle.x + half_m.x, middle.y + half_m.y, middle.z });
    float depth_m = view_project(f, middle).depth_m;
    float dcol = head.col - tail.col, drow = head.row - tail.row;
    int32_t steps = (int32_t)ceilf(fmaxf(fabsf(dcol), fabsf(drow)));
    Rgb colour = speed_colour(vec2_len(arrow.velocity_mps));
    CellPos tip = { floor_to_i32(head.col), floor_to_i32(head.row) };
    grid_put_flagged(g, tip, depth_m, self_lit(arrow_head(dcol, drow, arrow.velocity_mps), colour));
    char line = glyph_direction(dcol, drow);
    FlaggedCell shaft =
        self_lit(line == '-' ? '=' : line, colour); /* a single line is hard to see */
    for (int32_t i = 1; i <= steps; i++) {
        float back = (float)i / (float)steps;
        CellPos at = { floor_to_i32(head.col - dcol * back), floor_to_i32(head.row - drow * back) };
        grid_put_flagged(g, at, depth_m, shaft); /* never over the tip: equal depth, first wins */
    }
}

/* the colours are a scale to read, so daylight and night leave them alone */
static FlaggedCell self_lit(char glyph, Rgb colour) {
    return (FlaggedCell){ cell_of(glyph, colour), CELL_EMISSIVE };
}

static char arrow_head(float dcol, float drow, Vec2 velocity_mps) {
    if (fabsf(dcol) < 1 && fabsf(drow) < 1) {
        return velocity_mps.y > 0 ? 'x' : 'o';
    }
    if (fabsf(dcol) >= fabsf(drow) * CELL_ASPECT) {
        return dcol > 0 ? '>' : '<';
    }
    return drow > 0 ? 'v' : '^';
}

static Rgb speed_colour(float speed_mps) {
    float step = clampf(speed_mps / SPEED_STEP_MPS, 0, SPEED_COLOURS - 1);
    int32_t below = step < SPEED_COLOURS - 2 ? (int32_t)step : SPEED_COLOURS - 2;
    float t = step - (float)below;
    Rgb a = SPEED_COLOUR[below], b = SPEED_COLOUR[below + 1];
    return (Rgb){ (uint8_t)lerpf(a.r, b.r, t), (uint8_t)lerpf(a.g, b.g, t),
                  (uint8_t)lerpf(a.b, b.b, t) };
}
