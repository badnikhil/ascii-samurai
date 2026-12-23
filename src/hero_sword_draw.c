#include "hero_sword_draw.h"

#include <math.h>

#include "glyphs.h"
#include "hero_draw.h"

#define SHEATH_M 0.73f
#define SHEATH_RADIUS_M 0.017f
#define HILT_RADIUS_M 0.016f
#define GUARD_RADIUS_M 0.038f
#define GUARD_HALF_M 0.004f
#define BLADE_RADIUS_M 0.010f
#define CURVE_M 0.019f /* how far the middle of the blade lies off the line from guard to tip */
#define BLADE_PIECES 4
/* the blade lies in the sheath when it points along it, to 11 degrees, and is in its line */
#define IN_SHEATH_COS 0.98f
#define IN_SHEATH_OFF_M 0.05f

/* The arc is bright for a tip this fast and nothing below; it fades within TRAIL_STEPS steps. */
#define TRAIL_FROM_MPS 10.0f
#define TRAIL_FULL_MPS 17.0f
#define TRAIL_STEPS 8.0f
#define TRAIL_ROOT 0.42f /* the part of the blade nearer to the guard leaves none */
#define TRAIL_SPACING_CELLS 0.7f
/* glyph_density gives '~' from here on; all before it are empty at 2 x 4 pixels, and an empty glyph
 * still wipes out the grass behind it */
#define TRAIL_FAINTEST 0.54f
#define TRAIL_COVERS 0.9f /* a fainter glyph would be a dark hole in her or in the blade */

static const Rgb TRAIL_COLOUR = { 226, 240, 255 };

typedef struct { /* the blade at a moment, and how much of an arc it leaves there */
    Vec3 root, tip;
    float strength;
} TrailEdge;

static float steel_out_m(const SwordHold *hold, const Sheath *sheath);
static Vec3 on_blade(const SwordHold *hold, float along_m);
static TrailEdge trail_edge(const HeroSword *sword, int32_t back, float age);
static TrailEdge between(const TrailEdge e[4], float t);
static Vec3 curve_through(Vec3 a, Vec3 b, Vec3 c, Vec3 d, float t);
static bool is_solid(const Grid *grid, CellPos at);
static void draw_edge(const ViewFrame *hers, Grid *grid, const TrailEdge *edge);

int32_t hero_sword_rods(const HeroSword *sword, float alpha, SwordRod out_rods[SWORD_RODS]) {
    const SwordHold hold = hero_sword_at(sword, alpha);
    const Sheath sheath = hero_sheath_at(sword, alpha);
    const Vec3 to_tip = hold.axes.fwd;
    const Vec3 pommel = vec3_sub(hold.base, vec3_scale(to_tip, HILT_M));
    const Vec3 guard = vec3_scale(to_tip, GUARD_HALF_M);
    int32_t count = 0;
    out_rods[count++] =
        (SwordRod){ sheath.mouth, vec3_add(sheath.mouth, vec3_scale(sheath.to_tip, SHEATH_M)),
                    SHEATH_RADIUS_M, STUFF_SHEATH };
    out_rods[count++] = (SwordRod){ pommel, hold.base, HILT_RADIUS_M, STUFF_HILT };
    out_rods[count++] = (SwordRod){ vec3_sub(hold.base, guard), vec3_add(hold.base, guard),
                                    GUARD_RADIUS_M, STUFF_GUARD };
    const float out_m = steel_out_m(&hold, &sheath);
    if (out_m < 0.02f) {
        return count;
    }
    for (int32_t i = 0; i < BLADE_PIECES; i++) {
        const float a = (float)i / BLADE_PIECES * out_m, b = (float)(i + 1) / BLADE_PIECES * out_m;
        out_rods[count++] =
            (SwordRod){ on_blade(&hold, a), on_blade(&hold, b), BLADE_RADIUS_M, STUFF_BLADE };
    }
    return count;
}

/* where the blade is decides, not what she is doing: on its way to the sheath it is still whole */
static float steel_out_m(const SwordHold *hold, const Sheath *sheath) {
    const Vec3 to_mouth = vec3_sub(sheath->mouth, hold->base);
    const float along_m = vec3_dot(to_mouth, sheath->to_tip);
    const float off_m = vec3_len(vec3_sub(to_mouth, vec3_scale(sheath->to_tip, along_m)));
    const bool inside =
        off_m < IN_SHEATH_OFF_M && vec3_dot(hold->axes.fwd, sheath->to_tip) > IN_SHEATH_COS;
    return inside ? clampf(along_m, 0, BLADE_M) : BLADE_M;
}

/* the edge is on the outside of a katana's curve */
static Vec3 on_blade(const SwordHold *hold, float along_m) {
    const float share = along_m / BLADE_M;
    const Vec3 straight = vec3_add(hold->base, vec3_scale(hold->axes.fwd, along_m));
    return vec3_add(straight, vec3_scale(hold->axes.up, CURVE_M * 4 * share * (1 - share)));
}

void sword_trail_draw(const HeroSword *sword, const ViewFrame *hers, Grid *grid) {
    TrailEdge edge[SWORD_TRAIL_STEPS + 1];
    /* The first is where the blade will be after this step and only bends the curve; the second is
     * where it is drawn now. */
    edge[0] = trail_edge(sword, 0, 0);
    edge[1] = trail_edge(sword, 0, 0);
    const SwordHold hold = hero_sword_at(sword, hers->alpha);
    edge[1].root = on_blade(&hold, TRAIL_ROOT * BLADE_M);
    edge[1].tip = on_blade(&hold, BLADE_M);
    for (int32_t i = 1; i < SWORD_TRAIL_STEPS; i++) {
        edge[i + 1] = trail_edge(sword, i, (float)i - 1 + hers->alpha);
    }
    const float cells_per_m = hers->cpm * HERO_SCALE;
    for (int32_t i = 1; i + 2 <= SWORD_TRAIL_STEPS; i++) {
        if (edge[i].strength <= 0 && edge[i + 1].strength <= 0) {
            continue;
        }
        const float cells = vec3_len(vec3_sub(edge[i].tip, edge[i + 1].tip)) * cells_per_m;
        const int32_t steps = 1 + (int32_t)(cells / TRAIL_SPACING_CELLS);
        for (int32_t k = 0; k < steps; k++) {
            const TrailEdge at = between(&edge[i - 1], (float)k / (float)steps);
            draw_edge(hers, grid, &at);
        }
    }
}

/* the blade as it was `back` steps before the newest, seen `age` steps after */
static TrailEdge trail_edge(const HeroSword *sword, int32_t back, float age) {
    const int32_t at = (sword->trail_head - back + SWORD_TRAIL_STEPS) % SWORD_TRAIL_STEPS;
    const float left = clampf(1 - age / TRAIL_STEPS, 0, 1);
    const float fast =
        clampf((sword->trail_mps[at] - TRAIL_FROM_MPS) / (TRAIL_FULL_MPS - TRAIL_FROM_MPS), 0, 1);
    return (TrailEdge){ vec3_lerp(sword->trail[at][0], sword->trail[at][1], TRAIL_ROOT),
                        sword->trail[at][1], fast * left };
}

/* t of the way from the second to the third of four */
static TrailEdge between(const TrailEdge e[4], float t) {
    return (TrailEdge){ curve_through(e[0].root, e[1].root, e[2].root, e[3].root, t),
                        curve_through(e[0].tip, e[1].tip, e[2].tip, e[3].tip, t),
                        lerpf(e[1].strength, e[2].strength, t) };
}

/* Catmull and Rom's curve: at 20 m/s the tip is 16 cells further on after each step, and a straight
 * line between would give the arc corners */
static Vec3 curve_through(Vec3 a, Vec3 b, Vec3 c, Vec3 d, float t) {
    const Vec3 v1 = vec3_scale(vec3_sub(c, a), 0.5f), v2 = vec3_scale(vec3_sub(d, b), 0.5f);
    const float t2 = t * t, t3 = t2 * t;
    return vec3_add(vec3_add(vec3_scale(b, 2 * t3 - 3 * t2 + 1), vec3_scale(v1, t3 - 2 * t2 + t)),
                    vec3_add(vec3_scale(c, 3 * t2 - 2 * t3), vec3_scale(v2, t3 - t2)));
}

static bool is_solid(const Grid *grid, CellPos at) {
    return grid_contains(grid, at) && (grid->flags[at.col + at.row * grid->cols] & CELL_SOLID);
}

/* brightest at the tip */
static void draw_edge(const ViewFrame *hers, Grid *grid, const TrailEdge *edge) {
    const float length_m = vec3_len(vec3_sub(edge->tip, edge->root));
    const int32_t steps = 1 + (int32_t)(length_m * hers->cpm * HERO_SCALE / TRAIL_SPACING_CELLS);
    const float depth_share = hers->row_per_y_m == 0 ? HERO_SIDE_DEPTH_SHARE : 1;
    for (int32_t i = 0; i <= steps; i++) {
        const float out = (float)i / (float)steps;
        const float light = edge->strength * out * out;
        if (light < TRAIL_FAINTEST) {
            continue;
        }
        const ScreenPos at = view_project(hers, vec3_lerp(edge->root, edge->tip, out));
        const CellPos cell = { floor_to_i32(at.col * HERO_SCALE),
                               floor_to_i32(at.row * HERO_SCALE) };
        if (light < TRAIL_COVERS && is_solid(grid, cell)) {
            continue;
        }
        const float depth_m = hers->focus.y + (at.depth_m - hers->focus.y) * depth_share;
        grid_put_depth(
            grid, cell, depth_m,
            cell_of(glyph_density(light), rgb_scaled(TRAIL_COLOUR, 0.4f + 0.6f * light)));
    }
}
