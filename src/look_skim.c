#include "look_skim.h"

#include <math.h>

#include "look_scene.h"
#include "sim.h"

#define STONE_COLS 14
#define STONE_RINGS 7
#define LETTER_M 0.017f
#define SEED 0x5714u
#define HARD_J 6.0f /* the first touch of a good throw */
#define FAINT 0.25f /* the last ones still leave a ring */
#define DROPS_LAST_S 0.7f
#define RING_PUSH 2.2f
#define SLAP_M 0.11f
#define WAKE_M 0.08f
#define WAKE_PUSH 0.12f
#define PLOP_M 0.14f
#define FIELD_AHEAD_M 9.0f
#define SHE_IS_THERE_M 4.0f

static void add_stone(LookScene *look, const StoneShape *shape, Vec3 at, Vec3 up, Vec3 along);
static void collect_touches(LookSkim *out, LookScene *look, const Sim *sim);
static void ring(LookScene *look, const Skim *skim, uint32_t step);
static float strength_of(const SkimTouch *touch);

void look_skim_collect(LookScene *look, const LookFrom *from) {
    const Skim *skim = &from->sim->skim;
    const Vec3 above = { 0, 0, 1 };
    for (int32_t i = 0; i < skim->shore.count; i++) {
        const LooseStone *stone = &skim->shore.near[i];
        add_stone(look, &stone->shape, stone->at, above,
                  (Vec3){ cosf(stone->turn_rad), sinf(stone->turn_rad), 0 });
    }
    if (skim->has_stone) {
        const Skeleton *body = &from->sim->gait.body;
        const Vec3 wrist = skeleton_joint_at(body, JOINT_WRIST + SIDE_RIGHT, from->alpha);
        const Vec3 tip = skeleton_joint_at(body, JOINT_HAND + SIDE_RIGHT, from->alpha);
        add_stone(look, &skim->wanted.shape, skim_pose_hand(body, from->alpha), above,
                  vec3_sub(tip, wrist));
    }
    if (skim->flies) {
        const Vec3 at = vec3_lerp(skim->flight_was, skim->flight.at, from->alpha);
        const float turn = vec3_len(skim->flight.momentum) > 0 ? look->time_s * 60 : 0;
        add_stone(look, &skim->flight.shape, at, skim->flight.up,
                  (Vec3){ cosf(turn), sinf(turn), 0 });
    }
    collect_touches(&look->skim, look, from->sim);
    ring(look, skim, from->sim->clock.step);
}

/* a pebble: an oval, a little longer than broad */
static void add_stone(LookScene *look, const StoneShape *shape, Vec3 at, Vec3 up, Vec3 along) {
    const BodyAxes axes = body_axes_from(vec3_cross(up, along), up);
    const Vec3 middle = vec3_sub(at, look->origin);
    MeshRing rings[STONE_RINGS];
    Vec3 points[STONE_RINGS * STONE_COLS];
    for (int32_t i = 0; i < STONE_RINGS; i++) {
        const float turn = PI_F * (float)i / (STONE_RINGS - 1);
        const float wide_m = shape->radius_m * fmaxf(sqrtf(sinf(turn)), 0.02f);
        rings[i] =
            (MeshRing){ vec3_add(middle, vec3_scale(axes.up, 0.5f * shape->thick_m * cosf(turn))),
                        vec3_scale(axes.fwd, 1.12f * wide_m),
                        vec3_scale(axes.left, 0.9f * wide_m) };
    }
    mesh_net_round(rings, STONE_RINGS, STONE_COLS, points);
    const MeshNet net = { points, STONE_COLS, STONE_RINGS, true, THING_STONE, SEED };
    mesh_add_net(&look->things, &net);
    mesh_add_letters(&look->things, &net, (Vec2){ LETTER_M * 0.6f, LETTER_M });
}

static void collect_touches(LookSkim *out, LookScene *look, const Sim *sim) {
    const Skim *skim = &sim->skim;
    out->count = 0;
    for (int32_t i = 0; i < SKIM_TOUCHES && (uint32_t)i < skim->touched; i++) {
        const SkimTouch *touch = &skim->touches[i];
        const float age_s = (float)(sim->clock.step - touch->step) * SIM_DT_S - look->back_s;
        if (age_s < 0 || age_s > DROPS_LAST_S) {
            continue;
        }
        const Vec3 at = vec3_sub(touch->at, look->origin);
        out->touch[out->count] = (Vec4){ at.x, at.y, age_s, strength_of(touch) };
        out->way[out->count++] = (Vec4){ touch->mps.x, touch->mps.y, at.z, touch->sank };
    }
}

/* The field of waves is 12.8 m wide: while a stone is on its way, and until its rings are gone, it
 * lies over the way of the stone and not round her. */
static void ring(LookScene *look, const Skim *skim, uint32_t step) {
    if (look->rings.is_new) {
        look->skim.rung = skim->touched;
    }
    const SkimTouch *last = &skim->touches[(skim->touched - 1) % SKIM_TOUCHES];
    const bool has_rings =
        skim->touched > 0 && (float)(step - last->step) * SIM_DT_S < SKIM_RINGS_LAST_S;
    if (skim->flies || has_rings) {
        const Vec2 her = look->rings.centre;
        if (vec2_len(vec2_sub(her, skim->thrown_from)) < SHE_IS_THERE_M) {
            look->rings.centre = vec2_add(skim->thrown_from, vec2_scale(skim->way, FIELD_AHEAD_M));
        }
    }
    if (skim->flies && skim->flight.is_wet) { /* at last it glides: a wake of small ones */
        look_rings_drop(&look->rings, (Vec2){ skim->flight.at.x, skim->flight.at.y }, WAKE_M,
                        WAKE_PUSH);
    }
    for (; look->skim.rung != skim->touched; look->skim.rung++) {
        const SkimTouch *touch = &skim->touches[look->skim.rung % SKIM_TOUCHES];
        look_rings_drop(&look->rings, (Vec2){ touch->at.x, touch->at.y },
                        touch->sank ? PLOP_M : SLAP_M, RING_PUSH * strength_of(touch));
    }
}

static float strength_of(const SkimTouch *touch) {
    return clampf(sqrtf(touch->energy_j / HARD_J), FAINT, 1.6f);
}
