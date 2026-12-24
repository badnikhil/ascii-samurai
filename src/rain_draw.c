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

typedef struct { /* boxes of rain beside and over the one she is in; the last ones included */
    int32_t x0, x1, y0, y1, z1;
} Boxes;

typedef struct {
    Vec3 at, speed;
    float d_mm;
} Streak;

static void draw_rain(const Rain *rain, const ViewFrame *f, ViewOut *out, ViewKind kind);
static Boxes boxes_in_picture(const Rain *rain, const ViewFrame *f, ViewKind kind);
static void draw_drop(const Rain *rain, int32_t i, Boxes boxes, const ViewFrame *f, Grid *g);
static void draw_streak(const Streak *streak, const ViewFrame *f, Grid *g, SlabLook look);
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
    const Boxes boxes = boxes_in_picture(rain, f, kind);
    const float beside = RAIN_BOX_M * f->cpm / (float)f->cols; /* 1: the box fills the picture */
    for (int32_t i = 0; i < rain->count; i++) {
        if (rain_drop_is_kept(rain, i, beside * beside)) {
            draw_drop(rain, i, boxes, f, &out->fine);
        }
    }
    for (uint32_t back = 1; back <= rain->landed && back <= RAIN_LANDINGS; back++) {
        const RainLanding *landing = &rain->landings[(rain->landed - back) % RAIN_LANDINGS];
        if (rain->step - landing->step >= RING_STEPS) {
            break; /* the ones before it are older still */
        }
        draw_splash(rain, landing, f, &out->fine, kind);
    }
}

/* from the side only the one she is in, as deep as it is, and those over it */
static Boxes boxes_in_picture(const Rain *rain, const ViewFrame *f, ViewKind kind) {
    const float west = f->origin.x - (float)rain->first_ix * RAIN_CELL_M;
    Boxes boxes = { .x0 = floor_to_i32(west / RAIN_BOX_M),
                    .x1 = floor_to_i32((west + (float)f->cols / f->cpm) / RAIN_BOX_M) };
    if (kind == VIEW_SIDE) {
        const float over_lid_m = f->origin.z - rain->base_m - RAIN_HIGH_M;
        boxes.z1 = (int32_t)ceilf(fmaxf(over_lid_m, 0) / (RAIN_HIGH_M - RAIN_FADES_M));
        return boxes;
    }
    const float north = f->origin.y - (float)rain->first_iy * RAIN_CELL_M +
                        (f->origin.z - rain->base_m) * f->row_per_z_m / f->row_per_y_m;
    const float deep_m = ((float)f->rows + RAIN_HIGH_M * f->row_per_z_m) / f->row_per_y_m;
    boxes.y0 = floor_to_i32((north - deep_m) / RAIN_BOX_M);
    boxes.y1 = floor_to_i32(north / RAIN_BOX_M);
    return boxes;
}

static void draw_drop(const Rain *rain, int32_t i, Boxes boxes, const ViewFrame *f, Grid *g) {
    const Vec3 speed = { rain->east_mps[i], rain->north_mps[i], -rain->fall_mps[i] };
    const Vec3 end = { rain->x_m[i], rain->y_m[i], rain->z_m[i] };
    const Vec3 at = vec3_sub(end, vec3_scale(speed, (1 - f->alpha) * SIM_DT_S));
    const float lid_m = rain->base_m + RAIN_HIGH_M;
    /* Each comes and goes at its own height. A dim one would be a dark mark before a bright sky. */
    const float own_m =
        RAIN_FADES_M * (rain->diameter_mm[i] * 311.7f - floorf(rain->diameter_mm[i] * 311.7f));
    if (at.z > lid_m - own_m) {
        return;
    }
    const bool ends = rain_over_floor_m(rain, i) < RAIN_FADES_M - own_m;
    const bool is_side = f->row_per_y_m == 0;
    for (int32_t z = 0; z <= boxes.z1; z++) {
        for (int32_t y = boxes.y0; y <= boxes.y1; y++) {
            for (int32_t x = boxes.x0; x <= boxes.x1; x++) {
                const Vec3 shift = { (float)x * RAIN_BOX_M, (float)y * RAIN_BOX_M,
                                     (float)z * (RAIN_HIGH_M - RAIN_FADES_M) };
                const bool is_hers = x == 0 && y == 0 && z == 0;
                const Streak streak = { vec3_add(at, shift), speed, rain->diameter_mm[i] };
                if (is_hers || !ends) {
                    draw_streak(&streak, f, g,
                                slab_look(f, streak.at, is_side ? VIEW_SIDE : VIEW_TOPDOWN));
                }
            }
        }
    }
}

static void draw_streak(const Streak *streak, const ViewFrame *f, Grid *g, SlabLook look) {
    const ScreenPos head = on_figure_grid(f, streak->at);
    if (look.slab == SLAB_OUT || !(head.col >= 0 && head.row >= 0 && head.col < (float)g->cols &&
                                   head.row < (float)g->rows)) {
        return;
    }
    const ScreenPos tail =
        on_figure_grid(f, vec3_sub(streak->at, vec3_scale(streak->speed, SHUTTER_S)));
    const float dcol = head.col - tail.col, drow = head.row - tail.row;
    const float cells = clampf(fmaxf(fabsf(dcol), fabsf(drow)), 1, STREAK_MOST);
    const char glyph = streak->d_mm < DOT_BELOW_MM ? '\'' : glyph_direction(dcol, drow);
    const float bright = brightness_of(streak->d_mm) * look.brightness;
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
