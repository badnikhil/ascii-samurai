#include "horse.h"

#include "clock.h"
#include "fnv.h"
#include "physics_constants.h"

#define RADIUS_M 0.34f
#define WADES_M 1.0f
#define CLIMBS_MPS 1.6f
#define BALL_M 0.27f
#define BALL_UP_M 0.98f
#define BALLS_APART_M 0.48f
#define WATER_WITHIN_M 40.0f
#define LIPS_AHEAD_M 0.98f /* of the middle of the trunk, when it drinks */
#define LEG_RADIUS_M 0.05f
#define HOOF_HALF_M 0.055f
#define HOOF_M2 0.0085f

static const Vec3 REINS_LIE = { 0.20f, 0, 1.10f }; /* when nobody has them */

static void find_water(Horse *horse, MappedLand land);
static Vec3 ball_of(const Horse *horse, int32_t ball);

void horse_init(Horse *horse, uint32_t seed) {
    *horse = (Horse){ 0 };
    rng_seed(&horse->rng, seed);
}

void horse_settle(Horse *horse, Bodies *bodies, MappedLand land, Vec2 home_m, float heading_rad) {
    const Vec3 at = { home_m.x, home_m.y, terrain_height(land.terrain, home_m.x, home_m.y) };
    horse->body = (Entity){ .radius_m = RADIUS_M,
                            .height_m = HORSE_WITHERS_M,
                            .wade_depth_m = WADES_M,
                            .step_m = HERO_STEP_M,
                            .climb_mps = CLIMBS_MPS };
    entity_place(&horse->body, at);
    horse->body.grounded = true;
    horse->walker = (Stepper){ .at_m = home_m, .heading_rad = heading_rad };
    horse->home_m = horse->goal_m = horse->feared_m = home_m;
    find_water(horse, land);
    horse_change_to(horse, HORSE_GRAZES);
    const HorseMotion still = { .pos = at, .heading_rad = heading_rad };
    horse_gait_stand(&horse->gait, &still, &(EntitySurroundings){ land.terrain, NULL });
    for (int32_t i = 0; i < 2; i++) {
        horse->reins[i] = horse->reins_prev[i] = horse_on_trunk(&horse->gait.pose, REINS_LIE);
    }
    for (int32_t i = 0; i < HORSE_BALLS && !horse->is_there; i++) {
        BodySpawn spawn = body_spawn_sphere(ball_of(horse, i), BALL_M, HORSE_KG / HORSE_BALLS);
        spawn.restitution = 0.1f;
        spawn.kinematic = true;
        horse->balls[i] = bodies_add(bodies, &spawn);
    }
    horse->is_there = true;
}

/* the nearest bank round its home */
static void find_water(Horse *horse, MappedLand land) {
    const int32_t WAYS = 32;
    horse->has_water = false;
    for (float far_m = 2; far_m < WATER_WITHIN_M && land.biomes->biome; far_m += 0.25f) {
        for (int32_t i = 0; i < WAYS; i++) {
            const float way_rad = TAU_F * (float)i / (float)WAYS;
            const Vec2 along = { cosf(way_rad), sinf(way_rad) };
            const Vec2 at = vec2_add(horse->home_m, vec2_scale(along, far_m));
            const float level_m = biomes_water_level_m(land.biomes, land.terrain, at);
            if (level_m > terrain_height(land.terrain, at.x, at.y) + 0.03f) {
                horse->has_water = true;
                horse->water_m = level_m;
                horse->drink_m = vec2_sub(at, vec2_scale(along, LIPS_AHEAD_M));
                horse->drink_rad = way_rad;
                return;
            }
        }
    }
}

void horse_show(Horse *horse, MappedLand land, Vec2 from_m, Vec2 to_m, HorsePace pace) {
    const Vec2 way = vec2_sub(to_m, from_m);
    entity_place(&horse->body, (Vec3){ from_m.x, from_m.y, terrain_height(land.terrain, from_m.x, from_m.y) });
    horse->body.grounded = true;
    horse->walker = (Stepper){ .at_m = from_m,
                               .heading_rad = atan2f(way.y, way.x),
                               .speed_mps = HORSE_SPEEDS[pace].usual_mps };
    const HorseMotion still = { .pos = horse->body.pos, .heading_rad = horse->walker.heading_rad };
    horse_gait_stand(&horse->gait, &still, &(EntitySurroundings){ land.terrain, NULL });
    horse->pace = pace;
    horse->rein.pace = 1 + (int32_t)pace;
    horse->goal_m = to_m;
    horse_change_to(horse, HORSE_PARADES);
}

void horse_step(Horse *horse, Bodies *bodies, const HorseSurroundings *around) {
    if (!horse->is_there) {
        return;
    }
    horse_mind_step(horse, around);
    horse_go(horse, around);
    const HorseMotion motion = { .pos = horse->body.pos,
                                 .vel = horse->body.vel,
                                 .heading_rad = horse->walker.heading_rad,
                                 .turn_radps = horse->walker.turn_radps,
                                 .pace = horse->pace,
                                 .leads_left = horse->leads_left,
                                 .jump = &horse->jump,
                                 .wind_mps = around->wind_mps };
    const HorseBearing bearing = horse_bearing_of(horse);
    const EntitySurroundings among = { around->land.terrain, around->colliders };
    horse_gait_step(&horse->gait, &motion, &bearing, &among, around->dt_s);
    for (int32_t i = 0; i < 2; i++) {
        horse->reins_prev[i] = horse->reins[i];
        horse->reins[i] = horse_on_trunk(&horse->gait.pose, REINS_LIE);
    }
    for (int32_t i = 0; i < HORSE_BALLS; i++) {
        if (horse->balls[i] != BODY_NONE) {
            bodies_carry(bodies, horse->balls[i], bodies_pos_at(bodies, horse->balls[i], 1),
                         ball_of(horse, i), around->dt_s);
        }
    }
}

static Vec3 ball_of(const Horse *horse, int32_t ball) {
    const float along_m = (float)(1 - ball) * BALLS_APART_M, turned = horse->walker.heading_rad;
    const Vec3 at = horse->body.pos;
    return (Vec3){ at.x + cosf(turned) * along_m, at.y + sinf(turned) * along_m, at.z + BALL_UP_M };
}

void horse_keep_out(const Horse *horse, Entity *walker) {
    for (int32_t i = 0; i < HORSE_BALLS && horse->is_there; i++) {
        const Vec3 at = ball_of(horse, i);
        const Vec2 away = { walker->pos.x - at.x, walker->pos.y - at.y };
        const float far_m = vec2_len(away), near_m = walker->radius_m + BALL_M;
        if (far_m >= near_m || far_m == 0 || walker->pos.z > at.z + BALL_M) {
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

int32_t horse_legs_in_grass(const Horse *horse, BodyProxy out_legs[HOOF_COUNT]) {
    const HorseGait *gait = &horse->gait;
    for (int32_t k = 0; k < HOOF_COUNT && horse->is_there; k++) {
        const int32_t knee = horse_leg_joint(k, LEG_LOWER), hoof = horse_leg_joint(k, LEG_HOOF);
        const Vec3 now = vec3_lerp(gait->pose.at[hoof], gait->pose.at[knee], 0.5f);
        const Vec3 before = vec3_lerp(gait->prev.at[hoof], gait->prev.at[knee], 0.5f);
        out_legs[k] = (BodyProxy){ .foot = { now.x, now.y, gait->pose.at[hoof].z },
                                   .vel_mps = vec3_scale(vec3_sub(now, before), SIM_HZ),
                                   .radius_m = LEG_RADIUS_M,
                                   .height_m = HORSE_WITHERS_M };
    }
    return horse->is_there ? HOOF_COUNT : 0;
}

int32_t horse_treads(const Horse *horse, GrassTread out_treads[HOOF_COUNT]) {
    int32_t count = 0;
    for (int32_t k = 0; k < HOOF_COUNT && horse->is_there; k++) {
        const HorseHoof *hoof = &horse->gait.hoof[k];
        if (hoof->planted) {
            const float bears_n =
                HORSE_KG * GRAVITY_MPS2 / (HOOF_COUNT * horse->gait.duty[hoof_is_fore(k)]);
            out_treads[count++] = (GrassTread){ .at_m = { hoof->at.x, hoof->at.y },
                                                .way_mps = walker_vel(&horse->walker),
                                                .half_width_m = HOOF_HALF_M,
                                                .pressure_pa = bears_n / HOOF_M2 };
        }
    }
    return count;
}

uint32_t horse_hash(uint32_t hash, const Horse *horse) {
    if (!horse->is_there) {
        return hash;
    }
    const int32_t whole[] = { (int32_t)horse->mood, (int32_t)horse->pace, horse->leads_left,
                              horse->rein.pace, horse->calls, horse->snorts, horse->way.next,
                              horse->way.count };
    const float parts[] = { horse->mood_s,     horse->until_s,  horse->trust,   horse->alarm,
                            horse->goal_m.x,   horse->goal_m.y, horse->look_rad, horse->rein.way_rad,
                            horse->feared_m.x, horse->feared_m.y };
    hash = fnv1a_bytes(hash, &horse->rng.state, sizeof horse->rng.state);
    hash = fnv1a_bytes(hash, whole, sizeof whole);
    hash = fnv1a_bytes(hash, parts, sizeof parts);
    hash = fnv1a_bytes(hash, &horse->body.pos, sizeof horse->body.pos);
    hash = fnv1a_bytes(hash, &horse->walker, sizeof horse->walker); /* floats only */
    if (horse->jump.does != HORSE_JUMP_NOT) { /* older hashes stand */
        const float jump[] = { (float)horse->jump.does, horse->jump.since_s, horse->jump.up_mps };
        hash = fnv1a_bytes(hash, jump, sizeof jump);
    }
    return horse_gait_hash(hash, &horse->gait);
}
