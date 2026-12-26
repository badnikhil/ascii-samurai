#include "hero_hat.h"

#include "clock.h"
#include "hash.h"
#include "hero_mesh.h"
#include "hero_shape.h"
#include "rotation.h"

#define HAT_COLS 72
#define TOP_ROWS 15
#define HAT_ROWS (TOP_ROWS + 7) /* and back up inside it */
#define THICK_M 0.005f
#define FRAY_COLS 180
#define CORD_COLS 6
#define CORD_ROWS 8
#define WORN_LOW_RAD 0.10f /* tilted to the front on her head */
/* about its cord, after a blow: taste */
#define TREMBLE_RAD 0.055f
#define TREMBLE_HZ 6.5f
#define TREMBLE_S 0.30f

static void cut_plait(void);
static void cut_fray(void);
static void cut_cord(float out);

void hero_hat_cut(void) {
    cut_plait();
    cut_fray();
    cut_cord(1);
    cut_cord(-1);
}

/* a cone with a round top, its flanks a little hollow */
float hero_hat_down_m(float out_m) {
    const float t = clampf(out_m / HAT_RADIUS_M, 0, 1.1f);
    return HAT_DEEP_M * (0.90f * t + 0.10f * t * t - 0.055f * shape_bell(t, 0.13f) + 0.055f);
}

/* no plait is quite round */
static float rim_m(int32_t col) {
    const float turn = TAU_F * (float)col / HAT_COLS;
    return 0.0022f * sinf(5 * turn + 1) + 0.0016f * sinf(11 * turn) +
           0.0014f * (hash_unit(col % HAT_COLS, 3, 0x4a7u) - 0.5f);
}

static void cut_plait(void) {
    Vec3 points[HAT_COLS * HAT_ROWS];
    Vec2 places[(HAT_COLS + 1) * HAT_ROWS];
    for (int32_t i = 0; i < (HAT_COLS + 1) * HAT_ROWS; i++) {
        const int32_t col = i % (HAT_COLS + 1), row = i / (HAT_COLS + 1);
        const bool is_top = row < TOP_ROWS;
        const float share = is_top ? (float)row / (TOP_ROWS - 1)
                                   : 1 - (float)(row - TOP_ROWS) / (HAT_ROWS - TOP_ROWS - 1);
        const float out_m = fmaxf(share * HAT_RADIUS_M, 0.0008f) + share * share * rim_m(col);
        places[i] = (Vec2){ (float)col / HAT_COLS, is_top ? share : 2 - share };
        if (col < HAT_COLS) {
            const float turn = TAU_F * (float)col / HAT_COLS;
            const float up_m = HAT_APEX_M - hero_hat_down_m(out_m) - (is_top ? 0 : THICK_M);
            points[col + row * HAT_COLS] = (Vec3){ out_m * cosf(turn), out_m * sinf(turn), up_m };
        }
    }
    form_cut(&(FormCut){ HAT_COLS, HAT_ROWS, true, STUFF_HAT }, points);
    form_set_places(places);
}

/* ends of strips that have come loose along the rim */
static void cut_fray(void) {
    Vec3 points[FRAY_COLS * 2];
    for (int32_t i = 0; i < FRAY_COLS * 2; i++) {
        const int32_t col = i % FRAY_COLS;
        const float any = hash_unit(col, 1, 0x4a7u), turn = TAU_F * (float)col / FRAY_COLS;
        const float sticks_m = any < 0.72f ? 0.0006f : 0.0065f * (any - 0.70f) / 0.30f;
        const float out_m = HAT_RADIUS_M - 0.004f + (i < FRAY_COLS ? 0 : 0.004f + sticks_m);
        const float aside =
            turn + 0.03f * (hash_unit(col, 2, 0x4a7u) - 0.5f) * (i < FRAY_COLS ? 0 : 1);
        points[i] = (Vec3){ out_m * cosf(aside), out_m * sinf(aside),
                            HAT_APEX_M - hero_hat_down_m(HAT_RADIUS_M) - 0.5f * THICK_M -
                                (i < FRAY_COLS ? 0 : 0.6f * sticks_m) };
    }
    form_cut(&(FormCut){ FRAY_COLS, 2, true, STUFF_HAT }, points);
    Vec2 places[(FRAY_COLS + 1) * 2];
    for (int32_t i = 0; i < (FRAY_COLS + 1) * 2; i++) { /* it goes on where the plait ends */
        places[i] = (Vec2){ (float)(i % (FRAY_COLS + 1)) / FRAY_COLS, i > FRAY_COLS ? 1 : 0.97f };
    }
    form_set_places(places);
}

/* from inside the hat past her ear into the scarf */
static void cut_cord(float out) {
    const Vec3 way[4] = { { 0.004f, 0.088f * out, 0.095f },
                          { 0.012f, 0.0835f * out, 0.040f },
                          { 0.024f, 0.0800f * out, -0.010f },
                          { 0.036f, 0.0720f * out, -0.060f } };
    MeshRing rings[CORD_ROWS];
    Vec3 points[CORD_ROWS * CORD_COLS];
    for (int32_t row = 0; row < CORD_ROWS; row++) {
        const float t = (float)row / (CORD_ROWS - 1);
        const Vec3 along = vec3_sub(shape_way(way, 4, fminf(t + 0.05f, 1)),
                                    shape_way(way, 4, fmaxf(t - 0.05f, 0)));
        rings[row] =
            shape_ring(shape_way(way, 4, t), along, (Vec3){ 1, 0, 0 }, (Vec2){ 0.0036f, 0.0036f });
    }
    mesh_net_round(rings, CORD_ROWS, CORD_COLS, points);
    form_cut(&(FormCut){ CORD_COLS, CORD_ROWS, true, STUFF_SASH }, points);
}

FormFrame hero_hat_frame(const FormFrame *skull, const HeroSit *sit, float back_s) {
    Vec3 turn = vec3_scale(skull->axes.left, WORN_LOW_RAD);
    const float t = sit && sit->sits && sit->held_s >= 0 ? sit->held_s - back_s - 0.012f : -1;
    if (t > 0) { /* its near side is thrown up first */
        const Vec3 axis = vec3_cross(sit->to_thrower, (Vec3){ 0, 0, 1 });
        const float rocks = TREMBLE_RAD * expf(-t / TREMBLE_S) * sinf(TAU_F * TREMBLE_HZ * t);
        turn = vec3_add(turn, vec3_scale(axis, rocks));
    }
    const FormFrame worn = { skull->at,
                             body_axes_from(rotation_apply(turn, skull->axes.left),
                                            rotation_apply(turn, skull->axes.up)),
                             skull->stand };
    if (!sit || fmaxf(sit->hat_off, sit->hat_off_prev) <= 0) {
        return worn;
    }
    const float now = 1 - clampf(back_s / SIM_DT_S, 0, 1);
    const float level = shape_smooth(0.1f, 0.9f, lerpf(sit->hat_off_prev, sit->hat_off, now));
    return (FormFrame){ vec3_lerp(sit->hat_prev, sit->hat, now),
                        body_axes_from(worn.axes.left,
                                       vec3_lerp(worn.axes.up, (Vec3){ 0, 0, 1 }, level)),
                        skull->stand };
}

void hero_hat_put(FormFitting *fit, const FormFrame *hat, bool is_worn) {
    for (int32_t i = 0; i < 4; i++) { /* plait, frayed rim, cord on both sides */
        if (is_worn) {
            form_put(fit, hat);
        } else {
            form_put_nothing(fit, hat->at);
        }
    }
}
