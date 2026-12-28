#include "horse_tack.h"

#define BIT_AT 0.79f /* along the head: the corner of its mouth */
#define BIT_ROUND 0.62f
#define BIT_RING 0.017f

static const float BLANKET[][3] = {
    { 0.00f, 0.170f, 0.217f }, { 0.50f, 0.181f, 0.233f }, { 1.00f, 0.177f, 0.240f },
};
static const float ARCH[][3] = {
    { 0.00f, 0.036f, 0.011f }, { 0.50f, 0.027f, 0.013f }, { 1.00f, 0.036f, 0.011f },
};
static const float SEAT[][3] = {
    { 0.00f, 0.085f, 0.014f }, { 0.50f, 0.105f, 0.014f }, { 1.00f, 0.100f, 0.014f },
};
static const float LEATHER[][3] = { { 0.00f, 0.0062f, 0.0030f }, { 1.00f, 0.0062f, 0.0030f } };
static const float RING[][3] = { { 0.00f, 0.0040f, 0.0040f }, { 1.00f, 0.0040f, 0.0040f } };
static const float STRAP[][3] = { { 0.00f, 0.0065f, 0.0065f }, { 1.00f, 0.0065f, 0.0065f } };
static const float STIRRUP[][3] = {
    { 0.00f, 0.022f, 0.010f }, { 0.35f, 0.040f, 0.014f }, { 1.00f, 0.046f, 0.011f },
};

static void add_strap(HorseShaping *to, const Vec3 *points, int32_t count, Vec3 flat) {
    Pipe strap = { .count = count,
                   .side = flat,
                   .upper = to->pose.brow,
                   .long_m = 0.2f * H,
                   PIPE_SIZES(LEATHER),
                   .size_m = H,
                   .cols = 6,
                   .rows = 12,
                   .stuff = HORSE_ROPE };
    for (int32_t i = 0; i < count; i++) {
        strap.points[i] = points[i];
    }
    pipe_add(&to->sink, &strap);
}

/* Straps that lie on its skin: one over its brow, one round its nose, one down each cheek to the ring of the
 * bit, where the rein is tied. */
void horse_tack_bridle(HorseShaping *to, const Pipe *head) {
#define SKIN(along, round, side) pipe_skin(head, along, round, side, 0.004f * H)
    const Vec3 nose = vec3_norm(vec3_sub(head->points[PIPE_POINTS - 1], head->points[0]));
    const Vec3 brow[] = { SKIN(0.13f, 0.43f, 1), SKIN(0.175f, 0.28f, 1), SKIN(0.185f, 0, 1), SKIN(0.175f, 0.28f, -1),
                          SKIN(0.13f, 0.43f, -1) };
    add_strap(to, brow, 5, nose);
    const Vec3 band[] = { SKIN(0.63f, 0.86f, 1), SKIN(0.60f, 0.45f, 1), SKIN(0.59f, 0, 1), SKIN(0.60f, 0.45f, -1),
                          SKIN(0.63f, 0.86f, -1) };
    add_strap(to, band, 5, nose);
    for (int32_t i = 0; i < 2; i++) {
        const float side = i == 0 ? 1.0f : -1.0f;
        const Vec3 mouth = pipe_skin(head, BIT_AT, BIT_ROUND, side, 0.007f * H);
        const Vec3 cheek[] = { SKIN(0.05f, 0.35f, side), SKIN(0.20f, 0.50f, side), SKIN(0.42f, 0.52f, side),
                               SKIN(0.62f, 0.55f, side), mouth };
        add_strap(to, cheek, 5, vec3_scale(head->upper, side));
        Pipe ring = { .count = PIPE_POINTS,
                      .side = head->side,
                      .upper = head->upper,
                      .long_m = 0.12f * H,
                      PIPE_SIZES(RING),
                      .size_m = H,
                      .cols = 6,
                      .rows = 17,
                      .stuff = HORSE_LACQUER };
        for (int32_t k = 0; k < PIPE_POINTS; k++) {
            const float turn = TAU_F * (float)k / (PIPE_POINTS - 1);
            ring.points[k] = vec3_add(mouth, vec3_add(vec3_scale(nose, BIT_RING * H * cosf(turn)),
                                                      vec3_scale(head->upper, BIT_RING * H * sinf(turn))));
        }
        pipe_add(&to->sink, &ring);
        to->bit[i] = vec3_sub(mouth, vec3_scale(nose, BIT_RING * H));
    }
#undef SKIN
}

/* An arch of wood before her and one behind her, a leather seat between them, and under it a cloth
 * over its back; a stirrup at each side. */
void horse_tack_saddle(HorseShaping *to) {
    const HorsePose *pose = &to->pose;
#define ON(a, b, c) horse_on_trunk(pose, (Vec3){ a, b, c })
    pipe_add(&to->sink, &(Pipe){ .points = { ON(-0.15f, 0, 0.752f), ON(0.03f, 0, 0.750f), ON(0.20f, 0, 0.744f) },
                                 .count = 3,
                                 .side = pose->trunk.left,
                                 .upper = pose->trunk.up,
                                 .long_m = 0.35f * H,
                                 PIPE_SIZES(BLANKET),
                                 .size_m = H,
                                 .cols = 26,
                                 .rows = 9,
                                 .wider = 0.4f * BREATH_WIDER * to->flanks,
                                 .stuff = HORSE_BLANKET });
    for (int32_t i = 0; i < 2; i++) {
        const float a = i == 0 ? 0.185f : -0.085f, top = i == 0 ? 1.070f : 1.055f;
        pipe_add(&to->sink,
                 &(Pipe){ .points = { ON(a, 0.155f, 0.895f), ON(a, 0.110f, 1.005f), ON(a, 0, top),
                                      ON(a, -0.110f, 1.005f), ON(a, -0.155f, 0.895f) },
                          .count = 5,
                          .side = pose->trunk.up,
                          .upper = pose->trunk.fwd,
                          .long_m = 0.45f * H,
                          PIPE_SIZES(ARCH),
                          .size_m = H,
                          .cols = 8,
                          .rows = 17,
                          .stuff = HORSE_LACQUER });
    }
    pipe_add(&to->sink, &(Pipe){ .points = { ON(-0.085f, 0, 1.020f), ON(0.05f, 0, 0.992f), ON(0.185f, 0, 1.030f) },
                                 .count = 3,
                                 .side = pose->trunk.left,
                                 .upper = pose->trunk.up,
                                 .long_m = 0.27f * H,
                                 PIPE_SIZES(SEAT),
                                 .size_m = H,
                                 .cols = 10,
                                 .rows = 7,
                                 .stuff = HORSE_LACQUER });
    for (int32_t i = 0; i < 2; i++) {
        const float side = i == 0 ? 1.0f : -1.0f;
        const Vec3 foot = horse_stirrup(pose, i == 0);
        const Vec3 top = vec3_add(foot, vec3_scale(pose->trunk.up, 0.115f * H));
        pipe_add(&to->sink, &(Pipe){ .points = { ON(0.10f, side * 0.150f, 0.95f), ON(0.10f, side * 0.200f, 0.78f), top },
                                     .count = 3,
                                     .side = pose->trunk.fwd,
                                     .upper = pose->trunk.left,
                                     .long_m = 0.35f * H,
                                     PIPE_SIZES(STRAP),
                                     .size_m = 1.6f * H,
                                     .cols = 6,
                                     .rows = 8,
                                     .stuff = HORSE_ROPE });
        /* a Japanese stirrup: no ring but a tray that the whole foot stands in, open behind */
        const Vec3 toe = vec3_add(foot, vec3_scale(pose->trunk.fwd, 0.075f * H));
        const Vec3 heel = vec3_sub(foot, vec3_scale(pose->trunk.fwd, 0.085f * H));
        pipe_add(&to->sink, &(Pipe){ .points = { top, vec3_add(toe, vec3_scale(pose->trunk.up, 0.045f * H)),
                                                 toe, foot, heel },
                                     .count = 5,
                                     .side = pose->trunk.left,
                                     .upper = pose->trunk.fwd,
                                     .long_m = 0.3f * H,
                                     PIPE_SIZES(STIRRUP),
                                     .size_m = H,
                                     .cols = 8,
                                     .rows = 14,
                                     .stuff = HORSE_LACQUER });
    }
#undef ON
}

/* from the bit to her hands, or over the saddle; and a breast strap */
void horse_tack_reins(HorseShaping *to) {
    const HorsePose *pose = &to->pose;
    for (int32_t i = 0; i < 2; i++) {
        const float out = i == 0 ? 1.0f : -1.0f;
        const Vec3 mouth = to->bit[i];
        const Vec3 beside = horse_on_trunk(pose, (Vec3){ 0.42f, out * 0.145f, 0.99f });
        Vec3 middle = vec3_lerp(vec3_lerp(mouth, to->reins[i], 0.5f), beside, 0.45f);
        middle.z -= 0.02f * H; /* it sags a little */
        pipe_add(&to->sink, &(Pipe){ .points = { mouth, middle, to->reins[i] },
                                     .count = 3,
                                     .side = pose->trunk.left,
                                     .upper = pose->trunk.up,
                                     .long_m = 0.8f * H,
                                     PIPE_SIZES(STRAP),
                                     .size_m = H,
                                     .cols = 6,
                                     .rows = 14,
                                     .stuff = HORSE_ROPE });
    }
    pipe_add(&to->sink,
             &(Pipe){ .points = { horse_on_trunk(pose, (Vec3){ 0.20f, 0.172f, 0.80f }),
                                  horse_on_trunk(pose, (Vec3){ 0.405f, 0.138f, 0.735f }),
                                  horse_on_trunk(pose, (Vec3){ 0.545f, 0, 0.715f }),
                                  horse_on_trunk(pose, (Vec3){ 0.405f, -0.138f, 0.735f }),
                                  horse_on_trunk(pose, (Vec3){ 0.20f, -0.172f, 0.80f }) },
                      .count = 5,
                      .side = pose->trunk.up,
                      .upper = pose->trunk.fwd,
                      .long_m = 0.7f * H,
                      PIPE_SIZES(STRAP),
                      .size_m = 1.8f * H,
                      .cols = 6,
                      .rows = 16,
                      .stuff = HORSE_ROPE });
}
