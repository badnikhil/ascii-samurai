/* what the villagers carry and wear against the weather, as the 3D view draws it */
#include "hero_body.h"
#include "hero_shape.h"
#include "villager_load.h"
#include "villager_parts.h"
#include "villager_people.h"
#include "villager_pole.h"

static Vec3 in_basket(const Figure *f, float up_m, float over);
static void add_hanging(Figure *f, Vec3 end, Vec3 knot);

/* a cone of straw, wide enough to keep the rain off his shoulders */
void figure_add_hat(Figure *f) {
    static const float CONE[][2] = { { 0.205f, 0.008f }, { 0.190f, 0.045f }, { 0.130f, 0.150f },
                                     { 0.066f, 0.245f }, { 0.052f, 0.250f }, { 0.070f, 0.140f } };
    Hoop hoops[SHAPE_COUNT(CONE)];
    for (int32_t i = 0; i < SHAPE_COUNT(CONE); i++) {
        hoops[i] = (Hoop){ figure_from_head(f, (Vec3){ -0.010f, 0, CONE[i][0] }),
                           { CONE[i][1], CONE[i][1] },
                           TAU_F * fmaxf(CONE[i][1], 0.04f) };
    }
    const Vec3 side = vec3_scale(f->pose.axes[TURNS_WITH_HEAD].left, -1);
    figure_add_pipe(f, &(Pipe){ SHAPE_COUNT(CONE), COLS_MAX, FOLK_STRAW, 0.46f, side, 0 }, hoops);
}

/* The basket on her back, with what she has picked so far, and its two straps. Empty, it is swung
 * over the head against the rain. */
void figure_add_pack(Figure *f) {
    const VillagerDay *day = &f->v->day;
    const Vec3 side = vec3_scale(f->pose.axes[TURNS_WITH_CHEST].left, -1);
    const float over = day->cover * day->cover * (3 - 2 * day->cover), on_back = 1 - over;
    const float fill = day->stage == DAY_NONE
                           ? 1
                           : fminf((float)day->round / VILLAGER_BASKET_FILLS, 1) * on_back;
    static const float WICKER[][2] = { /* metres up from the neck, radius */
                                       { 0.045f, 0.182f },
                                       { 0.030f, 0.192f },
                                       { -0.15f, 0.176f },
                                       { -0.36f, 0.142f },
                                       { -0.38f, 0.060f }
    };
    static const float HEAP[][2] = {
        { 0.150f, 0.003f }, { 0.125f, 0.095f }, { 0.080f, 0.150f }, { 0.030f, 0.172f }
    };
    const float sunk_m = lerpf(-0.33f, 0, fill), broad = lerpf(0.55f, 1, fill);
    Hoop hoops[5];
    for (int32_t i = 0; i < 5; i++) {
        hoops[i] = (Hoop){ in_basket(f, WICKER[i][0], over),
                           { WICKER[i][1], 0.86f * WICKER[i][1] },
                           1.06f };
    }
    figure_add_pipe(f, &(Pipe){ 5, COLS_MAX, FOLK_WICKER, 0.50f, side, 0 }, hoops);
    for (int32_t i = 0; i < 4; i++) {
        hoops[i] = (Hoop){ in_basket(f, HEAP[i][0] + sunk_m, over),
                           { HEAP[i][1] * broad, 0.86f * HEAP[i][1] * broad },
                           0.80f };
    }
    figure_add_pipe(f, &(Pipe){ 4, 12, FOLK_LEAVES, 0.24f, side, 0 }, hoops);
    for (int32_t i = 0; i < SIDE_COUNT; i++) {
        const float out = 0.105f * side_sign(i), thick = 0.018f * on_back + 0.001f;
        static const Vec3 STRAP[4] = { /* forward, times out, up */
                                       { -0.120f, 1, 0.000f },
                                       { -0.020f, 1, 0.032f },
                                       { 0.095f, 1, -0.050f },
                                       { 0.105f, 1.3f, -0.180f }
        };
        Hoop strap[4];
        for (int32_t k = 0; k < 4; k++) {
            const Vec3 at = { STRAP[k].x * on_back, STRAP[k].y * out, STRAP[k].z };
            strap[k] = (Hoop){ figure_on_chest(f, at), { thick, 0.55f * thick }, 0.06f };
        }
        figure_add_pipe(f, &(Pipe){ 4, 6, FOLK_WOOD, 0.40f, side, 0 }, strap);
    }
}

/* the middle of the basket so far above the neck, when it hangs; or upside down over the head */
static Vec3 in_basket(const Figure *f, float up_m, float over) {
    const Vec3 hangs = figure_on_chest(f, (Vec3){ -0.285f, 0, up_m });
    const Vec3 hat = figure_from_head(f, (Vec3){ -0.02f, 0, 0.03f + 0.85f * (0.045f - up_m) });
    Vec3 at = vec3_lerp(hangs, hat, over);
    at.z += 0.22f * sinf(PI_F * over);
    return at;
}

/* A cape of straw from the neck to the thighs. It lies over the shoulders and stands off below. */
void figure_add_cape(Figure *f) {
    static const float STRAW[][3] = { /* up from the neck, half its breadth and depth */
                                      { 0.020f, 0.080f, 0.075f },  { -0.045f, 0.200f, 0.125f },
                                      { -0.150f, 0.262f, 0.180f }, { -0.330f, 0.290f, 0.215f },
                                      { -0.520f, 0.315f, 0.245f }, { -0.660f, 0.325f, 0.255f },
                                      { -0.655f, 0.250f, 0.190f } };
    const float wide = VILLAGER_PEOPLE[f->v->kind].girth * f->size;
    Hoop hoops[SHAPE_COUNT(STRAW)];
    for (int32_t i = 0; i < SHAPE_COUNT(STRAW); i++) {
        hoops[i] = (Hoop){ figure_on_chest(f, (Vec3){ -0.02f, 0, STRAW[i][0] }),
                           { STRAW[i][1] * wide, STRAW[i][2] * wide },
                           1.50f };
    }
    const Vec3 side = vec3_scale(f->pose.axes[TURNS_WITH_CHEST].left, -1);
    figure_add_pipe(f, &(Pipe){ SHAPE_COUNT(STRAW), COLS_MAX, FOLK_CAPE, 0.80f, side, 0 }, hoops);
}

/* a stick with a bundle of bamboo twigs */
void figure_add_broom(Figure *f, float alpha) {
    const VillagerLoad *load = &f->v->load;
    const Vec3 top = vec3_lerp(load->prev_grip, load->grip, alpha);
    const Vec3 low = vec3_lerp(load->prev_foot, load->foot, alpha);
    static const float TWIGS[][2] = { /* share of the stick from below, radius */
                                      { 0.36f, 0.020f }, { 0.31f, 0.034f }, { 0.20f, 0.052f },
                                      { 0.06f, 0.088f }, { 0.00f, 0.105f }, { -0.005f, 0.030f } };
    figure_add_rod(f, top, vec3_lerp(low, top, 0.3f), (Vec2){ 0.015f, 0.015f }, FOLK_WOOD);
    Hoop hoops[SHAPE_COUNT(TWIGS)];
    for (int32_t i = 0; i < SHAPE_COUNT(TWIGS); i++) {
        hoops[i] = (Hoop){ vec3_lerp(low, top, TWIGS[i][0]),
                           { TWIGS[i][1], 0.55f * TWIGS[i][1] },
                           0.40f };
    }
    figure_add_pipe(f, &(Pipe){ SHAPE_COUNT(TWIGS), 10, FOLK_WICKER, 0.50f, f->left, 0 }, hoops);
}

void figure_add_pole(Figure *f, float alpha) {
    enum { ROWS = 5 };
    const VillagerLoad *load = &f->v->load;
    const Vec3 front = vec3_lerp(load->prev_grip, load->grip, alpha);
    const Vec3 back = vec3_lerp(load->prev_foot, load->foot, alpha);
    const float sag_m = lerpf(load->prev_sag_m, load->sag_m, alpha);
    Hoop hoops[ROWS];
    for (int32_t i = 0; i < ROWS; i++) {
        const float t = (float)i / (ROWS - 1), off = 2 * t - 1;
        const float thick_m = lerpf(0.024f, 0.015f, fabsf(off));
        hoops[i] = (Hoop){ vec3_lerp(front, back, t), { thick_m, thick_m }, 0.14f };
        hoops[i].middle.z += sag_m * (1 - off * off); /* it bends under the load */
    }
    figure_add_pipe(f, &(Pipe){ ROWS, 8, FOLK_WOOD, VILLAGER_POLE_M, f->left, 0 }, hoops);
    add_hanging(f, front, vec3_lerp(load->prev_basket[0], load->basket[0], alpha));
    add_hanging(f, back, vec3_lerp(load->prev_basket[1], load->basket[1], alpha));
}

void figure_add_pail(Figure *f, float alpha) {
    const VillagerLoad *load = &f->v->load;
    add_hanging(f, vec3_lerp(load->prev_grip, load->grip, alpha),
                vec3_lerp(load->prev_basket[0], load->basket[0], alpha));
}

/* a pail of water on two ropes; it hangs in line with them */
static void add_hanging(Figure *f, Vec3 end, Vec3 knot) {
    static const float WICKER[][2] = { /* metres below the knot, radius */
                                       { 0.030f, 0.160f },
                                       { 0.034f, 0.175f },
                                       { 0.150f, 0.166f },
                                       { 0.250f, 0.154f },
                                       { 0.258f, 0.040f }
    };
    static const float HEAP[][2] = { { 0.062f, 0.003f }, { 0.063f, 0.110f }, { 0.066f, 0.158f } };
    const Vec3 down = vec3_norm(vec3_sub(knot, end));
    Hoop hoops[5];
    for (int32_t i = 0; i < 5; i++) {
        hoops[i] = (Hoop){ vec3_add(knot, vec3_scale(down, WICKER[i][0])),
                           { WICKER[i][1], WICKER[i][1] },
                           1.14f };
    }
    figure_add_pipe(f, &(Pipe){ 5, COLS_MAX, FOLK_WOOD, 0.36f, f->left, 0 }, hoops);
    const float fill = villager_pail_fill(f->v), low_m = 0.16f * (1 - fill);
    for (int32_t i = 0; i < 3; i++) {
        const float round_m = HEAP[i][1] * (fill > 0 ? lerpf(0.92f, 1, fill) : 0.01f);
        hoops[i] = (Hoop){ vec3_add(knot, vec3_scale(down, HEAP[i][0] + low_m)),
                           { round_m, round_m },
                           0.80f };
    }
    /* also the empty one has it, too small to see: look_scene.c keeps the net of a figure as long
     * as he carries the same */
    figure_add_pipe(f, &(Pipe){ 3, 12, FOLK_LEGGINGS, 0.20f, f->left, 0 }, hoops);
    for (int32_t i = 0; i < SIDE_COUNT; i++) {
        const Vec3 rim = vec3_add(vec3_add(knot, vec3_scale(down, 0.04f)),
                                  vec3_scale(f->left, 0.19f * side_sign(i)));
        figure_add_rod(f, end, rim, (Vec2){ 0.010f, 0.010f }, FOLK_WICKER);
    }
}
