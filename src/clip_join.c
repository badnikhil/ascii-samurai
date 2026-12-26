#include "clip_join.h"

#include <stdlib.h>

#include "clip_parts.h"
#include "hero_shape.h"
#include "rotation.h"

#define FRAME_S (1.0f / 60)
#define CLOCK_S (1.0f / 960)
#define GIVES_S 0.02f
#define GIVES_WITHIN_S 0.05f
#define STOPS_WITHIN_S 0.10f /* a foot or the hips come to rest */
#define LEG_CM 90.0f
#define RAD_PER_DEG (PI_F / 180)
#define LOIN_LEANS 0.6f /* of what the breast does */
#define HEAD_LEANS 0.25f
#define FIST 0.09f /* PALM in clip_sword.c */
#define FISTS_APART 0.18f

static ClipFrame upper_at(const ClipJoin *how, float time_s);
static void put_on_legs(const ClipJoin *how, float time_s, ClipFrame *frame);
static Vec3 hips_of(const ClipFrame *frame);
static float upper_time(const ClipJoin *how, float time_s);
static float until(float time_s, float stays_s);
static ClipFrame seen_from(const Clip *clip, float time_s, float ahead_rad);
static void lay_posture(const ClipFrame *base, const float *posture, ClipFrame *out);
static void lay_arm(ClipFrame *out, const ClipFrame *base, int32_t side, Vec3 fist);
static Vec3 ahead_left_up(const float *cm);

bool clip_join(Clip *out, const ClipJoin *how) {
    *out = (Clip){ .frames = 1 + (int32_t)(how->long_s / FRAME_S),
                   .frame_s = FRAME_S,
                   .arm = how->upper->arm };
    out->frame = malloc((size_t)out->frames * sizeof *out->frame);
    if (!out->frame) {
        return false;
    }
    for (int32_t i = 0; i < out->frames; i++) {
        const float time_s = (float)i * FRAME_S;
        out->frame[i] = upper_at(how, time_s);
        put_on_legs(how, time_s, &out->frame[i]);
    }
    return clip_find_sword(out);
}

static ClipFrame upper_at(const ClipJoin *how, float time_s) {
    const float to_s = how->pace.meets_s - time_s;
    ClipFrame frame = seen_from(how->upper, upper_time(how, time_s), how->upper_ahead_rad);
    const float still =
        how->waits ? shape_smooth(how->over_s, how->over_s + how->over_in_s, to_s) : 0;
    if (still > 0) {
        const ClipFrame waits =
            seen_from(how->waits, fmodf(time_s, clip_long_s(how->waits)), how->waits_ahead_rad);
        const Vec3 aside = vec3_sub(hips_of(&frame), hips_of(&waits));
        for (int32_t point = 0; point < CLIP_POINTS; point++) {
            const Vec3 at = vec3_add(waits.at[point], aside);
            frame.at[point] = vec3_lerp(frame.at[point], at, still);
        }
        clip_blend_ways(&frame, &waits, still);
    }
    return frame;
}

static void put_on_legs(const ClipJoin *how, float time_s, ClipFrame *frame) {
    const float low_s = how->lower_meets_s + time_s - how->pace.meets_s;
    const ClipFrame low =
        seen_from(how->lower, until(low_s, how->hips_stay_s), how->lower_ahead_rad);
    const Vec3 hips = hips_of(&low), aside = vec3_sub(hips, hips_of(frame));
    for (int32_t point = CLIP_SHOULDER; point < CLIP_POINTS; point++) {
        frame->at[point] = vec3_add(frame->at[point], aside);
    }
    const Vec3 theirs = vec3_sub(low.at[CLIP_HIP], low.at[CLIP_HIP + 1]);
    const Vec3 own = vec3_sub(frame->at[CLIP_HIP], frame->at[CLIP_HIP + 1]);
    const Vec3 left = vec3_norm(vec3_lerp(vec3_norm(theirs), vec3_norm(own), how->hips_turn));
    const float half = 0.5f * vec3_len(theirs);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const ClipFrame leg =
            seen_from(how->lower, until(low_s, how->foot_stays_s[side]), how->lower_ahead_rad);
        frame->at[CLIP_HIP + side] = vec3_add(hips, vec3_scale(left, side_sign(side) * half));
        frame->at[CLIP_KNEE + side] = leg.at[CLIP_KNEE + side];
        frame->at[CLIP_ANKLE + side] = leg.at[CLIP_ANKLE + side];
        frame->at[CLIP_TOE + side] = leg.at[CLIP_TOE + side];
    }
}

static Vec3 hips_of(const ClipFrame *frame) {
    return vec3_lerp(frame->at[CLIP_HIP], frame->at[CLIP_HIP + 1], 0.5f);
}

static float upper_time(const ClipJoin *how, float time_s) {
    const float past_s = time_s - how->pace.meets_s;
    if (past_s >= 0 && how->is_stopped) { /* what is left of the blow gives way in the arms */
        return how->pace.clip_s + GIVES_S * (1 - expf(-past_s / GIVES_WITHIN_S));
    }
    return clip_pace_time(&how->pace, time_s);
}

float clip_pace_time(const ClipPace *pace, float time_s) {
    const float to_s = pace->meets_s - time_s;
    const float sign = to_s < 0 ? -1.0f : 1.0f, other = to_s < 0 ? 1.0f : pace->slow;
    float own_s = 0;
    for (float t = 0.5f * CLOCK_S; t < fabsf(to_s); t += CLOCK_S) {
        own_s += CLOCK_S * lerpf(pace->fast, other, shape_smooth(0, pace->hurries_s, t));
    }
    return pace->clip_s - sign * own_s;
}

/* time goes on as ever, and comes softly to its end at stays_s */
static float until(float time_s, float stays_s) {
    const float w = STOPS_WITHIN_S, past = time_s - (stays_s - w);
    if (stays_s <= 0 || past <= 0) {
        return time_s;
    }
    const float left = 1 - fminf(past / (2 * w), 1);
    return stays_s - w * left * left;
}

static ClipFrame seen_from(const Clip *clip, float time_s, float ahead_rad) {
    ClipFrame frame;
    clip_sample(clip, time_s, &frame);
    const Vec3 turn = { 0, 0, -ahead_rad };
    for (int32_t i = 0; i < CLIP_POINTS; i++) {
        frame.at[i] = rotation_apply(turn, frame.at[i]);
    }
    Vec3 *const ways[] = { &frame.head_left, &frame.head_up, &frame.blade, &frame.edge,
                           &frame.other_blade };
    for (size_t i = 0; i < sizeof ways / sizeof ways[0]; i++) {
        *ways[i] = rotation_apply(turn, *ways[i]);
    }
    return frame;
}

bool clip_lay_cut(Clip *clip, const float *rows, int32_t count, float meets_s) {
    for (int32_t i = 0; i < clip->frames; i++) {
        float posture[CUT_COLUMNS];
        posture[CUT_AT_S] = (float)i * clip->frame_s - meets_s;
        shape_measure(rows, count, CUT_COLUMNS, posture[CUT_AT_S], posture + 1);
        if (posture[CUT_SHARE] > 0) {
            const ClipFrame base = clip->frame[i];
            lay_posture(&base, posture, &clip->frame[i]);
        }
    }
    return clip_find_sword(clip);
}

/* The bones keep the lengths they have in the clip; only their ways are given. */
static void lay_posture(const ClipFrame *base, const float *posture, ClipFrame *out) {
    const float share = clampf(posture[CUT_SHARE], 0, 1);
    const Vec3 mid = vec3_lerp(base->at[CLIP_HIP], base->at[CLIP_HIP + 1], 0.5f);
    const Vec3 goes = { posture[CUT_AHEAD_CM] / LEG_CM, 0, -posture[CUT_DOWN_CM] / LEG_CM };
    const Vec3 hips = vec3_add(mid, goes);
    const float lean = posture[CUT_LEAN_DEG] * RAD_PER_DEG;
    const float half_hips = 0.5f * vec3_len(vec3_sub(base->at[CLIP_HIP], base->at[CLIP_HIP + 1]));
    const BodyAxes low =
        body_axes((Vec3){ tanf(0.4f * lean), 0, 1 }, posture[CUT_HIPS_DEG] * RAD_PER_DEG, 0);
    const BodyAxes chest =
        body_axes((Vec3){ tanf(lean), 0, 1 }, posture[CUT_CHEST_DEG] * RAD_PER_DEG, 0);
    const Vec3 loin = vec3_norm((Vec3){ tanf(LOIN_LEANS * lean), 0, 1 });
    ClipFrame made = *base;
    Vec3 *at = made.at;
    at[CLIP_WAIST] =
        vec3_add(hips, vec3_scale(loin, vec3_len(vec3_sub(base->at[CLIP_WAIST], mid))));
    at[CLIP_NECK] = vec3_add(
        at[CLIP_WAIST],
        vec3_scale(chest.up, vec3_len(vec3_sub(base->at[CLIP_NECK], base->at[CLIP_WAIST]))));
    const float half_broad =
        0.5f * vec3_len(vec3_sub(base->at[CLIP_SHOULDER], base->at[CLIP_SHOULDER + 1]));
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float out_m = side_sign(side);
        at[CLIP_HIP + side] = vec3_add(hips, vec3_scale(low.left, out_m * half_hips));
        at[CLIP_SHOULDER + side] =
            vec3_add(at[CLIP_NECK], vec3_scale(chest.left, out_m * half_broad));
    }
    made.blade = vec3_norm(ahead_left_up(posture + CUT_BLADE));
    const Vec3 right = vec3_add(at[CLIP_NECK], ahead_left_up(posture + CUT_FIST_CM));
    lay_arm(&made, base, SIDE_RIGHT, right);
    lay_arm(&made, base, SIDE_LEFT, vec3_sub(right, vec3_scale(made.blade, FISTS_APART)));
    const BodyAxes head = body_axes((Vec3){ tanf(HEAD_LEANS * lean), 0, 1 }, 0, 0);
    made.head_left = head.left;
    made.head_up = head.up;
    made.left_holds = 1;
    for (int32_t point = 0; point < CLIP_OTHER; point++) {
        out->at[point] = vec3_lerp(base->at[point], at[point], share);
    }
    out->head_left = vec3_norm(vec3_lerp(base->head_left, made.head_left, share));
    out->head_up = clip_square_to(vec3_lerp(base->head_up, made.head_up, share), out->head_left);
    out->blade = vec3_norm(vec3_lerp(base->blade, made.blade, share));
    out->left_holds = lerpf(base->left_holds, 1, share);
}

static void lay_arm(ClipFrame *out, const ClipFrame *base, int32_t side, Vec3 fist) {
    const Vec3 *was = base->at;
    const float upper = vec3_len(vec3_sub(was[CLIP_ELBOW + side], was[CLIP_SHOULDER + side]));
    const float fore = vec3_len(vec3_sub(was[CLIP_WRIST + side], was[CLIP_ELBOW + side]));
    const Vec3 hangs = { -0.2f, 0.45f * side_sign(side), -1 };
    const Vec3 elbow = limb_middle_joint(out->at[CLIP_SHOULDER + side], fist,
                                         (LimbLengths){ upper, fore + FIST }, hangs);
    const Vec3 way = vec3_norm(vec3_sub(fist, elbow));
    out->at[CLIP_ELBOW + side] = elbow;
    out->at[CLIP_WRIST + side] = vec3_add(elbow, vec3_scale(way, fore));
}

static Vec3 ahead_left_up(const float *cm) {
    return vec3_scale((Vec3){ cm[0], cm[1], cm[2] }, 1 / LEG_CM);
}
