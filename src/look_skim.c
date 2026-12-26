#include "look_skim.h"

#include <math.h>

#include "look_scene.h"
#include "moon.h"
#include "sim.h"

#define STONE_COLS 14
#define STONE_RINGS 7
#define LETTER_M 0.017f
#define SEED 0x5714u
#define HARD_J 6.0f /* the first touch of a good throw */
#define FAINT 0.12f /* the last ones still leave a ring */
#define NEAR_M 9.0f /* the moon is in the water that is so near to her */

static void add_stone(LookScene *look, const StoneShape *shape, Vec3 at, Vec3 up, Vec3 along);
static void collect_touches(LookSkim *out, const LookScene *look, const Sim *sim);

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

static void collect_touches(LookSkim *out, const LookScene *look, const Sim *sim) {
    const Skim *skim = &sim->skim;
    out->count = 0;
    for (int32_t i = 0; i < SKIM_TOUCHES && (uint32_t)i < skim->touched; i++) {
        const SkimTouch *touch = &skim->touches[i];
        const float age_s = (float)(sim->clock.step - touch->step) * SIM_DT_S - look->back_s;
        if (age_s < 0 || age_s > SKIM_RINGS_LAST_S) {
            continue;
        }
        const Vec3 at = vec3_sub(touch->at, look->origin);
        const float strong = clampf(sqrtf(touch->energy_j / HARD_J), FAINT, 1.6f);
        out->touch[out->count] = (Vec4){ at.x, at.y, age_s, strong };
        out->way[out->count++] = (Vec4){ touch->mps.x, touch->mps.y, at.z, touch->sank };
    }
    const float lit = moon_illuminated_fraction(sim->sky.moon_phase_rad);
    const bool is_by =
        look->has_fresh &&
        look_land_has_water_within(&look->land, (Vec2){ look->her.x, look->her.y }, NEAR_M);
    out->moon =
        is_by ? lit * clampf(12 * sim->sky.moon_dir.z, 0, 1) * (1 - 0.6f * look->light.day) : 0;
}
