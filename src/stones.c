#include "stones.h"

#include "fnv.h"
#include "physics_constants.h"

#define STONE_MASS_KG 1.4f /* granite, 2700 kg/m^3 */
/* two metre-sized granite spheres meeting at 1.5 m/s: 0.83 (Durda and others, Icarus 211, 2011) */
#define STONE_RESTITUTION 0.83f
#define STONE_FRICTION 0.65f
#define HAND_HEIGHT_M 1.5f  /* above the thrower's feet */
#define HAND_GAP_M 0.01f    /* between the thrower and the stone when it leaves the hand */
#define THROW_MIN_MPS 4.0f  /* a tap: a toss of about 3 m */
#define THROW_MAX_MPS 12.0f /* a hard throw of a stone this heavy: about 16 m */
#define FULL_CHARGE_S 1.0f
#define SIN_45 0.70710678f

static FigureBox stone_box(const Bodies *bodies, BodyId id, float alpha);
static int32_t stones_lying(const Stones *s);

bool stones_add(Stones *s, Bodies *bodies, Vec3 from, Vec3 vel_mps) {
    BodyId *slot = &s->ids[s->thrown % STONES_MAX];
    BodySpawn stone = body_spawn_sphere(from, STONE_RADIUS_M, STONE_MASS_KG);
    stone.vel_mps = vel_mps;
    stone.restitution = STONE_RESTITUTION;
    stone.friction = STONE_FRICTION;
    if (s->thrown >= STONES_MAX) {
        bodies_remove(bodies, *slot);
    }
    BodyId id = bodies_add(bodies, &stone);
    if (id != BODY_NONE) {
        *slot = id;
        s->thrown++;
    }
    return id != BODY_NONE;
}

void stones_throw(Stones *s, const StoneThrow *how, Bodies *bodies, const Colliders *colliders) {
    const Entity *thrower = how->thrower;
    float charge = clampf(how->charge_s / FULL_CHARGE_S, 0, 1);
    float each_way_mps = lerpf(THROW_MIN_MPS, THROW_MAX_MPS, charge) * SIN_45;
    float arm_m = thrower->radius_m + STONE_RADIUS_M + HAND_GAP_M;
    ShapePath reach = { { thrower->pos.x, thrower->pos.y, thrower->pos.z + HAND_HEIGHT_M },
                        { how->aim.x * arm_m, how->aim.y * arm_m, 0 },
                        STONE_RADIUS_M };
    ColliderHit in_the_way;
    float share = colliders_sweep(colliders, &reach, 0, &in_the_way) ? in_the_way.share : 1;
    Vec3 hand = vec3_add(reach.from, vec3_scale(reach.by, share));
    Vec3 vel_mps = { how->aim.x * each_way_mps, how->aim.y * each_way_mps, each_way_mps };
    stones_add(s, bodies, hand, vec3_add(vel_mps, thrower->vel));
}

uint32_t stones_hash(const Stones *s) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &s->thrown, sizeof s->thrown);
    return fnv1a_bytes(hash, s->ids, (size_t)stones_lying(s) * sizeof *s->ids);
}

void stones_draw_topdown(const Stones *s, const Bodies *bodies, const ViewFrame *frame,
                         ViewOut *out) {
    for (int32_t i = 0; i < stones_lying(s); i++) {
        draw_figure_box(&out->fine, frame, stone_box(bodies, s->ids[i], frame->alpha));
    }
}

void stones_draw_side(const Stones *s, const Bodies *bodies, const ViewFrame *frame, ViewOut *out) {
    for (int32_t i = 0; i < stones_lying(s); i++) {
        draw_figure_box_in_slab(&out->fine, frame, stone_box(bodies, s->ids[i], frame->alpha));
    }
}

static int32_t stones_lying(const Stones *s) {
    return s->thrown < STONES_MAX ? s->thrown : STONES_MAX;
}

static FigureBox stone_box(const Bodies *bodies, BodyId id, float alpha) {
    Vec3 feet = bodies_pos_at(bodies, id, alpha);
    feet.z -= STONE_RADIUS_M;
    return (FigureBox){ feet, STONE_RADIUS_M, 2 * STONE_RADIUS_M, 1, 0, FIGURE_STONE };
}
