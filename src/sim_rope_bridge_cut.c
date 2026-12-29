/* What parts the ropes of the bridge: her blade, which turns to a rope before her, arrows and fire. */
#include "physics_constants.h"
#include "sim_rope_bridge.h"
#include "triangle.h"

#define HAND_ROPE_J 5.0f /* of a keen blade across it; estimated */
#define FOOT_ROPE_J 14.0f
#define TIE_J 1.0f
#define ARROW_HITS_M 0.035f /* half a rope and half a head */
#define ARROW_LIGHTS_S 2.6f /* until a rope is burnt through */
#define CUTS_WITHIN_M 1.7f
#define CUTS_FROM_M 0.25f
#define CUTS_HIGH_M 1.4f
#define CUTS_AT_M 0.90f
/* The same for a foot rope. Low down the blade has swung to her left: a rope that goes away from her
 * on that side she has to stand nearer to. */
#define CUTS_LOW_AT_M 0.75f
#define CUTS_LOW_SLANT_M 0.14f
#define CUTS_OFF_M 0.12f
#define CUTS_STEP_MPS 1.2f
#define STUB_LINKS 4
#define FACES_LOW_RAD 0.75f /* on guard before a foot rope she turns so far across it */
#define ROPE_UP_M 0.24f
#define STOOPS_LOWER_M 0.28f
#define STANDS_HIGHER_M 0.30f /* a hand rope she cuts almost upright */

static bool blade_crosses(const CutSweep *sweep, Vec3 from, Vec3 to) {
    const Vec3 by = vec3_sub(to, from);
    const Vec3 first[3] = { sweep->from.base, sweep->from.tip, sweep->to.tip };
    const Vec3 last[3] = { sweep->from.base, sweep->to.tip, sweep->to.base };
    Vec2 at;
    return triangle_crossed(from, by, first, &at) || triangle_crossed(from, by, last, &at);
}

/* it has parted so near there that a cut would only take off its end */
static bool is_stub(const RopeBridge *bridge, int32_t rope, int32_t link) {
    for (int32_t i = link - STUB_LINKS; i <= link + STUB_LINKS; i++) {
        if (i >= 0 && i < BRIDGE_LINKS && bridge->parted[rope][i]) {
            return true;
        }
    }
    return false;
}

/* A blade meets a link, or, of the first and the last one, the piece of rope from it to its post. */
static bool blade_meets_link(const RopeBridge *bridge, const CutSweep *sweep, int32_t rope, int32_t link) {
    const Vec3 a = rope_bridge_node_at(bridge, bridge_node(rope, link), 1);
    const Vec3 b = rope_bridge_node_at(bridge, bridge_node(rope, link + 1), 1);
    if (blade_crosses(sweep, a, b)) {
        return true;
    }
    const int32_t bank = link == 0 ? 0 : 1, side = rope == ROPE_FOOT_LEFT || rope == ROPE_HAND_LEFT ? 0 : 1;
    const Vec3 to_post = rope_bridge_to_post(bridge, bank, side);
    return (link == 0 && blade_crosses(sweep, a, vec3_add(a, to_post))) ||
           (link == BRIDGE_LINKS - 1 && blade_crosses(sweep, b, vec3_add(b, to_post)));
}

/* A rope gives way before a blade that is too slow for it, and does not hold it. */
static bool shears(BladeCut *cut, float needs_j) {
    return cut->energy_j - cut->claimed_j > needs_j * (1 + cut->blunt) &&
           cut_claim(cut, needs_j) >= needs_j;
}

static void cut_with_blade(Sim *sim, BladeCut *cut) {
    RopeBridge *bridge = &sim->bridge;
    BridgeWalk *walk = &sim->bridge_walk;
    for (int32_t i = 0; i < cut->count; i++) {
        const CutSweep *sweep = &cut->sweep[i];
        for (int32_t rope = 0; rope < BRIDGE_ROPES; rope++) {
            const float needs_j = rope >= ROPE_HAND_LEFT ? HAND_ROPE_J : FOOT_ROPE_J;
            for (int32_t link = 0; link < BRIDGE_LINKS; link++) {
                if (!walk->has_cut && !is_stub(bridge, rope, link) &&
                    blade_meets_link(bridge, sweep, rope, link) &&
                    shears(cut, needs_j)) {
                    rope_bridge_part(bridge, rope, link);
                    walk->has_cut = true;
                }
            }
        }
        for (int32_t k = 0; k < BRIDGE_STATIONS; k += BRIDGE_TIE_EVERY) {
            for (int32_t side = 0; side < 2; side++) {
                const Vec3 a = rope_bridge_node_at(bridge, bridge_node(ROPE_FOOT_LEFT + side, k), 1);
                const Vec3 b = rope_bridge_node_at(bridge, bridge_node(ROPE_HAND_LEFT + side, k), 1);
                if (!bridge->tie_gone[side][k] && blade_crosses(sweep, a, b) &&
                    shears(cut, TIE_J)) {
                    bridge->tie_gone[side][k] = true;
                }
            }
        }
    }
}

/* how near two straight ways come to each other */
static float apart_m(Vec3 p, Vec3 by_p, Vec3 q, Vec3 by_q) {
    const Vec3 off = vec3_sub(p, q);
    const float a = vec3_dot(by_p, by_p), e = vec3_dot(by_q, by_q), b = vec3_dot(by_p, by_q);
    const float c = vec3_dot(by_p, off), f = vec3_dot(by_q, off), det = a * e - b * b;
    if (a < 1e-9f || e < 1e-9f) {
        return INFINITY;
    }
    float s = det > 1e-9f ? clampf((b * f - c * e) / det, 0, 1) : 0;
    const float t = clampf((b * s + f) / e, 0, 1);
    s = clampf((b * t - c) / a, 0, 1);
    return vec3_len(vec3_sub(vec3_add(p, vec3_scale(by_p, s)), vec3_add(q, vec3_scale(by_q, t))));
}

/* a broad head shears a rope in two; one that burns leaves its oil on it */
static void meet_arrows(Sim *sim) {
    RopeBridge *bridge = &sim->bridge;
    const Arrows *arrows = &sim->arrows;
    for (uint32_t i = 0; i < ARROW_PASSES && i < arrows->passed; i++) {
        const ArrowPass *pass = &arrows->passes[i];
        if (pass->step != sim->clock.step) {
            continue;
        }
        const Vec3 by = vec3_sub(pass->to, pass->from);
        for (int32_t k = 0; k < BRIDGE_ROPES * BRIDGE_LINKS; k++) {
            const int32_t rope = k / BRIDGE_LINKS, link = k % BRIDGE_LINKS;
            const Vec3 a = rope_bridge_node_at(bridge, bridge_node(rope, link), 1);
            const Vec3 b = rope_bridge_node_at(bridge, bridge_node(rope, link + 1), 1);
            if (bridge->parted[rope][link] ||
                apart_m(pass->from, by, a, vec3_sub(b, a)) > ARROW_HITS_M) {
                continue;
            }
            if (pass->burns) {
                bridge->chars[rope][link] = fmaxf(bridge->chars[rope][link], 0.01f);
            } else {
                rope_bridge_part(bridge, rope, link);
            }
            break;
        }
    }
}

static void burn(RopeBridge *bridge, float rain_mm_h) {
    for (int32_t rope = 0; rope < BRIDGE_ROPES; rope++) {
        for (int32_t link = 0; link < BRIDGE_LINKS; link++) {
            float *chars = &bridge->chars[rope][link];
            if (*chars <= 0 || bridge->parted[rope][link] || rain_mm_h > 1) {
                continue;
            }
            *chars += SIM_DT_S / ARROW_LIGHTS_S;
            if (*chars >= 1) {
                *chars = 1;
                rope_bridge_part(bridge, rope, link);
            }
        }
    }
}

typedef struct { /* where a rope crosses the way she looks */
    float far_m, up_m; /* from her feet */
    float slant; /* 1: aslant away from her to the left .. -1: to the right */
    float turned_rad; /* she looks so far to the left of the way it goes away from her */
} RopeAhead;

/* false: it does not, within her reach */
static bool crosses_ahead(const Sim *sim, int32_t rope, RopeAhead *out) {
    const RopeBridge *bridge = &sim->bridge;
    const Vec3 her = sim->world.ents[sim->hero_entity].pos;
    const Vec2 ahead = { cosf(sim->hero.facing_rad), sinf(sim->hero.facing_rad) };
    float nearest_m = CUTS_WITHIN_M;
    for (int32_t link = 0; link < BRIDGE_LINKS; link++) {
        const Vec3 from = vec3_sub(rope_bridge_node_at(bridge, bridge_node(rope, link), 1), her);
        const Vec3 to = vec3_sub(rope_bridge_node_at(bridge, bridge_node(rope, link + 1), 1), her);
        const float a_m = from.y * ahead.x - from.x * ahead.y, b_m = to.y * ahead.x - to.x * ahead.y;
        if (a_m * b_m > 0 || a_m == b_m || is_stub(bridge, rope, link)) {
            continue;
        }
        const Vec3 at = vec3_lerp(from, to, a_m / (a_m - b_m));
        const float far_m = vec2_dot(bridge_on_map(at), ahead);
        if (far_m > CUTS_FROM_M && far_m < nearest_m && at.z > -CUTS_HIGH_M && at.z < CUTS_HIGH_M) {
            nearest_m = far_m;
            const Vec2 by = vec2_norm(bridge_on_map(vec3_sub(to, from)));
            const float goes = vec2_dot(by, ahead) < 0 ? -1 : 1;
            *out = (RopeAhead){ far_m, at.z, 2 * vec2_dot(by, ahead) * (by.y * ahead.x - by.x * ahead.y),
                                 atan2f(goes * (by.x * ahead.y - by.y * ahead.x), goes * vec2_dot(by, ahead)) };
        }
    }
    return nearest_m < CUTS_WITHIN_M;
}

/* A rope before her she cuts straight down, a step nearer or back so that the best of the blade
 * meets it: the hand rope first, and for the foot rope under it she stoops. */
static void turn_to_rope(Sim *sim) {
    HeroSword *sword = &sim->sword;
    BridgeWalk *walk = &sim->bridge_walk;
    /* on guard before a rope she keeps her distance from it, too */
    const float off_m = walk->aims_m > 0 ? walk->aims_m - walk->from_m : 0;
    if (sword->begun || (sword->move == MOVE_GUARD && fabsf(off_m) > CUTS_OFF_M)) {
        const float facing = sim->hero.facing_rad;
        const Vec2 step = vec2_scale((Vec2){ cosf(facing), sinf(facing) }, off_m);
        if (off_m != 0) {
            hero_take_step(&sim->hero, step, CUTS_STEP_MPS);
        }
    }
    if (hero_sword_in_cut(sword)) {
        return;
    }
    walk->has_cut = false;
    walk->aims_m = 0;
    for (int32_t rope = BRIDGE_ROPES - 1; rope >= 0 && walk->aims_m == 0; rope--) {
        RopeAhead at;
        if (!sword->stoops && crosses_ahead(sim, rope, &at)) {
            walk->aims_m = at.far_m;
            walk->from_m = rope >= ROPE_HAND_LEFT ? CUTS_AT_M
                                                    : CUTS_LOW_AT_M - CUTS_LOW_SLANT_M * at.slant;
            sword->stoops = true;
            if (rope < ROPE_HAND_LEFT && sword->move == MOVE_GUARD && vec2_len(sim->hero.key) == 0) {
                sim->hero.facing_rad += copysignf(FACES_LOW_RAD, at.turned_rad) - at.turned_rad;
            }
            sword->lower_m = clampf(ROPE_UP_M - at.up_m, -STANDS_HIGHER_M, STOOPS_LOWER_M);
        }
    }
}

void sim_rope_bridge_struck(Sim *sim) {
    RopeBridge *bridge = &sim->bridge;
    if (!bridge->is_there || sim->hero_entity == SIM_NO_HERO) {
        return;
    }
    if (!sim->duel.runs) {
        cut_with_blade(sim, &sim->sword.cut);
    }
    meet_arrows(sim);
    burn(bridge, sim->rain.rate_mm_h);
    turn_to_rope(sim);
}
