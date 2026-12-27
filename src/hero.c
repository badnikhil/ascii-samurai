#include "hero.h"

#include <math.h>

#include "fall_force.h"
#include "fnv.h"
#include "hero_about.h"
#include "physics_constants.h"

/* The first 63 % of a change take this long, when the ground holds. Her legs need longer to work up
 * to a run than to a walk; to turn and to brake they need no more than for a walk. */
#define WALK_EASE_S 0.25f
#define RUN_EASE_S 0.6f
/* With no key held she slows down by this much and by her speed over STOP_EASE_S. */
#define STOP_MPS2 3.0f
#define STOP_EASE_S 1.0f
/* A key let go before she has come this far, with the way she needs to stop, still counts: nobody
 * walks by centimetres. */
#define STEP_M 0.25f
#define STEP_BEHIND_COS (-0.38f) /* but behind her, past 112 degrees, it only turns her */
#define BLOCKED_MPS 1e-3f
#define SPRINT_TAP_S 0.35f /* between two presses of the run key */
/* Turning about at a run: she brakes down to BOW_MPS, then swings aside with SWING_MPS in mind
 * until she goes the other way. Together a bow of about 1.4 m. */
#define BOW_MPS 3.0f
#define SWING_MPS 4.0f
#define BOW_SIDE_SIN 0.35f /* off straight about by more than 20 degrees: the side is given */
#define FACE_KEY_MPS 1.5f  /* slower than this she faces the key's way, not her own */
#define TURN_MAX_RADPS 7.0f
#define TURN_EASE_S 0.1f
#define TURN_TIE_RAD 1e-3f
/* Tobler's hiking function: exp(-3.5 |slope + 0.05|) */
#define TOBLER_STEEPNESS 3.5f
#define TOBLER_FASTEST_SLOPE (-0.05f)
/* Up stairs of 0.58 people walk 0.5 m a second over the ground (Fruin 1971): walking at 1.35 m/s
 * they climb 0.46 m a second on top of that. Who runs climbs faster in the same measure, 1.5 m/s,
 * which is what the fit do in a stair test (Margaria 1966). */
#define CLIMB_OF_PACE (0.46f / HERO_WALK_MPS)
#define STEPS_FELT_M 0.36f /* each way: together a step of hers */
/* Walking through light brush takes 1.2 times the work of a road, through heavy brush 1.5 times
 * (Pandolf, Givoni and Goldman 1977). Taken for grass of 0.4 and 1 m. */
#define GRASS_WORK_PER_M 0.5f
/* She feels the ground over the length of a step, not in one point: the slope of the terrain jumps
 * at every post, and she would climb the one side of it and slide down the other for ever. */
#define FOOTING_M 0.25f /* each way */
#define CLIMBS                                                                        \
    0.96f /* she tries no slope steeper than this part of the steepest that holds her \
           */
/* Held up: she makes no more than this part of the speed she wants ... */
#define FREE_SHARE 0.7f
#define HELD_MPS 0.5f /* ... and is slower than this */
#define STRIVE_EASE_S 0.2f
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
    Vec2 ahead;        /* the slope a step ahead of her, on the way of the keys */
    float holds;       /* the steepest slope that does */
    float pace_factor; /* what the grass leaves of her pace */
} Foothold;

static Foothold foothold_at(const Entity *body, const HeroFooting *footing, Vec2 way);
static float steps_along(const Entity *body, const HeroFooting *footing, Vec2 way);
static float floor_at(const Entity *body, const HeroFooting *footing, Vec2 at);
static bool is_on_terrain(const Terrain *t, Vec3 pos);
static Vec2 slope_felt(const Terrain *t, Vec2 at);
static Vec2 velocity_wanted(Vec2 move, float pace_mps, const Foothold *foothold);
static Vec2 along_the_rock(Vec2 move, const Foothold *foothold);
static Vec2 without(Vec2 move, Vec2 into);
static Vec2 way_wanted(Hero *hero, const Input *in);
static bool is_behind(const Hero *hero, Vec2 way);
static float pace_wanted(Hero *hero, const Input *in, float dt_s);
static Vec2 pushed(Vec2 vel, Vec2 aim, const Foothold *foothold, float dt_s);
static Closing closing(Vec2 aim, Vec2 missing, float most);
static Vec2 steered(Hero *hero, Vec2 vel, Vec2 wanted);
static Vec2 side_of_bow(const Hero *hero, Vec2 vel, Vec2 key);
static float left_of(float gap, Closing how, float dt_s);
static void turn(Hero *hero, Vec2 vel, Vec2 wanted, float dt_s);
static Vec2 held_up(const Hero *hero, bool grounded);
static Vec2 at_most(Vec2 v, float limit);
static Vec3 body_at(const Entity *hero, Vec3 feet);

void hero_init(Hero *hero) {
    *hero = (Hero){ .pace = { HERO_WALK_MPS, HERO_RUN_MPS, HERO_SPRINT_MPS, 0 } };
}

void hero_stand_still(Hero *hero) {
    *hero = (Hero){ .pace = hero->pace,
                    .facing_rad = hero->facing_rad,
                    .heading_rad = hero->facing_rad,
                    .bow_to = hero->bow_to };
}

void hero_take_step(Hero *hero, Vec2 way, float pace_mps) {
    hero->called = way;
    hero->step_mps = pace_mps;
}

void hero_keep_off(Hero *hero, Vec2 into) {
    hero->kept_off = into;
}

void hero_step_control(Hero *hero, Entity *body, const Input *in, const HeroFooting *footing) {
    const float dt_s = footing->dt_s;
    const Vec2 move = way_wanted(hero, in);
    const Foothold foothold = foothold_at(body, footing, vec2_norm(move));
    const float dry_mps = pace_wanted(hero, in, dt_s);
    /* up a stream she meets more water, down it less */
    const float met_mps = fmaxf(dry_mps - vec2_dot(footing->stream_mps, vec2_norm(move)), 0);
    const float pace_mps = dry_mps * fall_pace_factor(met_mps, footing->water_m, footing->load_n);
    body->step_m = HERO_STEP_M;
    body->climb_mps = CLIMB_OF_PACE * fmaxf(pace_mps, hero->pace.walk_mps);
    const Vec2 free = without(along_the_rock(move, &foothold), hero->kept_off);
    const Vec2 wanted = velocity_wanted(free, pace_mps, &foothold);
    hero->kept_off = (Vec2){ 0, 0 };
    hero->wants_mps = velocity_wanted(move, pace_mps, &foothold);
    hero->turn_radps = 0;
    if (body->grounded) {
        const Vec2 had = { body->vel.x, body->vel.y };
        const Vec2 vel = pushed(had, steered(hero, had, wanted), &foothold, dt_s);
        turn(hero, vel, hero->wants_mps, dt_s);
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
    const float speed_mps = vec2_len(vel_mps);
    hero->walked_m = speed_mps > 0 ? hero->walked_m + speed_mps * dt_s : 0;
    hero->strives =
        vec2_lerp(hero->strives, held_up(hero, body->grounded), 1 - expf(-dt_s / STRIVE_EASE_S));
}

/* What she is held back by just now, of length 0 to 1. Who only sets out is on the way to the
 * speed she wants; who is held neither has it nor comes nearer to it. */
static Vec2 held_up(const Hero *hero, bool grounded) {
    const float wants_mps = vec2_len(hero->wants_mps), speed_mps = vec2_len(hero->vel_mps);
    if (!grounded || wants_mps == 0) {
        return (Vec2){ 0, 0 };
    }
    const Vec2 way = vec2_scale(hero->wants_mps, 1 / wants_mps);
    const Vec2 soon = vec2_add(hero->vel_mps, vec2_scale(hero->accel_mps2, RUN_EASE_S));
    const float has = clampf(vec2_dot(soon, way) / (FREE_SHARE * wants_mps), 0, 1);
    return vec2_scale(way, (1 - has) * fmaxf(1 - speed_mps / HELD_MPS, 0));
}

HeroMotion hero_motion(const Hero *hero, const Entity *body) {
    return (HeroMotion){ .pos = body->pos,
                         .vel = body->vel,
                         .facing_rad = hero->facing_rad,
                         .grounded = body->grounded,
                         .accel_mps2 = hero->accel_mps2,
                         .heading_rad = hero->heading_rad,
                         .turn_radps = hero->turn_radps,
                         .strives = hero->strives };
}

uint32_t hero_hash(const Hero *hero) {
    const float state[] = { hero->pace.walk_mps, hero->pace.run_mps, hero->pace.sprint_mps,
                            hero->run_again_s,   hero->key.x,        hero->key.y,
                            hero->step_to.x,     hero->step_to.y,    hero->step_m,
                            hero->step_mps,      hero->walked_m,     hero->bow_to.x,
                            hero->bow_to.y,      hero->vel_mps.x,    hero->vel_mps.y,
                            hero->accel_mps2.x,  hero->accel_mps2.y, hero->facing_rad,
                            hero->heading_rad,   hero->turn_radps,   hero->wants_mps.x,
                            hero->wants_mps.y,   hero->strives.x,    hero->strives.y };
    const uint8_t flags = (uint8_t)(hero->sprints | hero->bows << 1 | hero->faces_on << 2);
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, state, sizeof state);
    if (hero->pace.turn_about_s > 0) {
        const float about[] = { hero->pace.turn_about_s, hero->about_rad, hero->about_s };
        hash = fnv1a_bytes(hash, about, sizeof about);
    }
    return fnv1a_bytes(hash, &flags, sizeof flags);
}

float hero_slope_factor(float slope) {
    return expf(-TOBLER_STEEPNESS *
                (fabsf(slope - TOBLER_FASTEST_SLOPE) - fabsf(TOBLER_FASTEST_SLOPE)));
}

float hero_steps_factor(float slope) {
    return 1 / (1 + fabsf(slope) / CLIMB_OF_PACE);
}

/* the same power as on a road: it goes with the ground's factor times the square of her speed */
float hero_grass_factor(float grass_m) {
    return 1 / sqrtf(1 + GRASS_WORK_PER_M * grass_m);
}

static Foothold foothold_at(const Entity *body, const HeroFooting *footing, Vec2 way) {
    const Terrain *t = footing->terrain;
    const Vec2 at = { body->pos.x, body->pos.y };
    const bool on_terrain = is_on_terrain(t, body->pos);
    const Vec2 level = { 0, 0 };
    const Vec2 slope = hero_slope_under(t, body->pos);
    const Vec2 ahead = on_terrain ? slope_felt(t, vec2_add(at, vec2_scale(way, FOOTING_M))) : level;
    const SurfaceQuery *q = footing->surface;
    const float friction = q->materials[surface_material_at(q, at.x, at.y)].friction;
    const float upright_sq = 1 / (1 + vec2_dot(slope, slope)); /* cos^2 of the slope's angle */
    return (Foothold){ .slope = slope,
                       .pull = vec2_scale(slope, -GRAVITY_MPS2 * upright_sq),
                       .grip_mps2 = friction * GRAVITY_MPS2 * sqrtf(upright_sq),
                       .ahead = ahead,
                       .holds = friction,
                       .pace_factor = hero_grass_factor(footing->grass_m) *
                                      hero_steps_factor(steps_along(body, footing, way)) };
}

/* The rise over run of the things she steps on, from as far behind her to as far ahead, less what
 * the terrain does by itself. So every step slows her for its height, wherever she meets it.
 * What is more than that is an edge to fall from. */
static float steps_along(const Entity *body, const HeroFooting *footing, Vec2 way) {
    const Vec2 at = { body->pos.x, body->pos.y }, reach = vec2_scale(way, STEPS_FELT_M);
    const float rise_m =
        floor_at(body, footing, vec2_add(at, reach)) - floor_at(body, footing, vec2_sub(at, reach));
    return fabsf(rise_m) > HERO_STEP_M ? 0 : rise_m / (2 * STEPS_FELT_M);
}

/* how much higher than the terrain she would stand there */
static float floor_at(const Entity *body, const HeroFooting *footing, Vec2 at) {
    const TopQuery query = { at, 0, 0, body->pos.z, body->pos.z + HERO_STEP_M };
    return fmaxf(
        top_under_m(footing->colliders, &query) - terrain_height(footing->terrain, at.x, at.y), 0);
}

Vec2 hero_slope_under(const Terrain *terrain, Vec3 pos) {
    return is_on_terrain(terrain, pos) ? slope_felt(terrain, (Vec2){ pos.x, pos.y })
                                       : (Vec2){ 0, 0 };
}

static bool is_on_terrain(const Terrain *t, Vec3 pos) {
    return pos.z <= terrain_height(t, pos.x, pos.y) + ON_TERRAIN_M;
}

static Vec2 slope_felt(const Terrain *t, Vec2 at) {
    const float east = terrain_height(t, at.x + FOOTING_M, at.y);
    const float west = terrain_height(t, at.x - FOOTING_M, at.y);
    const float north = terrain_height(t, at.x, at.y + FOOTING_M);
    const float south = terrain_height(t, at.x, at.y - FOOTING_M);
    return vec2_scale((Vec2){ east - west, north - south }, 1 / (2 * FOOTING_M));
}

/* `move` as long as the stick is pushed: half way is half the pace */
static Vec2 velocity_wanted(Vec2 move, float pace_mps, const Foothold *foothold) {
    const Vec2 way = vec2_norm(move);
    const float full = fminf(vec2_len(move), 1);
    const float slope_factor = hero_slope_factor(vec2_dot(foothold->slope, way));
    return vec2_scale(way, full * foothold->pace_factor * pace_mps * slope_factor);
}

/* What is too steep for her a step ahead takes the part of her way that leads up into it, as a wall
 * would. */
static Vec2 along_the_rock(Vec2 move, const Foothold *foothold) {
    const Vec2 up = vec2_norm(foothold->ahead);
    const bool climbs = vec2_len(foothold->ahead) <= CLIMBS * foothold->holds;
    return climbs ? move : without(move, up);
}

static Vec2 without(Vec2 move, Vec2 into) {
    return vec2_sub(move, vec2_scale(into, fmaxf(vec2_dot(move, into), 0)));
}

/* The key's, or without one that of the step she has begun, until she has to stop for its end.
 * Where something bars it the step is over at once. */
static Vec2 way_wanted(Hero *hero, const Input *in) {
    const Vec2 called = hero->called;
    hero->called = (Vec2){ 0, 0 };
    if (vec2_dot(in->move, in->move) > 0) {
        if (in->move.x != hero->key.x || in->move.y != hero->key.y) {
            hero->step_to = is_behind(hero, in->move) ? (Vec2){ 0, 0 } : vec2_norm(in->move);
            hero->step_m = STEP_M;
            hero->faces_on = false;
        }
        hero->key = in->move;
        return in->move;
    }
    hero->key = in->move;
    const bool begins = vec2_dot(called, called) > 0;
    if (begins) {
        hero->step_to = vec2_norm(called);
        hero->step_m = vec2_len(called);
        hero->faces_on = true;
        hero->walked_m = 0;
    }
    const bool is_barred = !begins && vec2_len(hero->vel_mps) < BLOCKED_MPS;
    /* below 0 while she still goes the other way than the step she was asked for */
    const float goes_mps =
        hero->faces_on ? vec2_dot(hero->vel_mps, hero->step_to) : vec2_len(hero->vel_mps);
    if (is_barred || hero_coast_m(goes_mps) >= hero->step_m - hero->walked_m) {
        hero->step_to = (Vec2){ 0, 0 };
        hero->faces_on = hero->faces_on && vec2_len(hero->vel_mps) >= BLOCKED_MPS;
    }
    return hero->step_to;
}

static bool is_behind(const Hero *hero, Vec2 way) {
    const Vec2 faces = { cosf(hero->heading_rad), sinf(hero->heading_rad) };
    return vec2_dot(faces, way) < STEP_BEHIND_COS * vec2_len(way);
}

/* the integral of d' = -(STOP_MPS2 + d / STOP_EASE_S) */
float hero_coast_m(float speed_mps) {
    const float mps = fabsf(speed_mps), beyond = STOP_MPS2 * STOP_EASE_S;
    return copysignf(STOP_EASE_S * (mps - beyond * logf(1 + mps / beyond)), speed_mps);
}

static float pace_wanted(Hero *hero, const Input *in, float dt_s) {
    const HeroPace *pace = &hero->pace;
    hero->run_again_s = fmaxf(hero->run_again_s - dt_s, 0);
    hero->sprints = hero->sprints && in->held[ACT_RUN];
    if (in->pressed[ACT_RUN]) {
        hero->sprints = hero->run_again_s > 0;
        hero->run_again_s = SPRINT_TAP_S;
    }
    if (hero->faces_on) {
        return hero->step_mps;
    }
    if (!in->held[ACT_RUN]) {
        return pace->walk_mps;
    }
    return hero->sprints ? fmaxf(pace->run_mps, pace->sprint_mps) : pace->run_mps;
}

/* Her feet have to hold her on the slope and to change her speed, both out of the same grip. Where
 * that is not enough she gets what is left; where it does not even hold her she slides. */
static Vec2 pushed(Vec2 vel, Vec2 aim, const Foothold *foothold, float dt_s) {
    const Vec2 slope = foothold->slope;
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

/* The velocity to push for, on the way to the wanted one. Only who comes from a run and has braked
 * swings aside: a key pressed for a moment, or two by turns, slow her on her line. */
static Vec2 steered(Hero *hero, Vec2 vel, Vec2 wanted) {
    if (hero->pace.turn_about_s > 0 && !hero->faces_on) {
        return hero_about_steer(hero, vel, wanted);
    }
    const float against_mps = -vec2_dot(vel, vec2_norm(wanted));
    if (against_mps <= 0 || hero->faces_on) {
        hero->bows = false;
        return wanted;
    }
    if (against_mps > BOW_MPS) {
        if (!hero->bows) {
            hero->bow_to = side_of_bow(hero, vel, vec2_norm(wanted));
        }
        hero->bows = true;
        return wanted;
    }
    return hero->bows ? vec2_add(wanted, vec2_scale(hero->bow_to, SWING_MPS)) : wanted;
}

/* The side she already leans to; straight about not the one of the last bow, so that many of them
 * do not lead her away; the first time to her left. */
static Vec2 side_of_bow(const Hero *hero, Vec2 vel, Vec2 key) {
    const Vec2 left = { key.y, -key.x }; /* of her way, which is against the key */
    const float leftwards_mps = vec2_dot(vel, left);
    const bool is_given = fabsf(leftwards_mps) > BOW_SIDE_SIN * vec2_len(vel);
    const bool to_left = is_given ? leftwards_mps > 0 : vec2_dot(left, hero->bow_to) <= 0;
    return to_left ? left : vec2_scale(left, -1);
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
    if (hero_about_turn(hero, wanted, dt_s)) {
        return;
    }
    const Vec2 face = vec2_len(vel) > FACE_KEY_MPS ? vel : wanted;
    if (vec2_dot(face, face) > 0 && !hero->faces_on) {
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

BodyId hero_body_add(Bodies *bodies, const Entity *hero, float mass_kg) {
    BodySpawn body = { .pos = body_at(hero, hero->pos),
                       .radius_m = hero->radius_m,
                       .height_m = hero->height_m,
                       .mass_kg = mass_kg,
                       .restitution = HERO_RESTITUTION,
                       .friction = HERO_FRICTION,
                       .kinematic = true };
    return bodies_add(bodies, &body);
}

void hero_body_carry(HeroBody body, const Entity *hero, float dt_s) {
    bodies_carry(body.bodies, body.id, body_at(hero, hero->prev), body_at(hero, hero->pos), dt_s);
}

void hero_body_feel(HeroBody body, Entity *hero, const HeroSetOut *from) {
    const float dt_s = from->dt_s;
    const Vec3 at = bodies_pos_at(body.bodies, body.id, 1);
    const Vec2 went = { (hero->pos.x - hero->prev.x) / dt_s, (hero->pos.y - hero->prev.y) / dt_s };
    const Vec2 leaves = { body.bodies->vel_x[body.id], body.bodies->vel_y[body.id] };
    const Vec2 shift = { at.x - hero->pos.x, at.y - hero->pos.y };
    if (leaves.x == went.x && leaves.y == went.y && vec2_len(shift) < FELT_SHIFT_M) {
        return;
    }
    *hero = from->before;
    const Vec2 goes = { (at.x - hero->pos.x) / dt_s, (at.y - hero->pos.y) / dt_s };
    hero->vel.x = goes.x;
    hero->vel.y = goes.y;
    entity_step(hero, &from->around, dt_s);
    hero->vel.x += leaves.x - goes.x;
    hero->vel.y += leaves.y - goes.y;
}

static Vec3 body_at(const Entity *hero, Vec3 feet) {
    return (Vec3){ feet.x, feet.y, feet.z + hero->radius_m };
}
