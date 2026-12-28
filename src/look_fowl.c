#include "look_fowl.h"

#include <math.h>

#include "look_scene.h"
#include "sim.h"

#define SEEN_M 140.0f

typedef struct { /* metres; ahead and up from the middle of the body */
    float stands_pitch_rad;
    Vec2 head_sits, head_long, head_flies, head_down; /* neck drawn in, stretched, in flight, and
                                                         with the bill at the ground */
    float neck_m;                                     /* what of it bends */
    float legs_apart_m, legs_back_m, trails_m;        /* the feet in flight: so far behind */
    float beats_rad, up_rad;                          /* the wings: half their beat, and held up */
} FowlForm;

/* from memory, as the measures in fowl.c */
/* clang-format off */
static const FowlForm FORM[FOWL_KINDS] = {
    [FOWL_SPARROW] = { 0.50f, { 0.030f, 0.030f }, { 0.032f, 0.040f }, { 0.052f, 0.010f },
                       { 0.052f, -0.022f }, 0.03f, 0.022f, 0.004f, 0.010f, 1.05f, 0.12f },
    [FOWL_CROW]    = { 0.42f, { 0.130f, 0.105f }, { 0.165f, 0.135f }, { 0.205f, 0.030f },
                       { 0.240f, -0.030f }, 0.05f, 0.090f, 0.010f, 0.100f, 0.75f, 0.14f },
    [FOWL_HERON]   = { 0.42f, { 0.170f, 0.190f }, { 0.210f, 0.420f }, { 0.270f, 0.060f },
                       { 0.500f, -0.340f }, 0.62f, 0.120f, 0.020f, 0.620f, 0.62f, 0.10f },
};
/* clang-format on */

static FowlMark mark_of(const Fowl *bird, const FowlPose *pose, Vec3 origin);

static float between(float a, float b, float alpha) {
    return lerpf(a, b, alpha);
}

static FowlPose pose_at(const Fowl *bird, float alpha) {
    const FowlPose *was = &bird->was, *now = &bird->now;
#define BETWEEN(what) .what = between(was->what, now->what, alpha)
    return (FowlPose){ .at = vec3_lerp(was->at, now->at, alpha),
                       BETWEEN(heading_rad), BETWEEN(pitch_rad), BETWEEN(bank_rad),
                       BETWEEN(beat_rad),    BETWEEN(beats),     BETWEEN(open),
                       BETWEEN(flares),      BETWEEN(legs),      BETWEEN(reaches),
                       BETWEEN(neck),        BETWEEN(look_rad),  BETWEEN(walks_rad) };
#undef BETWEEN
}

void look_fowl_collect(LookScene *look, const LookFrom *from) {
    const Fowls *fowls = &from->sim->fowls;
    look->fowl.count = 0;
    for (int32_t i = 0; i < fowls->count && !(look->tricks_off & LOOK_FOWL); i++) {
        const FowlPose pose = pose_at(&fowls->all[i], from->alpha);
        if (vec3_len(vec3_sub(pose.at, look->camera.eye)) < SEEN_M) {
            look->fowl.marks[look->fowl.count++] = mark_of(&fowls->all[i], &pose, look->origin);
        }
    }
}

static Vec4 with(Vec3 v, float w) {
    return (Vec4){ v.x, v.y, v.z, w };
}

static Vec3 off_by(Vec3 from, Vec3 ahead, Vec2 by) {
    return vec3_add(from, vec3_add(vec3_scale(ahead, by.x), (Vec3){ 0, 0, by.y }));
}

/* a leg in its place on the ground, or drawn up; a heron that stalks lifts one after the other */
static Vec4 foot_of(const FowlForm *form, const FowlPose *pose, FowlKind kind, Vec3 middle,
                    Vec3 ahead, float side) {
    const Vec3 left = { -sinf(pose->heading_rad), cosf(pose->heading_rad), 0 };
    const float stands_m = FOWL_BUILD[kind].body_m;
    const float step = pose->walks_rad + (side > 0 ? 0 : PI_F);
    const float walks = kind == FOWL_HERON ? 1 : 0;
    const Vec2 down = { form->legs_back_m + walks * 0.13f * sinf(step),
                        -stands_m + walks * 0.10f * fmaxf(cosf(step) - 0.2f, 0) };
    const Vec2 drawn_up = { -form->trails_m, kind == FOWL_HERON ? 0.02f : -0.62f * stands_m };
    /* before it lands they reach out ahead */
    const Vec2 stretched = { 0.35f * stands_m * pose->flares, 0 };
    const Vec2 by = vec2_add(vec2_lerp(down, drawn_up, smoothf(0, 1, pose->legs)), stretched);
    const Vec3 foot = off_by(middle, ahead, by);
    const float seen = kind == FOWL_HERON ? 1 : 1 - smoothf(0.6f, 0.95f, pose->legs);
    return with(vec3_add(foot, vec3_scale(left, 0.5f * side * form->legs_apart_m)), seen);
}

static FowlMark mark_of(const Fowl *bird, const FowlPose *pose, Vec3 origin) {
    const FowlForm *form = &FORM[bird->kind];
    const float flies = smoothf(0, 1, pose->legs);
    const float c = cosf(pose->heading_rad), s = sinf(pose->heading_rad);
    const Vec3 level = { c, s, 0 }, left = { -s, c, 0 };
    /* it tips over to reach down; a heron only bends its neck */
    const float tips = bird->kind == FOWL_HERON ? 0.55f : 1.0f;
    const float pitch = pose->pitch_rad + (1 - flies) * (form->stands_pitch_rad -
                                                         tips * pose->reaches);
    const Vec3 ahead = vec3_add(vec3_scale(level, cosf(pitch)), (Vec3){ 0, 0, sinf(pitch) });
    const Vec3 above = vec3_cross(ahead, left);
    const Vec3 up = vec3_sub(vec3_scale(above, cosf(pose->bank_rad)),
                             vec3_scale(left, sinf(pose->bank_rad)));
    const Vec3 lift = { 0, 0, FOWL_BUILD[bird->kind].body_m };
    /* the body goes down as the wings push up, and up as they push down */
    const float bobs = -0.10f * lift.z * pose->beats * cosf(pose->beat_rad);
    const float heron_rises = bird->kind == FOWL_HERON ? 0.10f : 0.28f;
    Vec3 middle = vec3_add(vec3_sub(pose->at, origin), lift);
    middle.z += bobs - heron_rises * lift.z * pose->reaches * (1 - flies);

    const Vec2 sits = vec2_lerp(form->head_sits, form->head_long, pose->neck);
    const Vec2 in_air = vec2_lerp(form->head_flies,
                                  vec2_scale(form->head_long, 0.9f), 0.8f * pose->neck);
    const Vec2 upright = vec2_lerp(sits, in_air, flies);
    const Vec2 head = vec2_lerp(upright, form->head_down, pose->reaches);
    const float look_rad = pose->look_rad * (1 - pose->reaches);
    const Vec3 to = vec3_add(vec3_scale(level, cosf(look_rad)), vec3_scale(left, sinf(look_rad)));
    const Vec3 faces = vec3_norm(vec3_add(to, (Vec3){ 0, 0, -1.6f * pose->reaches +
                                                                0.6f * flies * ahead.z }));
    /* the hand comes after the arm, and is drawn in on the way up */
    const float beat = pose->beats * form->beats_rad;
    const float arm = form->up_rad * pose->open + beat * sinf(pose->beat_rad);
    const float hand = arm + 0.55f * beat * sinf(pose->beat_rad - 0.9f);
    const float drawn_in = 0.45f * pose->beats * fmaxf(cosf(pose->beat_rad), 0);
    const float lags = pose->beats * -cosf(pose->beat_rad);
    return (FowlMark){
        .middle = with(middle, (float)bird->kind),
        .ahead = with(ahead, fowl_own(bird, 0x10u)),
        .up = with(up, fmaxf(pose->flares, 0.25f * flies)),
        .head = with(off_by(middle, level, head), form->neck_m),
        .faces = with(faces, pose->open),
        .wing = { arm, hand, drawn_in, lags },
        .feet = { foot_of(form, pose, bird->kind, middle, level, 1),
                  foot_of(form, pose, bird->kind, middle, level, -1) },
    };
}
