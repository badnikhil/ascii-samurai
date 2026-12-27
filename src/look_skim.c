#include "look_skim.h"

#include <math.h>
#include <string.h>

#include "look_scene.h"
#include "sim.h"

#define STONE_COLS 14
#define STONE_RINGS 7
#define STONE_VERTICES ((STONE_COLS + 1) * STONE_RINGS)
#define STONE_INDICES (STONE_COLS * (STONE_RINGS - 1) * 6)
#define STONE_LETTERS 512 /* the largest has some 400 */
#define LETTER_M 0.017f
#define SEED 0x5714u
#define HARD_J 6.0f /* the first touch of a good throw */
#define FAINT 0.25f /* the last ones still leave a ring */
#define DROPS_LAST_S 0.8f
#define RING_PUSH 5.0f
#define SLAP_M 0.11f
#define WAKE_M 0.08f
#define WAKE_PUSH 0.12f
#define PLOP_M 0.14f
#define FIELD_AHEAD_M 9.0f
#define SHE_IS_THERE_M 4.0f

static void build_shore(LookSkim *out, const LooseStones *shore, Vec3 origin);
static void add_stone(SolidMesh *mesh, const StoneShape *shape, Vec3 middle, Vec3 up, Vec3 along);
static void collect_trail(LookScene *look, const LookFrom *from, Vec3 at);
static void collect_touches(LookSkim *out, LookScene *look, const Sim *sim);
static void ring(LookScene *look, const Skim *skim, uint32_t step);
static float strength_of(const SkimTouch *touch);
static float turned_rad(const Skim *skim, float alpha);

bool look_skim_init(LookSkim *skim) {
    return mesh_init(&skim->shore, SHORE_STONES * STONE_VERTICES, SHORE_STONES * STONE_INDICES,
                     SHORE_STONES * STONE_LETTERS);
}

void look_skim_shutdown(LookSkim *skim) {
    mesh_shutdown(&skim->shore);
}

void look_skim_collect(LookScene *look, const LookFrom *from) {
    const Skim *skim = &from->sim->skim;
    const Vec3 above = { 0, 0, 1 };
    build_shore(&look->skim, &skim->shore, look->origin);
    if (skim->has_stone) {
        const Skeleton *body = &from->sim->gait.body;
        const Vec3 wrist = skeleton_joint_at(body, JOINT_WRIST + SIDE_RIGHT, from->alpha);
        const Vec3 tip = skeleton_joint_at(body, JOINT_HAND + SIDE_RIGHT, from->alpha);
        const Vec3 hand = vec3_sub(skim_pose_hand(body, from->alpha), look->origin);
        add_stone(&look->things, &skim->wanted.shape, hand, above, vec3_sub(tip, wrist));
    }
    if (skim->flies) {
        const Vec3 at = vec3_lerp(skim->flight_was, skim->flight.at, from->alpha);
        const float turn = turned_rad(skim, from->alpha);
        collect_trail(look, from, at);
        add_stone(&look->things, &skim->flight.shape, vec3_sub(at, look->origin), skim->flight.up,
                  (Vec3){ cosf(turn), sinf(turn), 0 });
    }
    look->skim.trail_count = skim->flies ? look->skim.trail_count : 0;
    collect_touches(&look->skim, look, from->sim);
    ring(look, skim, from->sim->clock.step);
}

static void build_shore(LookSkim *out, const LooseStones *shore, Vec3 origin) {
    const size_t size = (size_t)shore->count * sizeof shore->near[0];
    if (out->built_count == shore->count && memcmp(out->built, shore->near, size) == 0) {
        return;
    }
    memcpy(out->built, shore->near, size);
    out->built_count = shore->count;
    out->shore_from = origin;
    static uint32_t made; /* of all LookSkims, or the card would take one for the other */
    out->shore_made = ++made;
    mesh_clear(&out->shore);
    for (int32_t i = 0; i < shore->count; i++) {
        const LooseStone *stone = &shore->near[i];
        add_stone(&out->shore, &stone->shape, vec3_sub(stone->at, origin), (Vec3){ 0, 0, 1 },
                  (Vec3){ cosf(stone->turn_rad), sinf(stone->turn_rad), 0 });
    }
}

/* how far it has turned round itself since it left her hand */
static float turned_rad(const Skim *skim, float alpha) {
    const StoneShape *shape = &skim->flight.shape;
    const float inertia = 0.5f * shape->mass_kg * shape->radius_m * shape->radius_m;
    const float spin_radps = vec3_len(skim->flight.momentum) / inertia;
    return remainderf(spin_radps * (skim->flown_s + (alpha - 1) * SIM_DT_S), TAU_F);
}

/* It is wet and not quite flat: once in each turn it throws the moon at whoever looks. */
static void collect_trail(LookScene *look, const LookFrom *from, Vec3 at) {
    const Skim *skim = &from->sim->skim;
    LookSkim *out = &look->skim;
    const uint32_t step = from->sim->clock.step;
    if (skim->flown_s <= SIM_DT_S) {
        out->been_count = 0;
    }
    if (out->been_step != step) {
        out->been_step = step;
        out->been[out->been_count++ % SKIM_TRAIL] = skim->flight_was;
    }
    const float glint = powf(0.5f + 0.5f * cosf(turned_rad(skim, from->alpha)), 6);
    const Vec3 now = vec3_sub(at, look->origin);
    out->trail[0] = (Vec4){ now.x, now.y, now.z, glint };
    out->trail_count = 1;
    for (uint32_t i = 1; i < SKIM_TRAIL && i < out->been_count; i++) {
        const Vec3 was = vec3_sub(out->been[(out->been_count - 1 - i) % SKIM_TRAIL], look->origin);
        out->trail[out->trail_count++] = (Vec4){ was.x, was.y, was.z, (float)i / SKIM_TRAIL };
    }
}

/* a pebble: an oval, a little longer than broad */
static void add_stone(SolidMesh *mesh, const StoneShape *shape, Vec3 middle, Vec3 up, Vec3 along) {
    const BodyAxes axes = body_axes_from(vec3_cross(up, along), up);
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
    mesh_add_net(mesh, &net);
    mesh_add_letters(mesh, &net, (Vec2){ LETTER_M * 0.6f, LETTER_M });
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
