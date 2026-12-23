#include "rain_draw.h"

#include <math.h>

#include "clock.h"
#include "glyphs.h"

#define SHUTTER_S 0.03f /* a streak is the way a drop falls in this time */
#define STREAK_MOST 4   /* cells */
#define DOT_BELOW_MM 0.7f
#define DIM_LEAST 0.45f
#define BRIGHT_FROM_MM 2.5f
#define CROWN_STEPS 9 /* so long a splash is seen */
#define RING_STEPS 40
static const Rgb WATER = { 165, 190, 220 };

static void draw_rain(const Rain *rain, const ViewFrame *f, ViewOut *out, ViewKind kind);
static void draw_drop(const Rain *rain, int32_t i, const ViewFrame *f, Grid *g, ViewKind kind);
static void draw_splash(const Rain *rain, const RainLanding *landing, const ViewFrame *f, Grid *g,
                        ViewKind kind);
static SlabLook slab_look(const ViewFrame *f, Vec3 at, ViewKind kind);
static ScreenPos on_figure_grid(const ViewFrame *f, Vec3 at);
static float brightness_of(float diameter_mm);

void rain_draw_topdown(const Rain *rain, const ViewFrame *frame, ViewOut *out) {
    draw_rain(rain, frame, out, VIEW_TOPDOWN);
}

void rain_draw_side(const Rain *rain, const ViewFrame *frame, ViewOut *out) {
    draw_rain(rain, frame, out, VIEW_SIDE);
}

static void draw_rain(const Rain *rain, const ViewFrame *f, ViewOut *out, ViewKind kind) {
    for (int32_t i = 0; i < rain->count; i++) {
        draw_drop(rain, i, f, &out->fine, kind);
    }
    if (rain->count == 0) {
        return;
    }
    for (uint32_t back = 1; back <= rain->landed && back <= RAIN_LANDINGS; back++) {
        const RainLanding *landing = &rain->landings[(rain->landed - back) % RAIN_LANDINGS];
        if (rain->step - landing->step >= RING_STEPS) {
            break; /* the ones before it are older still */
        }
        draw_splash(rain, landing, f, &out->fine, kind);
    }
}

static void draw_drop(const Rain *rain, int32_t i, const ViewFrame *f, Grid *g, ViewKind kind) {
    const float back_s = (1 - f->alpha) * SIM_DT_S;
    const Vec3 speed = { rain->east_mps[i], rain->north_mps[i], -rain->fall_mps[i] };
    const Vec3 at =
        vec3_sub((Vec3){ rain->x_m[i], rain->y_m[i], rain->z_m[i] }, vec3_scale(speed, back_s));
    const ScreenPos head = on_figure_grid(f, at);
    if (!(head.col >= 0 && head.row >= 0 && head.col < (float)g->cols &&
          head.row < (float)g->rows)) {
        return;
    }
    const SlabLook look = slab_look(f, at, kind);
    if (look.slab == SLAB_OUT) {
        return;
    }
    const float d_mm = rain->diameter_mm[i];
    const ScreenPos tail = on_figure_grid(f, vec3_sub(at, vec3_scale(speed, SHUTTER_S)));
    const float dcol = head.col - tail.col, drow = head.row - tail.row;
    const float cells = clampf(fmaxf(fabsf(dcol), fabsf(drow)), 1, STREAK_MOST);
    const char glyph = d_mm < DOT_BELOW_MM ? '\'' : glyph_direction(dcol, drow);
    const float bright = brightness_of(d_mm) * look.brightness;
    for (int32_t k = 0; (float)k < cells; k++) { /* fainter towards its tail */
        const float part = (float)k / cells;
        const CellPos cell = { floor_to_i32(head.col - dcol * part),
                               floor_to_i32(head.row - drow * part) };
        grid_put_depth(g, cell, head.depth_m,
                       cell_of(glyph, rgb_scaled(WATER, bright * (1 - 0.5f * part))));
    }
}

static void draw_splash(const Rain *rain, const RainLanding *landing, const ViewFrame *f, Grid *g,
                        ViewKind kind) {
    const SlabLook look = slab_look(f, landing->at, kind);
    const int32_t age = (int32_t)(rain->step - landing->step);
    const bool is_ring = landing->surface == RAIN_ON_WATER;
    if (look.slab == SLAB_OUT || (!is_ring && age >= CROWN_STEPS)) {
        return;
    }
    const ScreenPos at = on_figure_grid(f, landing->at);
    const CellPos middle = { floor_to_i32(at.col), floor_to_i32(at.row) - 1 };
    const float left = 1 - (float)age / (float)(is_ring ? RING_STEPS : CROWN_STEPS);
    const Rgb colour =
        rgb_scaled(WATER, brightness_of(landing->diameter_mm) * look.brightness * left);
    const float depth_m = at.depth_m - DEPTH_EPSILON_M; /* over the ground it lies on */
    if (is_ring) {
        const int32_t out = 1 + age * 3 / RING_STEPS;
        grid_put_depth(g, (CellPos){ middle.col - out, middle.row }, depth_m, cell_of('(', colour));
        grid_put_depth(g, (CellPos){ middle.col + out, middle.row }, depth_m, cell_of(')', colour));
        return;
    }
    if (!landing->has_crown) {
        grid_put_depth(g, middle, depth_m, cell_of('.', colour));
        return;
    }
    const int32_t out = 1 + age / 4, up = age < CROWN_STEPS / 2;
    grid_put_depth(g, middle, depth_m, cell_of(up ? 'o' : '~', colour));
    grid_put_depth(g, (CellPos){ middle.col - out, middle.row - up }, depth_m,
                   cell_of('\'', colour));
    grid_put_depth(g, (CellPos){ middle.col + out, middle.row - up }, depth_m,
                   cell_of(',', colour));
}

/* from above there is no slab: all of it is seen */
static SlabLook slab_look(const ViewFrame *f, Vec3 at, ViewKind kind) {
    return kind == VIEW_SIDE ? view_slab_look(f, at, 0) : (SlabLook){ SLAB_FAR, 1, 0 };
}

static ScreenPos on_figure_grid(const ViewFrame *f, Vec3 at) {
    const ScreenPos world = view_project(f, at);
    return (ScreenPos){ world.col * FINE_SCALE, world.row * FINE_SCALE, world.depth_m };
}

static float brightness_of(float diameter_mm) {
    return lerpf(DIM_LEAST, 1, clampf(diameter_mm / BRIGHT_FROM_MM, 0, 1));
}
