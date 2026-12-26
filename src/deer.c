#include "deer.h"

#include "deer_parts.h"
#include "fnv.h"
#include "physics_constants.h"

#define SLEEPS_M 130.0f /* so far from her nothing of them is worked out */
#define WAKES_M 115.0f
#define SETTLED_S 30.0f

/* Honshu's sika: hinds of 30 to 40 kg, stags of 40 to 70, 0.64 to 1.09 m at the withers (Animal
 * Diversity Web, Wikipedia). The fawn is one of midsummer, a month or two old: by eye. The speeds
 * too; red deer and their like are timed at 12 to 18 m/s. */
const DeerBuild DEER_BUILD[DEER_KINDS] = {
    [DEER_HIND] = { 0.80f, 40, 11.0f },
    [DEER_STAG] = { 0.92f, 66, 11.5f },
    [DEER_FAWN] = { 0.52f, 9, 9.5f },
};

static void add_deer(DeerHerd *herd, Bodies *bodies, MappedLand land, DeerKind kind);
static void wake(DeerHerd *herd, Bodies *bodies, const DeerSurroundings *around);
static void step_body(const Moment *now, Bodies *bodies, int32_t self);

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
    herd->asleep_s = 0;
    deer_find_water(herd, land);
    for (int32_t i = 0; i < count && i < DEER_MAX; i++) {
        add_deer(herd, bodies, land, i == 1 ? DEER_STAG : i == 2 ? DEER_FAWN : DEER_HIND);
    }
}

static void add_deer(DeerHerd *herd, Bodies *bodies, MappedLand land, DeerKind kind) {
    const DeerBuild *build = &DEER_BUILD[kind];
    const int32_t self = herd->count++;
    Deer *deer = &herd->deer[self];
    *deer = (Deer){ .kind = kind,
                    .shy = rng_range(&herd->rng, 0.88f, 1.12f),
                    .is_tame = self == DEER_TAME };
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
            body_spawn_sphere(deer_ball_of(deer, ball, deer->body.pos),
                              BALL_RADIUS * build->shoulder_m, build->mass_kg / DEER_BALLS);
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
    if (herd->count == 0) {
        return;
    }
    if (around->her && herd->parade_mps < 0) {
        const Vec2 way = { around->her->pos.x - herd->deer[0].body.pos.x,
                           around->her->pos.y - herd->deer[0].body.pos.y };
        if (vec2_len(way) > (herd->asleep_s > 0 ? WAKES_M : SLEEPS_M)) {
            herd->asleep_s += around->dt_s;
            return;
        }
    }
    if (herd->asleep_s > 0) {
        wake(herd, bodies, around);
    }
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
        deer_go(&now, &herd->deer[i], i);
    }
    deer_keep_apart(herd);
    for (int32_t i = 0; i < herd->count; i++) {
        step_body(&now, bodies, i);
    }
}

static void step_body(const Moment *now, Bodies *bodies, int32_t self) {
    const DeerSurroundings *around = now->around;
    Deer *deer = &now->herd->deer[self];
    deer_give_way(around, deer);
    const DeerMotion motion = { deer->body.pos, deer->body.vel, deer->walker.heading_rad,
                                deer->body.grounded };
    const DeerBearing bearing = deer_bearing_of(now->herd, deer, self);
    deer_gait_step(&deer->gait, &motion, &bearing, around->land.terrain, around->dt_s);
    deer_carry_balls(deer, bodies, around->dt_s);
}

/* Nobody has seen them since: after a while they are where the hour finds them. */
static void wake(DeerHerd *herd, Bodies *bodies, const DeerSurroundings *around) {
    const float slept_s = herd->asleep_s;
    herd->asleep_s = 0;
    if (slept_s > SETTLED_S) {
        deer_settle(herd, bodies, around->land, herd->home_m, herd->count);
    }
}

void deer_place(DeerHerd *herd, MappedLand land, int32_t self, Vec2 at_m, float heading_rad) {
    Deer *deer = &herd->deer[self];
    const float ground_m = terrain_height(land.terrain, at_m.x, at_m.y);
    entity_place(&deer->body, (Vec3){ at_m.x, at_m.y, ground_m });
    deer->body.grounded = true;
    deer->walker = (Stepper){ .at_m = at_m, .heading_rad = heading_rad };
    deer->goal_m = at_m;
    const DeerMotion still = { deer->body.pos, { 0, 0, 0 }, heading_rad, true };
    deer_gait_stand(&deer->gait, deer->gait.shoulder_m, &still, land.terrain);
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
        deer_place(herd, land, i, at, atan2f(along.y, along.x));
        deer->walker.speed_mps = speed_mps;
        deer->goal_m = vec2_add(to_m, vec2_scale(aside, aside_m));
        deer->mood = DEER_PARADES;
        deer->alarm = deer->mood_s = 0;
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
    const int32_t calls[] = { herd->calls, herd->caller, herd->has_water };
    hash = fnv1a_bytes(hash, calls, sizeof calls);
    const Vec2 places[] = { herd->home_m, herd->pasture_m, herd->refuge_m };
    hash = fnv1a_bytes(hash, places, sizeof places);
    const float times[] = { herd->pasture_s, herd->calm_s, (float)herd->is_away, herd->parade_mps,
                            (float)herd->hour, herd->trust, herd->still_s, (float)herd->she_is_down,
                            herd->asleep_s };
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
                               deer->look_rad,   deer->leap_s, deer->faces_rad, deer->answers_s,
                               deer->bored_s };
        hash = fnv1a_bytes(hash, rest, sizeof rest);
        hash = deer_gait_hash(hash, &deer->gait);
    }
    return hash;
}
