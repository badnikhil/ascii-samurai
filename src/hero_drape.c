#include "hero_drape.h"

#include "hash.h"
#include "hero_dress.h"
#include "hero_hakama.h"
#include "hero_head.h"
#include "hero_mesh.h"
#include "hero_shape.h"
#include "hero_sleeve.h"

#define TAIL_COLS 12
#define TAIL_ROWS 22
#define STRAND_COLS 6
#define STRAND_ROWS 16
#define STRANDS 22
#define STRAP_COLS 6
#define STRAP_ROWS 14
#define WAY_MAX 12
#define END_COLS 20 /* of the scarf: ten on each side of the cloth */
#define END_ROWS 26
#define PAST_MOST_M 0.18f

/* clang-format off */
/* the ponytail: down it 0..1, its radius */
static const float TAIL_RADIUS[][2] = {
    { 0, 0.0140f }, { 0.08f, 0.0170f }, { 0.25f, 0.0195f }, { 0.45f, 0.0175f }, { 0.7f, 0.0095f },
    { 0.9f, 0.0045f }, { 1, 0.0006f },
};
/* clang-format on */

#define RIBBON_HALF_M 0.013f
#define SASH_HALF_M 0.027f
#define STRAP_THICK_M 0.0028f
/* how far off the sword cloth is laid, and how far it is moved at most: further tears a sleeve */
static const Vec2 SASH_OFF_SWORD_M = { 0.030f, 1 };

static void cut_pipe(int32_t cols, int32_t rows, uint8_t stuff);
/* PERF: what never changes, worked out when she is cut */
typedef struct { /* one row of a strand of her hair */
    float down, turn_cos, turn_sin, off_m, thick_m;
    int32_t tail_row; /* the row of the tail beside it */
} StrandRow;
static StrandRow strand[STRANDS][STRAND_ROWS];
static float end_across[END_COLS], end_out[END_COLS]; /* round an end of the scarf */
static float end_wave_sin[END_COLS], end_wave_cos[END_COLS];
static void set_strands(void);
static void put_tail(FormFitting *fit, const Drape *drape);
static void keep_out_of_sleeves(const SleevePlace *sleeve, Vec3 *middle);
static void put_strap(FormFitting *fit, const Drape *drape, OutfitPart part,
                      const SleevePlace *sleeve);
static void cut_scarf_end(void);
typedef struct { /* what the ends of the scarf pass, on which side and how far from its middle */
    OutfitPart part;
    Vec3 out;
    float room_m;
} Past;
static float way_past_m(const Drape *drape, const Past *past, Vec3 at);
static void put_scarf_end(FormFitting *fit, const Drape *drape, OutfitPart part);
static void lead_past_all(const Drape *drape, int32_t rows, Vec3 edge[2][WAY_MAX]);
static Vec3 push_past_all(const Drape *drape, Vec3 left, Vec3 right);
static void fold_scarf_row(Vec3 edge[2][WAY_MAX], int32_t rows, int32_t row, OutfitPart part,
                           Vec3 behind, Vec3 *points);
static int32_t way_of(const Drape *drape, OutfitPart part, Vec3 *way);
static void carry_sides(const Vec3 *middles, int32_t count, Vec3 first, Vec3 *alongs, Vec3 *sides);

void hero_drape_cut(void) {
    hero_hakama_cut();
    hero_sleeve_cut(SIDE_LEFT);
    hero_sleeve_cut(SIDE_RIGHT);
    set_strands();
    cut_pipe(TAIL_COLS, TAIL_ROWS, STUFF_TAIL);
    for (int32_t i = 0; i < STRANDS; i++) {
        cut_pipe(STRAND_COLS, STRAND_ROWS, STUFF_TAIL);
        form_set_far(2, 3, STRAND_ROWS);
    }
    for (int32_t i = 0; i < 2 * SIDE_COUNT; i++) {
        cut_pipe(STRAP_COLS, STRAP_ROWS, STUFF_SASH);
    }
    for (int32_t i = 0; i < SIDE_COUNT; i++) {
        cut_scarf_end();
    }
}

void hero_drape_put(FormFitting *fit, const Drape *drape) {
    hero_hakama_put(fit, drape);
    SleevePlace sleeve[SIDE_COUNT];
    hero_sleeve_put(fit, drape, SIDE_LEFT, &sleeve[SIDE_LEFT]);
    hero_sleeve_put(fit, drape, SIDE_RIGHT, &sleeve[SIDE_RIGHT]);
    put_tail(fit, drape);
    if (drape->has_hat) {
        form_put_nothing(fit, drape->pose->joint[JOINT_HEAD]);
        form_put_nothing(fit, drape->pose->joint[JOINT_HEAD]);
    } else {
        put_strap(fit, drape, OUTFIT_RIBBON_LEFT, NULL);
        put_strap(fit, drape, OUTFIT_RIBBON_RIGHT, NULL);
    }
    put_strap(fit, drape, OUTFIT_SASH_LEFT, sleeve);
    put_strap(fit, drape, OUTFIT_SASH_RIGHT, sleeve);
    put_scarf_end(fit, drape, OUTFIT_SCARF_LONG);
    put_scarf_end(fit, drape, OUTFIT_SCARF_SHORT);
}

/* the pattern of something long: letters are counted by it */
static void cut_pipe(int32_t cols, int32_t rows, uint8_t stuff) {
    const bool is_ribbon = stuff == STUFF_SASH;
    Vec3 points[TAIL_COLS * TAIL_ROWS];
    for (int32_t i = 0; i < cols * rows; i++) {
        const float turn = TAU_F * (float)(i % cols) / (float)cols;
        const float down = (float)(i / cols) / (float)(rows - 1);
        const float radius_m = is_ribbon ? 0.014f : 0.022f * (1.1f - down);
        points[i] = (Vec3){ radius_m * cosf(turn), radius_m * sinf(turn), -0.45f * down };
    }
    const FormCut cut = { cols, rows, true, stuff };
    form_cut(&cut, points);
}

/* How each strand lies beside the tail: which way off its middle, how far, where it ends, how thick
 */
static void set_strands(void) {
    for (int32_t i = 0; i < STRANDS; i++) {
        const float turn = (16.4f * (float)i * 7 + 14 * hash_unit(i, 1, 0x7461696Cu)) * SHAPE_RAD;
        const float beside_m = lerpf(0.012f, 0.050f, hash_unit(i, 2, 0x7461696Cu));
        const float ends = lerpf(0.70f, 1, sqrtf(hash_unit(i, 3, 0x7461696Cu)));
        const float round_m = lerpf(0.0016f, 0.0068f, hash_unit(i, 4, 0x7461696Cu));
        for (int32_t row = 0; row < STRAND_ROWS; row++) {
            const float t = (float)row / (STRAND_ROWS - 1), down = lerpf(0.04f, ends, t);
            float radius_m;
            shape_measure(TAIL_RADIUS[0], SHAPE_COUNT(TAIL_RADIUS), 2, down, &radius_m);
            strand[i][row] = (StrandRow){
                .down = down,
                .tail_row = (int32_t)(down * (TAIL_ROWS - 1) + 0.5f),
                .turn_cos = cosf(turn + 1.6f * t),
                .turn_sin = sinf(turn + 1.6f * t),
                /* in the tail at first, then beside it, its end free */
                .off_m = lerpf(0.72f * radius_m, beside_m, shape_smooth(0.35f, 1, t)),
                .thick_m =
                    round_m * (0.5f + 0.5f * shape_smooth(0, 0.3f, t)) * sqrtf(1.0004f - t * t),
            };
        }
    }
}

/* ---- hair, ribbon and sash ---- */

/* the nodes of a strip that is one node wide, from where it is tied */
static int32_t way_of(const Drape *drape, OutfitPart part, Vec3 *way) {
    const ClothPiece *piece = &drape->cloth->cloth.pieces[part];
    int32_t count = 0;
    if (part != OUTFIT_TAIL) {
        way[count++] = part < OUTFIT_SLEEVE_LEFT ? drape->bow : drape->knot;
    }
    for (int32_t row = 0; row < piece->rows; row++) {
        way[count++] = hero_cloth_at(drape->cloth, piece->first + row, drape->alpha);
    }
    return count;
}

/* The directions along a way and square to it, carried on from point to point: asked for anew at
 * each one they would spin where the way passes the direction asked for. */
static void carry_sides(const Vec3 *middles, int32_t count, Vec3 first, Vec3 *alongs, Vec3 *sides) {
    Vec3 side = first;
    for (int32_t i = 0; i < count; i++) {
        const Vec3 along =
            vec3_norm(vec3_sub(middles[i < count - 1 ? i + 1 : i], middles[i > 0 ? i - 1 : i]));
        side = vec3_norm(vec3_sub(side, vec3_scale(along, vec3_dot(side, along))));
        alongs[i] = along;
        sides[i] = side;
    }
}

static void put_tail(FormFitting *fit, const Drape *drape) {
    Vec3 way[WAY_MAX], middle[TAIL_ROWS], along[TAIL_ROWS], side[TAIL_ROWS];
    const int32_t count = way_of(drape, OUTFIT_TAIL, way);
    const BodyAxes *head = &drape->pose->axes[TURNS_WITH_HEAD];
    way[0] = vec3_add(drape->pose->joint[JOINT_HEAD], body_axes_vector(head, HEAD_TIE_M));
    MeshRing rings[TAIL_ROWS];
    Vec3 points[TAIL_ROWS * TAIL_COLS];
    for (int32_t row = 0; row < TAIL_ROWS; row++) {
        middle[row] = shape_way(way, count, (float)row / (TAIL_ROWS - 1));
    }
    carry_sides(middle, TAIL_ROWS, head->left, along, side);
    for (int32_t row = 0; row < TAIL_ROWS; row++) {
        float radius_m;
        shape_measure(TAIL_RADIUS[0], SHAPE_COUNT(TAIL_RADIUS), 2, (float)row / (TAIL_ROWS - 1),
                      &radius_m);
        rings[row] =
            shape_ring(middle[row], along[row], side[row], (Vec2){ radius_m, 0.85f * radius_m });
    }
    mesh_net_round(rings, TAIL_ROWS, TAIL_COLS, points);
    form_put_points(fit, points);

    for (int32_t i = 0; i < STRANDS; i++) {
        for (int32_t row = 0; row < STRAND_ROWS; row++) {
            const StrandRow *s = &strand[i][row];
            const int32_t at = s->tail_row;
            const Vec3 other = vec3_cross(side[at], along[at]);
            const Vec3 off =
                vec3_add(vec3_scale(side[at], s->turn_cos), vec3_scale(other, s->turn_sin));
            rings[row] =
                shape_ring(vec3_add(shape_way(way, count, s->down), vec3_scale(off, s->off_m)),
                           along[at], off, (Vec2){ 0.7f * s->thick_m, s->thick_m });
        }
        mesh_net_round(rings, STRAND_ROWS, STRAND_COLS, points);
        form_put_points(fit, points);
    }
}

/* The cloth of the sash knows nothing of the sleeves. Moved in time and not at once it lay in them
 * more often and jumped no less. */
static void keep_out_of_sleeves(const SleevePlace *sleeve, Vec3 *middle) {
    for (int32_t row = 1; row < STRAP_ROWS; row++) {
        /* twice: out of one ring it may come into the next one round her elbow */
        for (int32_t i = 0; i < 2 * SIDE_COUNT; i++) {
            middle[row] = vec3_add(middle[row],
                                   hero_sleeve_clear(&sleeve[i / 2], middle[row], middle[row - 1]));
        }
    }
}

/* flat, narrow where it comes out of the knot; `sleeve`: both that it has to keep out of, or NULL
 */
static void put_strap(FormFitting *fit, const Drape *drape, OutfitPart part,
                      const SleevePlace *sleeve) {
    const bool is_ribbon = part < OUTFIT_SLEEVE_LEFT;
    const BodyAxes *axes = &drape->pose->axes[is_ribbon ? TURNS_WITH_HEAD : TURNS_WITH_PELVIS];
    Vec3 way[WAY_MAX], middle[STRAP_ROWS], along[STRAP_ROWS], side[STRAP_ROWS];
    const int32_t count = way_of(drape, part, way);
    for (int32_t row = 0; row < STRAP_ROWS; row++) {
        middle[row] = shape_way(way, count, (float)row / (STRAP_ROWS - 1));
        if (!is_ribbon) {
            middle[row] =
                hero_hakama_beside_hips(axes, drape->pose->joint[JOINT_PELVIS], middle[row]);
        }
    }
    if (!is_ribbon) {
        hero_katana_lay_by(drape->katana, hero_katana_under(&drape->pose->axes[TURNS_WITH_PELVIS]),
                           SASH_OFF_SWORD_M, middle, STRAP_ROWS);
    }
    if (sleeve) {
        keep_out_of_sleeves(sleeve, middle);
    }
    carry_sides(middle, STRAP_ROWS, axes->left, along, side);
    MeshRing rings[STRAP_ROWS];
    Vec3 points[STRAP_ROWS * STRAP_COLS];
    for (int32_t row = 0; row < STRAP_ROWS; row++) {
        const float t = (float)row / (STRAP_ROWS - 1);
        const bool is_end = row == 0 || row == STRAP_ROWS - 1;
        const float half_m =
            (is_ribbon ? RIBBON_HALF_M : SASH_HALF_M) * lerpf(0.4f, 1, shape_smooth(0, 0.45f, t));
        rings[row] = shape_ring(middle[row], along[row], side[row],
                                (Vec2){ half_m, is_end ? 1e-4f : STRAP_THICK_M });
    }
    mesh_net_round(rings, STRAP_ROWS, STRAP_COLS, points);
    form_put_points(fit, points);
}

/* ---- scarf ---- */

static void cut_scarf_end(void) {
    for (int32_t col = 0; col < END_COLS; col++) {
        const float turn = TAU_F * (float)col / END_COLS;
        end_across[col] = cosf(turn);
        end_out[col] = sinf(turn);
        end_wave_sin[col] = sinf(5.2f * cosf(turn));
        end_wave_cos[col] = cosf(5.2f * cosf(turn));
    }
    Vec3 points[END_COLS * END_ROWS];
    for (int32_t i = 0; i < END_COLS * END_ROWS; i++) {
        const float turn = TAU_F * (float)(i % END_COLS) / END_COLS;
        points[i] = (Vec3){ 0.032f * cosf(turn), 0.032f * sinf(turn),
                            -0.70f * (float)(i / END_COLS) / (END_ROWS - 1) };
    }
    const FormCut cut = { END_COLS, END_ROWS, true, STUFF_SCARF };
    form_cut(&cut, points);
    form_set_far(2, 2, END_ROWS);
}

/* They hang to the right of her hair and behind the rest: how far `at` has to go along `out` to
 * pass a piece of cloth that it is near to. One that lies far behind it is in nobody's way. */
static float way_past_m(const Drape *drape, const Past *past, Vec3 at) {
    const ClothPiece *other = &drape->cloth->cloth.pieces[past->part];
    const float room_m = past->room_m;
    float way_m = 0;
    for (int32_t node = 0; node < other->cols * other->rows; node++) {
        const Vec3 off =
            vec3_sub(at, hero_cloth_at(drape->cloth, other->first + node, drape->alpha));
        const float over_m = vec3_dot(off, past->out);
        const float beside_m = vec3_len(vec3_sub(off, vec3_scale(past->out, over_m)));
        way_m = fmaxf(way_m, (room_m - over_m) * shape_smooth(2.4f * room_m, room_m, beside_m) *
                                 shape_smooth(-2.4f * room_m, -room_m, over_m));
    }
    return way_m;
}

/* Between the two edges that the cloth has the rest of it lies in folds: deep where it comes out of
 * the knot, shallow at its end. */
static void put_scarf_end(FormFitting *fit, const Drape *drape, OutfitPart part) {
    const ClothPiece *piece = &drape->cloth->cloth.pieces[part];
    Vec3 edge[2][WAY_MAX], points[END_COLS * END_ROWS];
    for (int32_t i = 0; i < piece->cols * piece->rows; i++) {
        edge[i % piece->cols][i / piece->cols] =
            hero_cloth_at(drape->cloth, piece->first + i, drape->alpha);
    }
    lead_past_all(drape, piece->rows, edge);
    const Vec3 behind = vec3_scale(drape->pose->axes[TURNS_WITH_PELVIS].fwd, -1);
    for (int32_t row = 0; row < END_ROWS; row++) {
        fold_scarf_row(edge, piece->rows, row, part, behind, points + row * END_COLS);
    }
    form_put_points(fit, points);
}

/* Both edges go together: pushed one by one they would stretch the cloth to a sail. */
static void lead_past_all(const Drape *drape, int32_t rows, Vec3 edge[2][WAY_MAX]) {
    Vec3 pushed[WAY_MAX + 1] = { { 0, 0, 0 } };
    for (int32_t row = 1; row < rows; row++) {
        pushed[row] = push_past_all(drape, edge[0][row], edge[1][row]);
    }
    pushed[rows] = pushed[rows - 1];
    for (int32_t row = 1; row < rows; row++) {
        const Vec3 round = vec3_lerp(pushed[row - 1], pushed[row + 1], 0.5f);
        const Vec3 by = vec3_lerp(pushed[row], round, 0.5f);
        edge[0][row] = vec3_add(edge[0][row], by);
        edge[1][row] = vec3_add(edge[1][row], by);
    }
}

/* how far a row of the cloth has to go to pass her hips, sash, sleeves, hair and sword */
static Vec3 push_past_all(const Drape *drape, Vec3 left, Vec3 right) {
    const BodyAxes *hips = &drape->pose->axes[TURNS_WITH_PELVIS];
    const Vec3 behind = vec3_scale(hips->fwd, -1);
    const Past pasts[] = {
        { OUTFIT_SASH_LEFT, behind, 0.040f },
        { OUTFIT_SASH_RIGHT, behind, 0.040f },
        { OUTFIT_SLEEVE_RIGHT, behind, 0.100f },
        { OUTFIT_SLEEVE_LEFT, behind, 0.100f },
        { OUTFIT_TAIL, vec3_scale(drape->pose->axes[TURNS_WITH_CHEST].left, -1), 0.066f },
    };
    const Vec3 middle = vec3_lerp(left, right, 0.5f);
    Vec3 pushed =
        vec3_sub(hero_hakama_beside_hips(hips, drape->pose->joint[JOINT_PELVIS], middle), middle);
    for (int32_t i = 0; i < 2 * SHAPE_COUNT(pasts); i++) { /* twice */
        const Past *past = &pasts[i % SHAPE_COUNT(pasts)];
        const float way_m = fmaxf(way_past_m(drape, past, vec3_add(left, pushed)),
                                  way_past_m(drape, past, vec3_add(right, pushed)));
        pushed = vec3_add(pushed, vec3_scale(past->out, fminf(way_m, PAST_MOST_M)));
    }
    const float off_sword_m =
        fmaxf(hero_katana_clear_m(drape->katana, vec3_add(left, pushed), behind, 0.030f),
              hero_katana_clear_m(drape->katana, vec3_add(right, pushed), behind, 0.030f));
    pushed = vec3_add(pushed, vec3_scale(behind, fminf(off_sword_m, PAST_MOST_M)));
    return vec3_scale(pushed, PAST_MOST_M / fmaxf(vec3_len(pushed), PAST_MOST_M));
}

static void fold_scarf_row(Vec3 edge[2][WAY_MAX], int32_t rows, int32_t row, OutfitPart part,
                           Vec3 behind, Vec3 *points) {
    const float t = (float)row / (END_ROWS - 1);
    const Vec3 a = shape_way(edge[0], rows, t), b = shape_way(edge[1], rows, t);
    const Vec3 along = vec3_sub(shape_way(edge[0], rows, fminf(t + 0.03f, 1)),
                                shape_way(edge[0], rows, fmaxf(t - 0.03f, 0)));
    const Vec3 wide = vec3_sub(b, a); /* cloth is gathered, but it is no thread */
    const float half_m =
        fmaxf(0.58f * vec3_len(wide), lerpf(0.020f, 0.036f, shape_smooth(0, 0.3f, t)));
    const Vec3 half = vec3_scale(vec3_norm(wide), half_m), middle = vec3_lerp(a, b, 0.5f);
    const Vec3 across_it = vec3_norm(vec3_cross(half, along));
    /* its folds stand away from her */
    const float away = shape_smooth(-0.3f, 0.3f, vec3_dot(across_it, behind));
    const bool is_end = row == 0 || row == END_ROWS - 1;
    const float deep_m = lerpf(0.013f, 0.0045f, shape_smooth(0, 0.8f, t));
    const float wave_deep = 0.75f + 0.25f * sinf(9 * t);
    const float on_sin = sinf(3.0f * t + (float)part) * wave_deep;
    const float on_cos = cosf(3.0f * t + (float)part) * wave_deep;
    for (int32_t col = 0; col < END_COLS; col++) {
        const float across = end_across[col];
        const float wave = end_wave_sin[col] * on_cos + end_wave_cos[col] * on_sin;
        const float off_m =
            deep_m * (wave + 2 * away - 1) + (is_end ? 1e-4f : 0.0026f) * end_out[col];
        points[col] =
            vec3_add(middle, vec3_add(vec3_scale(half, across), vec3_scale(across_it, off_m)));
    }
}
