#include "deer.h"

#include "deer_parts.h"
#include "fnv.h"
#include "physics_constants.h"

/* Honshu's sika: hinds of 30 to 40 kg, stags of 40 to 70, 0.64 to 1.09 m at the withers (Animal
 * Diversity Web, Wikipedia). The fawn is one of midsummer, a month or two old: by eye. The speeds
 * too; red deer and their like are timed at 12 to 18 m/s. */
const DeerBuild DEER_BUILD[DEER_KINDS] = {
    [DEER_HIND] = { 0.80f, 40, 11.0f },
    [DEER_STAG] = { 0.92f, 66, 11.5f },
    [DEER_FAWN] = { 0.52f, 9, 9.5f },
};

#define WALK_MPS 0.95f
#define NIBBLE_MPS 0.30f
#define LEAVES_MPS 1.5f
#define TROT_MPS 3.2f
#define LEAP_UP_MPS 2.7f
#define DODGE_MPS 6.0f
#define DODGE_UP_MPS 2.8f
#define BLADE_REACH_M 2.6f /* from her middle, with a step into the cut */
#define WADES_M 0.35f
#define LEAPS_OVER_M 1.0f
#define STEPS_OVER_M 0.25f
#define ELBOW_ROOM_M 0.55f
#define SHIFTS_MPS 1.5f

static const WalkerLimits AT_EASE = { 1.2f, 2.0f, 2.5f, 1.4f };
static const WalkerLimits IN_FRIGHT = { 9.0f, 7.0f, 8.0f, 4.5f };

#define BALL_RADIUS 0.19f /* of the withers */
#define BALL_UP 0.66f
#define BALL_APART 0.36f

static void add_deer(DeerHerd *herd, Bodies *bodies, MappedLand land, DeerKind kind);
static Vec2 wanted_mps(const Moment *now, const Deer *deer, int32_t self);
static void turn_round(const DeerHerd *herd, Deer *deer);
static void move(const Moment *now, Deer *deer, int32_t self);
static bool leap_from_blade(const Moment *now, Deer *deer);
static void leap(Deer *deer, Vec2 vel_mps, float up_mps);
static DeerBearing bearing_of(const DeerHerd *herd, const Deer *deer, int32_t self);
static void keep_apart(DeerHerd *herd);
static void carry_balls(const Deer *deer, Bodies *bodies, float dt_s);
static Vec3 ball_of(const Deer *deer, int32_t ball, Vec3 pos);

void deer_init(DeerHerd *herd, uint32_t seed) {
    *herd = (DeerHerd){ 0 };
    rng_seed(&herd->rng, seed);
    herd->parade_mps = -1;
}

void deer_settle(DeerHerd *herd, Bodies *bodies, MappedLand land, Vec2 home_m, int32_t count) {
    for (int32_t i = 0; i < herd->count; i++) {
        for (int32_t ball = 0; ball < DEER_BALLS; ball++) {
            if (herd->deer[i].balls[ball] != BODY_NONE) {
                bodies_remove(bodies, herd->deer[i].balls[ball]);
            }
        }
    }
    herd->count = 0;
    herd->home_m = herd->pasture_m = herd->refuge_m = home_m;
    herd->pasture_s = rng_range(&herd->rng, 25, 50);
    herd->calm_s = 0;
    herd->is_away = false;
    herd->parade_mps = -1;
    for (int32_t i = 0; i < count && i < DEER_MAX; i++) {
        add_deer(herd, bodies, land, i == 1 ? DEER_STAG : i == 2 ? DEER_FAWN : DEER_HIND);
    }
}

static void add_deer(DeerHerd *herd, Bodies *bodies, MappedLand land, DeerKind kind) {
    const DeerBuild *build = &DEER_BUILD[kind];
    const int32_t self = herd->count++;
    Deer *deer = &herd->deer[self];
    *deer = (Deer){ .kind = kind, .shy = rng_range(&herd->rng, 0.88f, 1.12f) };
    const Vec2 at = deer_place_in_herd(herd, herd->home_m, self);
    deer->body = (Entity){ .radius_m = 0.30f * build->shoulder_m,
                           .height_m = build->shoulder_m,
                           .wade_depth_m = WADES_M,
                           .grounded = true };
    entity_place(&deer->body, (Vec3){ at.x, at.y, terrain_height(land.terrain, at.x, at.y) });
    deer->body.grounded = true;
    deer->walker = (Stepper){ .at_m = at, .heading_rad = rng_range(&herd->rng, -PI_F, PI_F) };
    deer->goal_m = deer->feared_m = at;
    deer_change_to(herd, deer, self % 3 == 0 ? DEER_LISTENS : DEER_GRAZES);
    const DeerMotion still = { .pos = deer->body.pos,
                               .heading_rad = deer->walker.heading_rad,
                               .grounded = true };
    deer_gait_stand(&deer->gait, build->shoulder_m, &still, land.terrain);
    for (int32_t ball = 0; ball < DEER_BALLS; ball++) {
        BodySpawn spawn =
            body_spawn_sphere(ball_of(deer, ball, deer->body.pos), BALL_RADIUS * build->shoulder_m,
                              build->mass_kg / DEER_BALLS);
        spawn.restitution = 0.1f;
        spawn.kinematic = true;
        deer->balls[ball] = bodies_add(bodies, &spawn);
    }
}

Vec2 deer_home_near(MappedLand land, Vec2 near_m) {
    const float NEAREST_M = 45, FARTHEST_M = 260, RING_M = 6, EDGE_M = 16;
    const int32_t WAYS = 40;
    if (!land.biomes->biome) {
        return near_m;
    }
    for (float far_m = NEAREST_M; far_m < FARTHEST_M; far_m += RING_M) {
        for (int32_t i = 0; i < WAYS; i++) {
            const Vec2 out = vec2_rot((Vec2){ far_m, 0 }, TAU_F * (float)i / (float)WAYS);
            const Vec2 at = vec2_add(near_m, out);
            const TerrainSample ground = terrain_sample(land.terrain, at.x, at.y);
            const float slope = hypotf(ground.slope_x, ground.slope_y);
            int32_t meadow = 0, wood = 0;
            for (int32_t k = 0; k < WAYS; k++) {
                const Vec2 round = vec2_rot((Vec2){ k % 2 ? EDGE_M : EDGE_M * 0.5f, 0 },
                                            TAU_F * (float)k / (float)WAYS);
                const Biome there = biomes_at(land.biomes, at.x + round.x, at.y + round.y);
                meadow += there == BIOME_MEADOW;
                wood += there == BIOME_FOREST;
            }
            if (biomes_at(land.biomes, at.x, at.y) == BIOME_MEADOW && slope < 0.25f &&
                wood >= WAYS / 6 && meadow + wood >= WAYS * 9 / 10 && meadow >= WAYS / 2) {
                return at;
            }
        }
    }
    return near_m;
}

void deer_step(DeerHerd *herd, Bodies *bodies, const DeerSurroundings *around) {
    Moment now = { .herd = herd, .around = around, .bodies = bodies };
    for (int32_t i = 0; i < herd->count; i++) {
        now.seen.mood[i] = herd->deer[i].mood;
        now.seen.mood_s[i] = herd->deer[i].mood_s;
        now.seen.at_m[i] = at_of(&herd->deer[i]);
        now.seen.feared_m[i] = herd->deer[i].feared_m;
    }
    if (herd->parade_mps < 0) {
        deer_mind_step(&now);
    }
    for (int32_t i = 0; i < herd->count; i++) {
        turn_round(herd, &herd->deer[i]);
        move(&now, &herd->deer[i], i);
    }
    keep_apart(herd);
    for (int32_t i = 0; i < herd->count; i++) {
        Deer *deer = &herd->deer[i];
        if (around->her) { /* it gives way to her, not she to it */
            Entity *body = &deer->body;
            const Vec2 away = { body->pos.x - around->her->pos.x,
                                body->pos.y - around->her->pos.y };
            const float near_m = body->radius_m + around->her->radius_m, far_m = vec2_len(away);
            if (far_m < near_m) {
                const Vec2 by = vec2_scale(vec2_norm(away), near_m - far_m);
                body->pos.x += by.x;
                body->pos.y += by.y;
                entity_go_around(body, around->colliders);
            }
        }
        const DeerMotion motion = { deer->body.pos, deer->body.vel, deer->walker.heading_rad,
                                    deer->body.grounded };
        const DeerBearing bearing = bearing_of(herd, deer, i);
        deer_gait_step(&deer->gait, &motion, &bearing, around->land.terrain, around->dt_s);
        carry_balls(deer, bodies, around->dt_s);
    }
}

/* ---- moving ---- */

/* at the end of its lane, in a parade */
static void turn_round(const DeerHerd *herd, Deer *deer) {
    const float NEAR_M = 2;
    if (deer->mood != DEER_PARADES || herd->parade_mps <= 0 ||
        vec2_len(vec2_sub(deer->goal_m, at_of(deer))) > NEAR_M) {
        return;
    }
    const Vec2 ends = vec2_sub(herd->parade_m[1], herd->parade_m[0]);
    const bool is_forth =
        vec2_dot(vec2_sub(deer->goal_m, herd->parade_m[0]), ends) > 0.5f * vec2_dot(ends, ends);
    deer->goal_m = vec2_add(deer->goal_m, vec2_scale(ends, is_forth ? -1.0f : 1.0f));
}

static Vec2 wanted_mps(const Moment *now, const Deer *deer, int32_t self) {
    const DeerHerd *herd = now->herd;
    const Vec2 at = at_of(deer);
    Vec2 wants = { 0, 0 };
    float ahead_m = 1.2f;
    WayAhead way = { now->around->land.terrain,
                     now->around->colliders,
                     0.8f * deer->body.radius_m,
                     STEEPEST,
                     WADES_M,
                     STEPS_OVER_M };
    switch (deer->mood) {
    case DEER_GRAZES: /* a few steps now and then, nose down */
        if (fmodf(deer->mood_s + (float)self * 1.7f, 6.5f) < 1.6f) {
            const Vec2 on = vec2_rot((Vec2){ NIBBLE_MPS, 0 }, deer->walker.heading_rad);
            const Vec2 back = steer_to(at, deer_place_in_herd(herd, herd->pasture_m, self),
                                       0.6f * NIBBLE_MPS, FAR_FROM_PLACE_M);
            wants = vec2_add(on, herd->is_away ? (Vec2){ 0, 0 } : back);
        }
        break;
    case DEER_WALKS:
        wants =
            steer_to(at, deer->goal_m, deer->kind == DEER_FAWN ? 1.3f * WALK_MPS : WALK_MPS, 0.8f);
        break;
    case DEER_PARADES: return vec2_scale(vec2_norm(vec2_sub(deer->goal_m, at)), herd->parade_mps);
    case DEER_LEAVES: {
        const float hurry = (deer->alarm - DEER_LEAVES_AT) / (DEER_FLEES_AT - DEER_LEAVES_AT);
        wants = steer_from(at, deer->feared_m, lerpf(LEAVES_MPS, TROT_MPS, clampf(hurry, 0, 1)));
        ahead_m = 3;
        break;
    }
    case DEER_FLEES:
        wants = steer_to(at, deer->goal_m, DEER_BUILD[deer->kind].runs_mps, 10);
        wants = vec2_scale(vec2_norm(wants), fmaxf(vec2_len(wants), 5));
        way.steps_over_m = LEAPS_OVER_M;
        ahead_m = 6;
        break;
    default: break;
    }
    if (vec2_dot(wants, wants) == 0) {
        return wants;
    }
    const float push = deer->mood == DEER_FLEES ? 3.0f : 0.5f;
    for (int32_t i = 0; i < herd->count; i++) {
        if (i != self) {
            const float gap_m = vec2_len(vec2_sub(at, now->seen.at_m[i])) - 2 * ELBOW_ROOM_M;
            wants = vec2_add(wants, steer_apart(at, now->seen.at_m[i], gap_m, push, 0.5f));
        }
    }
    return steer_clear(&way, at, wants, ahead_m);
}

static void move(const Moment *now, Deer *deer, int32_t self) {
    const DeerSurroundings *around = now->around;
    const EntitySurroundings among = { around->land.terrain, around->colliders };
    Entity *body = &deer->body;
    deer->leap_s -= around->dt_s;
    if (body->grounded && !leap_from_blade(now, deer)) {
        const bool runs = deer->mood == DEER_FLEES || deer->mood == DEER_LEAVES;
        walker_steer(&deer->walker, wanted_mps(now, deer, self), runs ? &IN_FRIGHT : &AT_EASE,
                     around->dt_s);
        const Vec2 vel = walker_vel(&deer->walker);
        body->vel = (Vec3){ vel.x, vel.y, 0 };
        const float goes_mps = deer->walker.speed_mps;
        if (deer->mood == DEER_FLEES && goes_mps > 5) {
            /* what is low lies in its way, or only so, as frightened deer do */
            const WayAhead low = {
                around->land.terrain, around->colliders, 0.1f, 9, 9, STEPS_OVER_M
            };
            const float ahead_m = 0.30f * goes_mps;
            const bool is_barred =
                !way_is_free(&low, at_of(deer), vec2_scale(vel, 1 / goes_mps), ahead_m);
            if (is_barred || deer->leap_s <= 0) {
                deer->leap_s = rng_range(&now->herd->rng, 1.1f, 3.0f);
                leap(deer, vel,
                     is_barred ? sqrtf(2 * GRAVITY_MPS2 * (LEAPS_OVER_M + 0.2f))
                               : LEAP_UP_MPS * rng_range(&now->herd->rng, 0.7f, 1.1f));
            }
        }
    } else if (!body->grounded) { /* in the air it can only turn */
        const Vec2 vel = { body->vel.x, body->vel.y };
        const float gap = remainderf(atan2f(vel.y, vel.x) - deer->walker.heading_rad, TAU_F);
        const float most = 6 * around->dt_s;
        deer->walker.heading_rad += vec2_len(vel) > 0.5f ? clampf(gap, -most, most) : 0;
    }
    entity_step(body, &among, around->dt_s);
    deer->walker.at_m = at_of(deer);
    if (body->grounded) { /* a wall takes the speed that led into it */
        const float c = cosf(deer->walker.heading_rad), s = sinf(deer->walker.heading_rad);
        deer->walker.speed_mps = fmaxf(body->vel.x * c + body->vel.y * s, 0);
    }
}

/* it does not wait to see whether the blade would reach it */
static bool leap_from_blade(const Moment *now, Deer *deer) {
    const Entity *her = now->around->her;
    if (!her || !now->around->she_cuts) {
        return false;
    }
    const Vec2 away = vec2_sub(at_of(deer), (Vec2){ her->pos.x, her->pos.y });
    if (vec2_len(away) > BLADE_REACH_M + BALL_APART * deer->gait.shoulder_m) {
        return false;
    }
    deer->alarm = DEER_ALARM_MOST;
    deer->feared_m = (Vec2){ her->pos.x, her->pos.y };
    const Vec2 out = vec2_dot(away, away) > 0 ? vec2_norm(away) : (Vec2){ 1, 0 };
    leap(deer, vec2_scale(out, DODGE_MPS), DODGE_UP_MPS);
    return true;
}

static void leap(Deer *deer, Vec2 vel_mps, float up_mps) {
    deer->body.vel = (Vec3){ vel_mps.x, vel_mps.y, up_mps };
    deer->body.grounded = false;
}

/* two that touch: each goes half of the way out, sideways, no faster than one shifts */
static void keep_apart(DeerHerd *herd) {
    for (int32_t i = 0; i < herd->count; i++) {
        for (int32_t k = i + 1; k < herd->count; k++) {
            Entity *a = &herd->deer[i].body, *b = &herd->deer[k].body;
            const Vec2 way = { b->pos.x - a->pos.x, b->pos.y - a->pos.y };
            const float inside_m = a->radius_m + b->radius_m + 0.15f - vec2_len(way);
            if (inside_m <= 0) {
                continue;
            }
            const Vec2 side = vec2_dot(way, way) > 0 ? vec2_norm(way) : (Vec2){ 1, 0 };
            const float by_m = fminf(0.5f * inside_m, SHIFTS_MPS * SIM_DT_S);
            a->pos.x -= side.x * by_m;
            a->pos.y -= side.y * by_m;
            b->pos.x += side.x * by_m;
            b->pos.y += side.y * by_m;
        }
    }
}

/* ---- what it does with its head ---- */

static DeerBearing bearing_of(const DeerHerd *herd, const Deer *deer, int32_t self) {
    const Vec2 to = vec2_sub(deer->feared_m, at_of(deer));
    const float there =
        clampf(remainderf(atan2f(to.y, to.x) - deer->walker.heading_rad, TAU_F), -1.9f, 1.9f);
    /* a flick of one ear, a few seconds apart */
    const float t = deer->mood_s + (float)self * 1.31f;
    const float flick = fmodf(t, 3.7f) < 0.12f ? -0.9f : 0,
                other = fmodf(t, 5.3f) < 0.12f ? -0.9f : 0;
    DeerBearing out = { .neck_rad = 0.45f, .nose_rad = -0.55f, .quick = 1 };
    switch (deer->mood) {
    case DEER_GRAZES:
        out.grazes = true;
        out.look_rad = 0.30f * sinf(0.7f * t);
        out.ear[0] = 0.1f + flick;
        out.ear[1] = 0.1f + other;
        break;
    case DEER_PARADES:
        out.neck_rad = herd->parade_mps > 5 ? 0.5f : 0.7f;
        out.ear[0] = out.ear[1] = 0.6f;
        break;
    case DEER_WALKS:
        out.ear[0] = 0.4f + flick;
        out.ear[1] = 0.4f + other;
        break;
    case DEER_LISTENS:
        out.neck_rad = 0.95f;
        out.nose_rad = -0.35f;
        out.look_rad = deer->look_rad * (fmodf(t, 5) < 2.5f ? 1 : -0.4f);
        out.ear[0] = sinf(1.3f * t); /* each by itself, wherever something might be */
        out.ear[1] = sinf(1.7f * t + 1);
        break;
    case DEER_WATCHES:
    case DEER_LOOKS_BACK:
        out = (DeerBearing){ .neck_rad = 1.15f,
                             .nose_rad = -0.28f,
                             .look_rad = there,
                             .ear = { 1, 1 },
                             .tail = 0.35f,
                             .quick = 1.8f };
        break;
    case DEER_LEAVES:
        out = (DeerBearing){ .neck_rad = 0.75f,
                             .nose_rad = -0.4f,
                             .look_rad = 0.25f * there,
                             .ear = { -0.5f, -0.5f },
                             .tail = 0.75f,
                             .quick = 1.6f };
        break;
    case DEER_FLEES:
        out = (DeerBearing){
            .neck_rad = 0.50f, .nose_rad = -0.30f, .ear = { -0.9f, -0.9f }, .tail = 1, .quick = 2.4f
        };
        break;
    }
    return out;
}

/* ---- its body among the others ---- */

static Vec3 ball_of(const Deer *deer, int32_t ball, Vec3 pos) {
    const float h = DEER_BUILD[deer->kind].shoulder_m,
                along = (ball == 0 ? 1 : -1) * BALL_APART * h;
    return (Vec3){ pos.x + cosf(deer->walker.heading_rad) * along,
                   pos.y + sinf(deer->walker.heading_rad) * along, pos.z + BALL_UP * h };
}

static void carry_balls(const Deer *deer, Bodies *bodies, float dt_s) {
    for (int32_t ball = 0; ball < DEER_BALLS; ball++) {
        const BodyId id = deer->balls[ball];
        if (id != BODY_NONE) {
            bodies_carry(bodies, id, bodies_pos_at(bodies, id, 1),
                         ball_of(deer, ball, deer->body.pos), dt_s);
        }
    }
}

void deer_keep_out(const DeerHerd *herd, Entity *walker) {
    for (int32_t i = 0; i < herd->count; i++) {
        const Deer *deer = &herd->deer[i];
        const float h = DEER_BUILD[deer->kind].shoulder_m;
        for (int32_t ball = 0; ball < DEER_BALLS; ball++) {
            const Vec3 at = ball_of(deer, ball, deer->body.pos);
            const Vec2 away = { walker->pos.x - at.x, walker->pos.y - at.y };
            const float far_m = vec2_len(away), near_m = walker->radius_m + BALL_RADIUS * h;
            const bool is_level = walker->pos.z < at.z + BALL_RADIUS * h &&
                                  walker->pos.z + walker->height_m > at.z - BALL_RADIUS * h;
            if (far_m >= near_m || far_m == 0 || !is_level) {
                continue;
            }
            const Vec2 out = vec2_scale(away, 1 / far_m);
            const float into_mps = fminf(walker->vel.x * out.x + walker->vel.y * out.y, 0);
            walker->pos.x += out.x * (near_m - far_m);
            walker->pos.y += out.y * (near_m - far_m);
            walker->vel.x -= out.x * into_mps;
            walker->vel.y -= out.y * into_mps;
        }
    }
}

void deer_parade(DeerHerd *herd, MappedLand land, Vec2 from_m, Vec2 to_m, float speed_mps) {
    const float LANE_M = 1.3f;
    const Vec2 along = vec2_norm(vec2_sub(to_m, from_m)), aside = { -along.y, along.x };
    herd->parade_mps = speed_mps;
    herd->parade_m[0] = from_m;
    herd->parade_m[1] = to_m;
    for (int32_t i = 0; i < herd->count; i++) {
        Deer *deer = &herd->deer[i];
        const float along_m = (speed_mps > 0 ? 0.9f : 1.6f) * (float)i;
        const float aside_m = speed_mps > 0 ? LANE_M * (float)i : 0;
        const Vec2 at =
            vec2_add(from_m, vec2_add(vec2_scale(along, along_m), vec2_scale(aside, aside_m)));
        entity_place(&deer->body, (Vec3){ at.x, at.y, terrain_height(land.terrain, at.x, at.y) });
        deer->body.grounded = true;
        deer->walker = (Stepper){ at, atan2f(along.y, along.x), speed_mps, 0 };
        deer->goal_m = vec2_add(to_m, vec2_scale(aside, aside_m));
        deer->mood = DEER_PARADES;
        deer->alarm = deer->mood_s = 0;
        const DeerMotion motion = { deer->body.pos, { 0, 0, 0 }, deer->walker.heading_rad, true };
        deer_gait_stand(&deer->gait, deer->gait.shoulder_m, &motion, land.terrain);
    }
}

void deer_run_free(DeerHerd *herd) {
    herd->parade_mps = -1;
    for (int32_t i = 0; i < herd->count; i++) {
        if (herd->deer[i].mood == DEER_PARADES) {
            deer_change_to(herd, &herd->deer[i], DEER_LISTENS);
        }
    }
}

void deer_frighten(DeerHerd *herd, Vec2 from_m) {
    for (int32_t i = 0; i < herd->count; i++) {
        herd->deer[i].alarm = DEER_ALARM_MOST;
        herd->deer[i].feared_m = from_m;
    }
}

uint32_t deer_hash(const DeerHerd *herd) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &herd->count, sizeof herd->count);
    hash = fnv1a_bytes(hash, &herd->rng.state, sizeof herd->rng.state);
    const Vec2 places[] = { herd->home_m, herd->pasture_m, herd->refuge_m };
    hash = fnv1a_bytes(hash, places, sizeof places);
    const float times[] = { herd->pasture_s, herd->calm_s, (float)herd->is_away, herd->parade_mps };
    hash = fnv1a_bytes(hash, times, sizeof times);
    for (int32_t i = 0; i < herd->count; i++) {
        const Deer *deer = &herd->deer[i];
        const int32_t whole[] = { (int32_t)deer->kind, (int32_t)deer->mood, deer->body.grounded,
                                  deer->balls[0], deer->balls[1] };
        hash = fnv1a_bytes(hash, whole, sizeof whole);
        hash = fnv1a_bytes(hash, &deer->body.pos, sizeof deer->body.pos);
        hash = fnv1a_bytes(hash, &deer->body.vel, sizeof deer->body.vel);
        hash = fnv1a_bytes(hash, &deer->walker, sizeof deer->walker); /* floats only */
        const float rest[] = { deer->shy,        deer->mood_s,     deer->until_s,  deer->alarm,
                               deer->feared_m.x, deer->feared_m.y, deer->goal_m.x, deer->goal_m.y,
                               deer->look_rad,   deer->leap_s };
        hash = fnv1a_bytes(hash, rest, sizeof rest);
        hash = deer_gait_hash(hash, &deer->gait);
    }
    return hash;
}
