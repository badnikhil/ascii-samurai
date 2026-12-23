#include "hero.h"

#include <math.h>

#include "fnv.h"
#include "physics_constants.h"

/* The first 63 % of a change take this long, when the ground holds. Her legs need longer to work up
 * to a run than to a walk; to turn and to brake they need no more than for a walk. */
#define WALK_EASE_S 0.25f
#define RUN_EASE_S 0.6f
/* With no key held she slows down by this much and by her speed over STOP_EASE_S. */
#define STOP_MPS2 3.0f
#define STOP_EASE_S 1.0f
/* Faster than this she cannot turn on the spot: she pushes at most at a right angle to her way, so
 * that turning about becomes a bow. */
#define SPOT_TURN_MPS 1.5f
#define TURN_MAX_RADPS 7.0f
#define TURN_EASE_S 0.1f
#define TURN_TIE_RAD 1e-3f
/* Tobler's hiking function: exp(-3.5 |slope + 0.05|) */
#define TOBLER_STEEPNESS 3.5f
#define TOBLER_FASTEST_SLOPE (-0.05f)
#define ON_TERRAIN_M 0.01f /* higher above it than this she stands on something, which is level */
#define FELT_SHIFT_M 1e-3f /* being moved by less than this alone is not felt */
#define HERO_RESTITUTION 0.1f /* flesh and cloth hardly throw a stone back; not measured */
#define HERO_FRICTION 0.5f

typedef struct { /* how a gap closes: by `rate` a second and by itself over `ease_s`, but no faster
                    than `most` a second */
    float rate, ease_s, most;
} Closing;

typedef struct { /* the ground under her */
    Vec2 slope;  /* rise over run to the east and to the north */
    Vec2 pull;   /* what gravity does to her sideways without friction, m/s^2 */
    float grip_mps2;
} Foothold;

static Foothold foothold_at(const Entity *body, const HeroFooting *footing);
static Vec2 velocity_wanted(Hero *hero, const Input *in, Vec2 slope, float dt_s);
static float pace_wanted(Hero *hero, const Input *in, float dt_s);
static Vec2 pushed(Vec2 vel, Vec2 wanted, const Foothold *foothold, float dt_s);
static Closing closing(Vec2 aim, Vec2 missing, float most);
static Vec2 steered(Vec2 vel, Vec2 wanted);
static float left_of(float gap, Closing how, float dt_s);
static void turn(Hero *hero, Vec2 vel, Vec2 wanted, float dt_s);
static Vec2 at_most(Vec2 v, float limit);
static Vec3 body_at(const Entity *hero, Vec3 feet);

void hero_init(Hero *hero) {
    *hero = (Hero){ .pace = { HERO_WALK_MPS, HERO_RUN_MPS, HERO_SPRINT_MPS } };
}

void hero_stand_still(Hero *hero) {
    *hero = (Hero){ .pace = hero->pace,
                    .facing_rad = hero->facing_rad,
                    .heading_rad = hero->facing_rad };
}

void hero_step_control(Hero *hero, Entity *body, const Input *in, const HeroFooting *footing,
                       float dt_s) {
    const Foothold foothold = foothold_at(body, footing);
    const Vec2 wanted = velocity_wanted(hero, in, foothold.slope, dt_s);
    hero->turn_radps = 0;
    if (body->grounded) {
        const Vec2 vel = pushed((Vec2){ body->vel.x, body->vel.y }, wanted, &foothold, dt_s);
        turn(hero, vel, wanted, dt_s);
        body->vel.x = vel.x;
        body->vel.y = vel.y;
    }
    entity_stop_at_edge(body, footing->terrain);
    if (in->pressed[ACT_JUMP]) {
        entity_jump(body);
    }
}

/* a wall or a blow changes her speed at once, but nobody leans into that */
void hero_note_motion(Hero *hero, const Entity *body, float dt_s) {
    const Vec2 vel_mps = { body->vel.x, body->vel.y };
    const Vec2 change = vec2_sub(vel_mps, hero->vel_mps);
    hero->accel_mps2 = at_most(vec2_scale(change, 1 / dt_s), GRAVITY_MPS2);
    hero->vel_mps = vel_mps;
}

HeroMotion hero_motion(const Hero *hero, const Entity *body) {
    return (HeroMotion){ .pos = body->pos,
                         .vel = body->vel,
                         .facing_rad = hero->facing_rad,
                         .grounded = body->grounded,
                         .accel_mps2 = hero->accel_mps2,
                         .heading_rad = hero->heading_rad,
                         .turn_radps = hero->turn_radps };
}

uint32_t hero_hash(const Hero *hero) {
    const float state[] = { hero->pace.walk_mps, hero->pace.run_mps, hero->pace.sprint_mps,
                            hero->run_held_s,    hero->vel_mps.x,    hero->vel_mps.y,
                            hero->accel_mps2.x,  hero->accel_mps2.y, hero->facing_rad,
                            hero->heading_rad,   hero->turn_radps };
    return fnv1a_bytes(FNV1A_OFFSET_BASIS, state, sizeof state);
}

float hero_slope_factor(float slope) {
    return expf(-TOBLER_STEEPNESS *
                (fabsf(slope - TOBLER_FASTEST_SLOPE) - fabsf(TOBLER_FASTEST_SLOPE)));
}

static Foothold foothold_at(const Entity *body, const HeroFooting *footing) {
    const TerrainSample ground = terrain_sample(footing->terrain, body->pos.x, body->pos.y);
    const bool on_terrain = body->pos.z <= (float)ground.height_m + ON_TERRAIN_M;
    const Vec2 slope = on_terrain ? (Vec2){ ground.slope_x, ground.slope_y } : (Vec2){ 0, 0 };
    const SurfaceQuery *q = footing->surface;
    const float friction = q->materials[surface_material_at(q, body->pos.x, body->pos.y)].friction;
    const float upright_sq = 1 / (1 + vec2_dot(slope, slope)); /* cos^2 of the slope's angle */
    return (Foothold){ slope, vec2_scale(slope, -GRAVITY_MPS2 * upright_sq),
                       friction * GRAVITY_MPS2 * sqrtf(upright_sq) };
}

static Vec2 velocity_wanted(Hero *hero, const Input *in, Vec2 slope, float dt_s) {
    const Vec2 way = vec2_norm(in->move);
    const float full = fminf(vec2_len(in->move), 1); /* a stick pushed half way: half the pace */
    const float pace_mps = pace_wanted(hero, in, dt_s);
    return vec2_scale(way, full * pace_mps * hero_slope_factor(vec2_dot(slope, way)));
}

static float pace_wanted(Hero *hero, const Input *in, float dt_s) {
    const HeroPace *pace = &hero->pace;
    const bool runs = in->held[ACT_RUN] && vec2_dot(in->move, in->move) > 0;
    if (!runs) {
        hero->run_held_s = 0;
        return pace->walk_mps;
    }
    hero->run_held_s = fminf(hero->run_held_s + dt_s, HERO_SPRINT_AFTER_S);
    return hero->run_held_s < HERO_SPRINT_AFTER_S ? pace->run_mps
                                                  : fmaxf(pace->run_mps, pace->sprint_mps);
}

/* Her feet have to hold her on the slope and to change her speed, both out of the same grip. Where
 * that is not enough she gets what is left; where it does not even hold her she slides. */
static Vec2 pushed(Vec2 vel, Vec2 wanted, const Foothold *foothold, float dt_s) {
    const Vec2 aim = steered(vel, wanted), slope = foothold->slope;
    const Vec2 missing = vec2_sub(aim, vel);
    const float gap = vec2_len(missing);
    const float left = left_of(gap, closing(aim, missing, foothold->grip_mps2), dt_s);
    const Vec2 next = gap > 0 ? vec2_sub(aim, vec2_scale(missing, left / gap)) : aim;
    const Vec2 push = vec2_sub(vec2_scale(vec2_sub(next, vel), 1 / dt_s), foothold->pull);
    const float rise = vec2_dot(slope, push); /* the push lies along the ground, so it has one */
    const float effort = sqrtf(vec2_dot(push, push) + rise * rise);
    if (effort <= foothold->grip_mps2) {
        return next;
    }
    const float lacking = 1 - foothold->grip_mps2 / effort;
    return vec2_sub(next, vec2_scale(push, lacking * dt_s));
}

/* `missing` keeps its direction while it closes, so all this holds for the whole way */
static Closing closing(Vec2 aim, Vec2 missing, float most) {
    const float speed_mps = vec2_len(aim), gap = vec2_len(missing);
    if (speed_mps == 0 || gap == 0) {
        return (Closing){ STOP_MPS2, STOP_EASE_S, most };
    }
    const float gait = (speed_mps - HERO_WALK_MPS) / (HERO_RUN_MPS - HERO_WALK_MPS);
    const float speeds_up = fmaxf(vec2_dot(missing, aim) / (gap * speed_mps), 0);
    const float part = clampf(gait, 0, 1) * speeds_up;
    return (Closing){ 0, lerpf(WALK_EASE_S, RUN_EASE_S, part), most };
}

/* the velocity to push for, on the way to the wanted one; straight about she turns left */
static Vec2 steered(Vec2 vel, Vec2 wanted) {
    const float speed_mps = vec2_len(vel);
    if (speed_mps <= SPOT_TURN_MPS || vec2_dot(vel, wanted) >= 0) {
        return wanted;
    }
    const float left = vel.x * wanted.y - vel.y * wanted.x;
    const float tie = -TURN_TIE_RAD * speed_mps * vec2_len(wanted);
    const float side = (left >= tie ? 1.0f : -1.0f) * vec2_len(wanted) / speed_mps;
    return (Vec2){ -vel.y * side, vel.x * side };
}

/* What is left of a gap after dt_s, solved exactly, so that a step may be cut into any parts: first
 * evenly at the most there is, then d' = -(rate + d / ease_s). */
static float left_of(float gap, Closing how, float dt_s) {
    const float eases_from = fmaxf((how.most - how.rate) * how.ease_s, 0);
    if (gap > eases_from) {
        const float evenly_s = fminf((gap - eases_from) / how.most, dt_s);
        gap -= how.most * evenly_s;
        dt_s -= evenly_s;
    }
    const float beyond = how.rate * how.ease_s;
    return fmaxf((gap + beyond) * expf(-dt_s / how.ease_s) - beyond, 0);
}

/* At speed she faces the way she goes. When she is slow she turns to where the keys point, while
 * her feet already go there; without a key she ends the turn she is in. */
static void turn(Hero *hero, Vec2 vel, Vec2 wanted, float dt_s) {
    const Vec2 face = vec2_len(vel) > SPOT_TURN_MPS ? vel : wanted;
    if (vec2_dot(face, face) > 0) {
        hero->facing_rad = atan2f(face.y, face.x);
    }
    float gap_rad = remainderf(hero->facing_rad - hero->heading_rad, TAU_F);
    gap_rad += gap_rad < TURN_TIE_RAD - PI_F ? TAU_F : 0; /* straight about: to the left */
    const Closing how = { 0, TURN_EASE_S, TURN_MAX_RADPS };
    const float by_rad = copysignf(fabsf(gap_rad) - left_of(fabsf(gap_rad), how, dt_s), gap_rad);
    hero->heading_rad = remainderf(hero->heading_rad + by_rad, TAU_F);
    hero->turn_radps = by_rad / dt_s;
}

static Vec2 at_most(Vec2 v, float limit) {
    const float len = vec2_len(v);
    return len > limit ? vec2_scale(v, limit / len) : v;
}

BodyId hero_body_add(Bodies *bodies, const Entity *hero) {
    BodySpawn body = { .pos = body_at(hero, hero->pos),
                       .radius_m = hero->radius_m,
                       .height_m = hero->height_m,
                       .mass_kg = HERO_MASS_KG,
                       .restitution = HERO_RESTITUTION,
                       .friction = HERO_FRICTION,
                       .kinematic = true };
    return bodies_add(bodies, &body);
}

void hero_body_carry(Bodies *bodies, BodyId id, const Entity *hero, float dt_s) {
    bodies_carry(bodies, id, body_at(hero, hero->prev), body_at(hero, hero->pos), dt_s);
}

void hero_body_feel(const Bodies *bodies, BodyId id, Entity *hero, const Entity *before,
                    const EntitySurroundings *around, float dt_s) {
    const Vec3 at = bodies_pos_at(bodies, id, 1);
    const Vec2 went = { (hero->pos.x - hero->prev.x) / dt_s, (hero->pos.y - hero->prev.y) / dt_s };
    const Vec2 leaves = { bodies->vel_x[id], bodies->vel_y[id] };
    const Vec2 shift = { at.x - hero->pos.x, at.y - hero->pos.y };
    if (leaves.x == went.x && leaves.y == went.y && vec2_len(shift) < FELT_SHIFT_M) {
        return;
    }
    const Vec2 goes = { (at.x - before->pos.x) / dt_s, (at.y - before->pos.y) / dt_s };
    *hero = *before;
    hero->vel.x = goes.x;
    hero->vel.y = goes.y;
    entity_step(hero, around, dt_s);
    hero->vel.x += leaves.x - goes.x;
    hero->vel.y += leaves.y - goes.y;
}

static Vec3 body_at(const Entity *hero, Vec3 feet) {
    return (Vec3){ feet.x, feet.y, feet.z + hero->radius_m };
}
