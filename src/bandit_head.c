#include "bandit_parts.h"

#include <assert.h>

#include "hash.h"
#include "hero_shape.h"

#define HAIR_SALT 0x70f2u
#define NECK_COLS 24
#define FACE_ROWS 28
#define FACE_COLS 28
#define MASK_ROWS 18
#define BREAST_DEEP_M 0.050f
#define LOCKS 36
#define FRINGE 8  /* of them fall over his face */
#define BEARD 118 /* strands of the wild one */
#define TUFT 11   /* that stand out of the knot */

static void add_neck(BanditFigure *f);
static void add_face(BanditFigure *f);
static void carve_face(bool is_rough, Vec3 out[FACE_ROWS * FACE_COLS]);
static void add_carved(BanditFigure *f, const NetCut *cut, const Vec3 *carved);
static void add_strand(BanditFigure *f, const Vec3 way[5], float widest_m, float down_body);
static void add_long_hair(BanditFigure *f);
static void lock_before(const BanditFigure *f, float aside, float own, Vec3 way[5]);
static void lock_behind(const BanditFigure *f, float turn, Vec2 own, Vec3 way[5]);
static void add_beard(BanditFigure *f);
static void add_knot(BanditFigure *f);
static void add_hood(BanditFigure *f);
static void add_mask(BanditFigure *f);
static void carve_mask(Vec3 out[MASK_ROWS * FACE_COLS]);
static void add_egg(BanditFigure *f, Vec3 at, Vec3 half_m, BanditStuff stuff);

void bandit_head(BanditFigure *f) {
    add_neck(f);
    add_face(f);
    switch (f->man->kind) {
    case BANDIT_QUICK:
        add_hood(f);
        add_mask(f);
        break;
    case BANDIT_HEAVY: /* cropped: the paint has it. A loose knot and a wild beard */
        add_knot(f);
        add_beard(f);
        break;
    default:
        add_egg(f, (Vec3){ -0.018f, 0, 0.036f }, (Vec3){ 0.090f, 0.097f, 0.102f }, BANDIT_HAIR);
        add_long_hair(f);
        break;
    }
}

/* Short, and one skin with the breast that the collars leave bare: below the pit of the throat it
 * lies just over the shirt, its sides under the collars. Sinews and collarbones are in fold_m of
 * her_under.glsl. */
static void add_neck(BanditFigure *f) {
    /* up from the neck, half the width, and how deep the trunk is there (bandit_mesh.c) */
    static const float BREAST[][3] = { { -0.050f, 0.080f, 0.092f },
                                       { -0.078f, 0.078f, 0.102f },
                                       { -0.105f, 0.069f, 0.110f },
                                       { -0.150f, 0.050f, 0.114f },
                                       { -0.205f, 0.028f, 0.116f } };
    enum { THROAT = 4, ROWS = THROAT + SHAPE_COUNT(BREAST) };
    const bool is_heavy = f->man->kind == BANDIT_HEAVY;
    const float s = f->size, thick = (is_heavy ? 1.42f : 1.10f) * s, trunk = is_heavy ? 1.30f : 1;
    const BodyAxes *head = &f->pose.axes[TURNS_WITH_HEAD], *chest = &f->pose.axes[TURNS_WITH_CHEST];
    const Vec3 top = bandit_on_head(f, (Vec3){ -0.016f, 0, -0.030f });
    const Vec3 low = bandit_on_chest(f, (Vec3){ -0.004f, 0, -0.018f });
    MeshRing rings[ROWS];
    for (int32_t i = 0; i < ROWS; i++) {
        /* square to head or breast: rings that lean as the way does would fold over each other */
        const float t = (float)i / (THROAT - 1), wide_m = lerpf(0.052f, 0.064f, t * t) * thick;
        Vec3 at = vec3_lerp(top, low, t);
        Vec2 half_m = { wide_m, 0.056f * thick };
        if (i >= THROAT) {
            const float *row = BREAST[i - THROAT];
            at = bandit_on_chest(f, (Vec3){ row[2] * trunk + 0.004f - BREAST_DEEP_M, 0, row[0] });
            half_m = (Vec2){ row[1] * trunk * s, BREAST_DEEP_M * s };
        }
        const float turned = fminf(t, 1);
        const Vec3 left = vec3_norm(vec3_lerp(head->left, chest->left, turned));
        const Vec3 fwd = vec3_norm(vec3_lerp(head->fwd, chest->fwd, turned));
        rings[i] = (MeshRing){ at, vec3_scale(left, -half_m.x), vec3_scale(fwd, half_m.y) };
    }
    Vec3 points[ROWS * NECK_COLS];
    mesh_net_round(rings, ROWS, NECK_COLS, points);
    bandit_net(f, &(NetCut){ ROWS, NECK_COLS, BANDIT_SKIN, 0.30f, 0.38f, BANDIT_MARK_NECK },
               points);
}

/* A lean hard face: brows that stand over deep sockets, a nose, cheekbones, a jaw. Its front is at
 * place.x 0.25, its middle at place.y 0.5; the paint (bandit_face) lies by the same numbers. */
static void add_face(BanditFigure *f) {
    static Vec3 carved[2][FACE_ROWS * FACE_COLS];
    static bool is_carved[2];
    const bool is_rough = f->man->kind == BANDIT_HEAVY;
    if (!is_carved[is_rough]) {
        carve_face(is_rough, carved[is_rough]);
        is_carved[is_rough] = true;
    }
    add_carved(f,
               &(NetCut){ FACE_ROWS, FACE_COLS, BANDIT_FACE, 0.37f, 0.50f,
                          is_rough ? BANDIT_MARK_ROUGH : 0 },
               carved[is_rough]);
}

/* forward, left and up from the head */
static void carve_face(bool is_rough, Vec3 out[FACE_ROWS * FACE_COLS]) {
    for (int32_t row = 0; row < FACE_ROWS; row++) {
        const float turn = PI_F * (0.004f + 0.992f * (float)row / (FACE_ROWS - 1));
        /* a skull is rounder above than an egg */
        const bool above = turn < 0.5f * PI_F;
        const float up_m = (above ? 0.110f : 0.118f) * cosf(turn);
        const float wide = above ? powf(sinf(turn), 0.78f) : sinf(turn);
        const float jaw = shape_smooth(-0.02f, -0.10f, up_m) * (is_rough ? 0.02f : 0.14f);
        for (int32_t col = 0; col < FACE_COLS; col++) {
            const float round_ = TAU_F * (float)col / FACE_COLS, front = sinf(round_);
            const float right_m = 0.079f * cosf(round_) * wide * (1 + 0.10f * is_rough - jaw);
            const float ahead_m = 0.094f * front * powf(wide, 0.85f), off_m = fabsf(right_m);
            float out_m = 0;
            if (front > 0) {
                const float brow =
                    shape_bell(up_m - 0.022f, 0.010f) * shape_smooth(0.066f, 0.040f, off_m);
                const float socket =
                    shape_bell(up_m - 0.002f, 0.013f) * shape_bell(off_m - 0.031f, 0.018f);
                /* his nose was broken once: it bends to a side and has a hump */
                const float bent_m = is_rough ? 0.0065f * shape_bell(up_m + 0.012f, 0.014f) : 0;
                const float nose = shape_bell(right_m - bent_m, is_rough ? 0.0125f : 0.0095f) *
                                   shape_smooth(-0.046f, -0.034f, up_m) *
                                   shape_smooth(0.026f, -0.030f, up_m);
                const float cheek =
                    shape_bell(up_m + 0.026f, 0.016f) * shape_bell(off_m - 0.050f, 0.017f);
                const float hollow =
                    shape_bell(up_m + 0.062f, 0.020f) * shape_bell(off_m - 0.044f, 0.016f);
                const float lips = shape_bell(up_m + 0.062f, 0.010f) * shape_bell(off_m, 0.022f);
                const float chin = shape_bell(up_m + 0.096f, 0.014f) * shape_bell(off_m, 0.022f);
                out_m = (is_rough ? 0.010f : 0.006f) * brow -
                        (is_rough ? 0.017f : 0.013f) * socket + 0.024f * nose + 0.006f * cheek -
                        0.007f * hollow + 0.004f * lips + 0.010f * chin;
            }
            out[col + row * FACE_COLS] = (Vec3){ ahead_m + out_m, -right_m, up_m };
        }
    }
}

/* a net in the measures of the head, that goes with it */
static void add_carved(BanditFigure *f, const NetCut *cut, const Vec3 *carved) {
    Vec3 points[HOOPS_MAX * TAIL_COLS];
    assert(cut->rows * cut->cols <= HOOPS_MAX * TAIL_COLS);
    for (int32_t i = 0; i < cut->rows * cut->cols; i++) {
        points[i] = bandit_on_head(f, carved[i]);
    }
    bandit_net(f, cut, points);
}

/* Loose locks from the crown over face, shoulders and back. They lie on his body, whichever way
 * that lies. */
static void add_long_hair(BanditFigure *f) {
    const int32_t part = f->part;
    for (int32_t i = 0; i < LOCKS; i++) {
        const float own = hash_unit(i, 3, HAIR_SALT), other = hash_unit(i, 4, HAIR_SALT) - 0.5f;
        Vec3 way[5];
        if (i < FRINGE) {
            lock_before(f, ((float)i + 0.5f + other) / FRINGE * 1.3f - 0.3f, own, way);
        } else { /* round from beside one eye over the nape to beside the other */
            const float share = (float)(i - FRINGE) / (LOCKS - FRINGE - 1);
            lock_behind(f, lerpf(-2.3f, 2.3f, share) + 0.10f * other, (Vec2){ own, other }, way);
        }
        const float widest_m =
            i < FRINGE ? lerpf(0.0035f, 0.008f, own) : lerpf(0.009f, 0.018f, own);
        f->part = part; /* one head of hair */
        add_strand(f, way, widest_m, i < FRINGE ? 0 : 1);
    }
}

/* from the parting over brow and cheek; aside: -1 .. 1 */
static void lock_before(const BanditFigure *f, float aside, float own, Vec3 way[5]) {
    const float low_m = lerpf(-0.010f, -0.130f, own), out = 0.074f * aside;
    way[0] = bandit_on_head(f, (Vec3){ 0.010f, 0.3f * out, 0.134f });
    way[1] = bandit_on_head(f, (Vec3){ 0.082f - 0.030f * aside * aside, 0.7f * out, 0.088f });
    way[2] = bandit_on_head(f, (Vec3){ 0.108f - 0.040f * aside * aside, out, 0.040f });
    way[3] =
        bandit_on_head(f, (Vec3){ 0.112f - 0.044f * aside * aside, 1.12f * out, 0.5f * low_m });
    way[4] = bandit_on_head(f, (Vec3){ 0.104f - 0.044f * aside * aside, 1.02f * out, low_m });
    const Vec3 loose = bandit_swung(f, SWING_HAIR, 1, aside);
    way[3] = vec3_add(way[3], vec3_scale(loose, 0.15f));
    way[4] = vec3_add(way[4], vec3_scale(loose, 0.40f));
}

/* turn: 0 at the nape, above 0 to his left */
static void lock_behind(const BanditFigure *f, float turn, Vec2 own, Vec3 way[5]) {
    const float back = cosf(turn), left = sinf(turn);
    const float long_m = lerpf(0.14f, 0.40f, own.x) * (back > -0.2f ? 1 : 0.6f),
                wave_m = 0.034f * own.y;
    way[0] = bandit_on_head(f, (Vec3){ -0.020f - 0.020f * back, 0.020f * left, 0.134f });
    way[1] = bandit_on_head(f, (Vec3){ -0.020f - 0.098f * back, 0.090f * left, 0.050f });
    way[2] = bandit_on_head(f, (Vec3){ -0.022f - 0.104f * back + wave_m, 0.097f * left, -0.070f });
    way[3] = bandit_on_chest(f, (Vec3){ -0.020f - 0.116f * back - wave_m, (0.112f + wave_m) * left,
                                        -0.035f - 0.25f * long_m });
    way[4] = bandit_on_chest(
        f, (Vec3){ -0.030f - 0.126f * back + wave_m, (0.122f + 2 * wave_m) * left, -long_m });
    const Vec3 loose = bandit_swung(f, SWING_HAIR, -back, left);
    const float whole = long_m / 0.30f * (0.8f + 0.4f * (own.y + 0.5f));
    way[2] = vec3_add(way[2], vec3_scale(loose, 0.10f * whole));
    way[3] = vec3_add(way[3], vec3_scale(loose, 0.40f * whole));
    way[4] = vec3_add(way[4], vec3_scale(loose, whole));
}

/* a tight cloth over head and neck that leaves the eyes free, its knot and two ends at the nape */
static void add_hood(BanditFigure *f) {
    const int32_t part = f->part;
    add_egg(f, (Vec3){ -0.012f, 0, 0.054f }, (Vec3){ 0.093f, 0.100f, 0.086f }, BANDIT_CLOTH);
    f->part = part; /* one cloth */
    add_egg(f, (Vec3){ -0.030f, 0, -0.034f }, (Vec3){ 0.090f, 0.086f, 0.096f }, BANDIT_CLOTH);
    f->part = part;
    add_egg(f, (Vec3){ -0.122f, 0, 0.012f }, (Vec3){ 0.024f, 0.020f, 0.022f }, BANDIT_CLOTH);
    enum { ROWS = 9 };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float out = side_sign(side), long_m = side == SIDE_LEFT ? 0.27f : 0.20f;
        Vec3 way[4] = { bandit_on_head(f, (Vec3){ -0.118f, 0.006f * out, 0.012f }),
                        bandit_on_head(f, (Vec3){ -0.160f, 0.026f * out, -0.020f }),
                        bandit_on_chest(f, (Vec3){ -0.170f, 0.046f * out, 0.050f - 0.5f * long_m }),
                        bandit_on_chest(f, (Vec3){ -0.158f, 0.062f * out, 0.050f - long_m }) };
        const Vec3 loose = bandit_swung(f, SWING_HAIR, -1, 0.3f * out);
        way[2] = vec3_add(way[2], vec3_scale(loose, 0.5f));
        way[3] = vec3_add(way[3], vec3_scale(loose, 1.2f));
        Hoop hoops[ROWS];
        for (int32_t i = 0; i < ROWS; i++) {
            const float t = (float)i / (ROWS - 1);
            hoops[i] = (Hoop){ shape_way(way, 4, t),
                               f->pose.axes[TURNS_WITH_CHEST].left,
                               { lerpf(0.010f, 0.026f, t), 0.0045f } };
        }
        f->part = part + 1;
        bandit_pipe(f, &(NetCut){ ROWS, 8, BANDIT_CLOTH, 0.28f, 0.11f, 0 }, hoops);
    }
}

/* A wolf's jaw of iron from the bridge of the nose to under the chin; behind, it goes in under the
 * hood. */
static void add_mask(BanditFigure *f) {
    static Vec3 carved[MASK_ROWS * FACE_COLS];
    static bool is_carved;
    if (!is_carved) {
        carve_mask(carved);
        is_carved = true;
    }
    add_carved(f, &(NetCut){ MASK_ROWS, FACE_COLS, BANDIT_MASK, 0.14f, 0.54f, 0 }, carved);
}

static void carve_mask(Vec3 out[MASK_ROWS * FACE_COLS]) {
    for (int32_t row = 0; row < MASK_ROWS; row++) {
        const float t = (float)row / (MASK_ROWS - 1);
        for (int32_t col = 0; col < FACE_COLS; col++) {
            const float round_ = TAU_F * (float)col / FACE_COLS, front = sinf(round_);
            const float beside = fabsf(cosf(round_));
            /* its upper edge rises over the nose and to the ears */
            const float top_m = -0.022f + 0.022f * shape_bell(beside, 0.22f) +
                                0.026f * shape_smooth(0.55f, 1, beside);
            const float up_m = lerpf(top_m, -0.134f, t);
            const float wide = sqrtf(fmaxf(1 - (up_m / 0.142f) * (up_m / 0.142f), 0.02f));
            const float right_m = 0.086f * cosf(round_) * wide * (1 - 0.10f * t);
            float ahead_m = (front > 0 ? 0.100f : 0.070f) * front * powf(wide, 0.8f);
            if (front > 0) { /* the snout, the ridge along it, and the jaw below the mouth */
                const float off_m = fabsf(right_m);
                ahead_m +=
                    0.026f * shape_bell(up_m + 0.040f, 0.028f) * shape_bell(off_m, 0.026f) +
                    0.006f * shape_bell(off_m, 0.006f) * shape_smooth(-0.060f, -0.045f, up_m) -
                    0.012f * shape_bell(up_m + 0.072f, 0.007f) * shape_bell(off_m, 0.040f) +
                    0.012f * shape_bell(up_m + 0.095f, 0.016f) * shape_bell(off_m, 0.026f);
            }
            out[col + row * FACE_COLS] = (Vec3){ ahead_m, -right_m, up_m };
        }
    }
}

/* half its size to the side, ahead and up, turned with the head */
static void add_egg(BanditFigure *f, Vec3 at, Vec3 half_m, BanditStuff stuff) {
    enum { ROWS = 11 };
    const BodyAxes *head = &f->pose.axes[TURNS_WITH_HEAD];
    const Vec3 middle = bandit_on_head(f, at);
    Hoop hoops[ROWS];
    for (int32_t i = 0; i < ROWS; i++) {
        const float turn = PI_F * (0.004f + 0.992f * (float)i / (ROWS - 1)), wide = sinf(turn);
        hoops[i] = (Hoop){ vec3_add(middle, vec3_scale(head->up, half_m.z * cosf(turn))),
                           vec3_scale(head->left, -1),
                           { half_m.x * wide, half_m.y * wide } };
    }
    bandit_pipe(f, &(NetCut){ ROWS, 16, stuff, PI_F * half_m.z, TAU_F * half_m.x, 0 }, hoops);
}

/* a flat strand along the way, thin at its end; down_body: 0 it lies on the head, 1 it goes on down
 * the breast or the back */
static void add_strand(BanditFigure *f, const Vec3 way[5], float widest_m, float down_body) {
    enum { ROWS = 9 };
    Hoop hoops[ROWS];
    for (int32_t row = 0; row < ROWS; row++) {
        const float t = (float)row / (ROWS - 1);
        const float wide_m =
            widest_m * (0.6f + 0.4f * shape_smooth(0, 0.3f, t)) * (1 - 0.95f * t * t * t);
        const Vec3 at = shape_way(way, 5, t);
        const Vec3 middle = vec3_lerp(bandit_on_head(f, (Vec3){ -0.03f, 0, 0 }),
                                      bandit_on_chest(f, (Vec3){ 0, 0, -0.2f }), down_body * t);
        const Vec3 down =
            vec3_sub(shape_way(way, 5, fminf(t + 0.1f, 1)), shape_way(way, 5, fmaxf(t - 0.1f, 0)));
        hoops[row] =
            (Hoop){ at, vec3_cross(down, vec3_sub(at, middle)), { wide_m, 0.26f * wide_m } };
    }
    bandit_pipe(f, &(NetCut){ ROWS, 6, BANDIT_HAIR, 0.5f, 0.10f, 0 }, hoops);
}

/* It grows from the cheeks and the jaw in strands of uneven length, each its own way, and a
 * moustache over the mouth. */
static void add_beard(BanditFigure *f) {
    const int32_t part = f->part;
    /* what is seen between the strands is beard too */
    add_egg(f, (Vec3){ 0.022f, 0, -0.086f }, (Vec3){ 0.070f, 0.073f, 0.046f }, BANDIT_HAIR);
    const Vec3 loose = bandit_swung(f, SWING_HAIR, 1, 0);
    for (int32_t i = 0; i < BEARD; i++) {
        const float own = hash_unit(i, 5, HAIR_SALT), other = hash_unit(i, 6, HAIR_SALT) - 0.5f;
        const float wild = hash_unit(i, 7, HAIR_SALT) - 0.5f;
        const bool on_lip = i < 10;
        const int32_t row = (i - 10) % 3;
        const float aside = on_lip ? ((float)i - 4.5f) / 4.5f
                                   : 2 * ((float)((i - 10) / 3) + 0.5f + 0.7f * other) / 36 - 1;
        const float turn = aside * (on_lip ? 0.42f : 1.32f), ahead = cosf(turn), left = sinf(turn);
        /* rows on the cheek, along the jaw and under it */
        const float up_m = on_lip ? -0.048f : -0.040f - 0.030f * (float)row - 0.018f * ahead;
        const float round_m = on_lip ? 1.0f : 1.0f - 0.13f * (float)row;
        const float long_m = on_lip ? 0.040f + 0.022f * own
                                    : (0.035f + 0.075f * own) * (0.55f + 0.65f * ahead * ahead);
        const Vec3 root = { 0.090f * ahead * round_m, 0.082f * left * round_m, up_m };
        const Vec3 grows = vec3_norm((Vec3){ 0.55f * ahead + 0.5f * wild,
                                             (on_lip ? 1.3f * aside : 0.55f * left) + 0.7f * other,
                                             on_lip ? -0.75f : -1.0f });
        Vec3 way[5];
        for (int32_t k = 0; k < 5; k++) {
            const float t = (float)k / 4;
            const Vec3 curl = { 0.016f * sinf(3.1f * t + 6 * own) * t, 0.020f * wild * t * t,
                                -0.25f * long_m * t * t };
            const Vec3 at = vec3_add(vec3_add(root, vec3_scale(grows, long_m * t)), curl);
            way[k] = vec3_add(bandit_on_head(f, at), vec3_scale(loose, 0.13f * t * t));
        }
        f->part = part;
        add_strand(f, way, lerpf(0.0035f, 0.0075f, own), 0);
    }
}

/* tied high at the back, with hairs that will not lie */
static void add_knot(BanditFigure *f) {
    const int32_t part = f->part;
    add_egg(f, (Vec3){ -0.058f, 0, 0.100f }, (Vec3){ 0.034f, 0.038f, 0.022f }, BANDIT_HAIR);
    const Vec3 loose = bandit_swung(f, SWING_HAIR, -1, 0);
    for (int32_t i = 0; i < TUFT; i++) {
        const float turn = TAU_F * ((float)i + hash_unit(i, 8, HAIR_SALT)) / TUFT;
        const float long_m = lerpf(0.045f, 0.105f, hash_unit(i, 9, HAIR_SALT));
        const Vec3 out = { -0.55f + 0.55f * cosf(turn), 0.65f * sinf(turn), 0.75f };
        Vec3 way[5];
        for (int32_t k = 0; k < 5; k++) {
            const float t = (float)k / 4;
            Vec3 at = vec3_add((Vec3){ -0.064f, 0, 0.114f }, vec3_scale(out, long_m * t));
            at.z -= 1.15f * long_m * t * t;
            way[k] = vec3_add(bandit_on_head(f, at), vec3_scale(loose, 0.25f * t * t));
        }
        f->part = part;
        add_strand(f, way, 0.0085f, 0);
    }
}
