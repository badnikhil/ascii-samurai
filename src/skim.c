#include "skim.h"

#include <math.h>

#include "fnv.h"
#include "sim.h"

#define DEG (PI_F / 180)
#define FIND_M 2.6f  /* a stone so near is one she can go for */
#define AHEAD_M 0.7f /* and she looks for it so far before her */
#define AT_IT_M 0.52f
#define GOES_AT_MOST_S 3.0f
#define SLOW 0.35f /* the last steps */
#define FULL_S 0.9f
#define TIRES_S 1.4f
#define TURNS_RADPS 5.0f
#define STEP_INTO_M 0.30f
#define STEP_INTO_MPS 1.3f
#define STEP_BACK_MPS 0.6f
#define FLIES_AT_MOST_S 12.0f
#define SKIMS_STILL 1e-3f
#define WATCHED_S 3.5f

static bool may_begin(const Sim *sim);
static void go_on(Skim *skim, SkimDoes does);
static void look_for_stone(Sim *sim);
static void go_to_stone(Sim *sim, Input *hers);
static void take_stone(Skim *skim);
static void turn_to_aim(Sim *sim, Vec2 aim);
static void drop_stone(Sim *sim);
static void release_stone(Sim *sim);
static void fly(Sim *sim);
static float water_at_m(const Sim *sim, Vec2 at_m);
static bool lands(Sim *sim);
static void note_touch(Sim *sim, bool sank);

bool skim_is_watched(const Skim *skim, Vec2 *out_way) {
    *out_way = skim->way;
    return skim->watch_s > 0;
}

float skim_wound(float held_s) {
    const float s = clampf(held_s / FULL_S, 0, 1);
    return 0.25f + 0.75f * s;
}

/* A hand's throw: 5 to 12.5 m/s, 4 to 14 turns a second (14 is a champion's: Bocquet 2003). What the
 * hold does to the angles is by feel; the best one is near the 20 degrees that skip slowest. */
SkimThrow skim_throw_for(float held_s, uint32_t chance) {
    const float s = clampf(held_s / FULL_S, 0, 1), tired = fmaxf(held_s - TIRES_S, 0);
    const float by = 2 * unit_from_u32(hash_u32(chance)) - 1;
    const float by_too = 2 * unit_from_u32(hash_u32(chance ^ 0x51u)) - 1;
    return (SkimThrow){
        .speed_mps = lerpf(5, 12.5f, s) * (1 - fminf(0.2f * tired, 0.35f)) * (1 + 0.03f * by_too),
        .rise_rad = lerpf(38, -3, sqrtf(s)) * DEG,
        .attack_rad = (lerpf(42, 16, s) + fminf(30 * tired, 40) + by) * DEG,
        .roll_rad = (0.8f + 0.5f * by_too + fminf(10 * tired, 20)) * DEG,
        .spin_radps = TAU_F * lerpf(4, 14, s),
    };
}

Input sim_skim_decide(Sim *sim, const Input *in) {
    Skim *skim = &sim->skim;
    Input hers = *in;
    if (sim->hero_entity == SIM_NO_HERO) {
        return hers;
    }
    skim->since_s += SIM_DT_S;
    if (skim->has_stone && (in->pressed[ACT_ATTACK] || !may_begin(sim))) {
        drop_stone(sim); /* she needs that hand */
    } else if (in->pressed[ACT_INTERACT] && may_begin(sim) &&
               (skim->does == SKIM_IDLE || skim->does == SKIM_HOLDS)) {
        look_for_stone(sim);
    } else if (skim->does == SKIM_HOLDS && in->held[ACT_THROW]) {
        go_on(skim, SKIM_WINDS);
        skim->held_s = 0;
    }
    if (skim->does == SKIM_WINDS) {
        skim->held_s += SIM_DT_S;
        skim->way = in->aim;
        turn_to_aim(sim, in->aim);
        if (!in->held[ACT_THROW]) {
            go_on(skim, SKIM_FLINGS);
            const Vec2 way = vec2_scale(in->aim, STEP_INTO_M * skim_wound(skim->held_s));
            hero_take_step(&sim->hero, way, STEP_INTO_MPS);
        }
    }
    if (skim->does != SKIM_IDLE) {
        hers.pressed[ACT_THROW] = hers.released[ACT_THROW] = false;
    }
    if (skim->does == SKIM_GOES) {
        go_to_stone(sim, &hers);
    } else if (skim->does == SKIM_BENDS || skim->does >= SKIM_WINDS) {
        hers.move = (Vec2){ 0, 0 };
        hers.pressed[ACT_JUMP] = hers.pressed[ACT_ATTACK] = false;
    }
    static const Posture OF[] = { POSTURE_FREE,  POSTURE_FREE,  POSTURE_BENT,
                                  POSTURE_HOLDS, POSTURE_WOUND, POSTURE_THROWN };
    skim_pose_step(&skim->pose, OF[skim->does], skim->since_s, skim_wound(skim->held_s), SIM_DT_S);
    return hers;
}

static bool may_begin(const Sim *sim) {
    return sim->sword.move == MOVE_SHEATHED && !sim->sit.sits && !sim->duel.runs &&
           sim->world.ents[sim->hero_entity].grounded;
}

static void go_on(Skim *skim, SkimDoes does) {
    skim->does = does;
    skim->since_s = 0;
}

static Vec2 her_place(const Sim *sim) {
    const Vec3 at = sim->world.ents[sim->hero_entity].pos;
    return (Vec2){ at.x, at.y };
}

static void look_for_stone(Sim *sim) {
    Skim *skim = &sim->skim;
    const Vec2 ahead = { cosf(sim->hero.heading_rad), sinf(sim->hero.heading_rad) };
    const Vec2 at = vec2_add(her_place(sim), vec2_scale(ahead, AHEAD_M));
    const int32_t nth = shore_nearest(&skim->shore, at, FIND_M);
    if (nth < 0) {
        return;
    }
    const LooseStone found = skim->shore.near[nth];
    if (skim->has_stone) {
        drop_stone(sim);
    }
    skim->wanted = found;
    go_on(skim, SKIM_GOES);
}

/* any key that moves her calls it off */
static void go_to_stone(Sim *sim, Input *hers) {
    Skim *skim = &sim->skim;
    const Vec3 stone = skim->wanted.at;
    const Vec2 to = vec2_sub((Vec2){ stone.x, stone.y }, her_place(sim));
    const float far_m = vec2_len(to);
    if (vec2_len(hers->move) > 0 || skim->since_s > GOES_AT_MOST_S) {
        go_on(skim, SKIM_IDLE);
        return;
    }
    turn_to_aim(sim, vec2_scale(to, 1 / fmaxf(far_m, SKIMS_STILL)));
    if (far_m > AT_IT_M) {
        hers->move = vec2_scale(to, (far_m > 2 * AT_IT_M ? 2 * SLOW : SLOW) / far_m);
        return;
    }
    const float off_rad = remainderf(sim->hero.facing_rad - sim->hero.heading_rad, TAU_F);
    if (fabsf(off_rad) < 20 * DEG) {
        go_on(skim, SKIM_BENDS);
    }
}

static void take_stone(Skim *skim) {
    for (int32_t i = 0; i < skim->shore.count; i++) {
        const LooseStone *one = &skim->shore.near[i];
        if (one->col == skim->wanted.col && one->row == skim->wanted.row) {
            shore_take(&skim->shore, i);
            skim->has_stone = true;
            return;
        }
    }
}

static void turn_to_aim(Sim *sim, Vec2 aim) {
    const float gap_rad = remainderf(atan2f(aim.y, aim.x) - sim->hero.facing_rad, TAU_F);
    const float most_rad = TURNS_RADPS * SIM_DT_S;
    sim->hero.facing_rad =
        remainderf(sim->hero.facing_rad + clampf(gap_rad, -most_rad, most_rad), TAU_F);
}

static void lay_in_pool(Sim *sim, const StoneShape *shape, Vec3 at, Vec3 vel) {
    const BodySpawn stone = body_spawn_sphere(at, 0.5f * shape->thick_m, shape->mass_kg);
    stones_add_as(&sim->stones, &sim->bodies, &stone, vel);
}

static void drop_stone(Sim *sim) {
    Skim *skim = &sim->skim;
    lay_in_pool(sim, &skim->wanted.shape, skim_pose_hand(&sim->gait.body, 1),
                sim->world.ents[sim->hero_entity].vel);
    skim->has_stone = false;
    go_on(skim, SKIM_IDLE);
}

void sim_skim_step(Sim *sim) {
    Skim *skim = &sim->skim;
    if (sim->hero_entity == SIM_NO_HERO) {
        return;
    }
    const bool goes_on = skim->does >= SKIM_WINDS || skim->flies;
    skim->watch_s = goes_on ? WATCHED_S : fmaxf(skim->watch_s - SIM_DT_S, 0);
    shore_look_round(&skim->shore, sim_land(sim), sim->seed, her_place(sim));
    if (skim->does == SKIM_BENDS && skim->since_s >= SKIM_BEND_S) {
        take_stone(skim);
        go_on(skim, skim->has_stone ? SKIM_HOLDS : SKIM_IDLE);
    }
    if (skim->does == SKIM_FLINGS) {
        if (skim->has_stone && skim->since_s >= SKIM_RELEASE_S) {
            release_stone(sim);
        }
        if (skim->since_s >= SKIM_FLING_S) { /* and back to where she stood */
            const float back_m = -STEP_INTO_M * skim_wound(skim->held_s);
            hero_take_step(&sim->hero, vec2_scale(skim->way, back_m), STEP_BACK_MPS);
            go_on(skim, SKIM_IDLE);
        }
    }
    if (skim->flies) {
        fly(sim);
    }
}

static void release_stone(Sim *sim) {
    Skim *skim = &sim->skim;
    const SkimThrow how =
        skim_throw_for(skim->held_s, hash2_u32(skim->thrown++, 0, sim->seed ^ 0x5714u));
    const float heading = sim->hero.facing_rad, level = how.speed_mps * cosf(how.rise_rad);
    const Vec3 vel = { level * cosf(heading), level * sinf(heading),
                       how.speed_mps * sinf(how.rise_rad) };
    skim->flight = skim_begin(&skim->wanted.shape, skim_pose_hand(&sim->gait.body, 1),
                              vec3_add(vel, sim->world.ents[sim->hero_entity].vel));
    skim_set_attitude(&skim->flight, how.attack_rad, how.roll_rad, how.spin_radps);
    skim->flight_was = skim->flight.at;
    skim->has_stone = false;
    skim->thrown_from = her_place(sim);
    skim->flies = true;
    skim->flown_s = 0;
}

static void fly(Sim *sim) {
    Skim *skim = &sim->skim;
    SkimFlight *stone = &skim->flight;
    skim->flight_was = stone->at;
    skim->flown_s += SIM_DT_S;
    const float water_m = water_at_m(sim, (Vec2){ stone->at.x, stone->at.y });
    const SkimEvent event = skim_step(stone, water_m, SIM_DT_S);
    if (event != SKIM_FLIES) {
        note_touch(sim, event == SKIM_SANK);
    }
    skim->flies = event != SKIM_SANK && !lands(sim) && skim->flown_s < FLIES_AT_MOST_S;
}

/* ponytail: the water is a level mirror, also the sea and a river; waves that trip the stone need a
 * height that moves, which the sim does not have */
static float water_at_m(const Sim *sim, Vec2 at_m) {
    const KoiPond *pond = &sim->koi.pond;
    if (pond->half_m.x > 0) {
        return koi_shore(pond, at_m) < 1 ? pond->surface_m : SKIM_NO_WATER;
    }
    if (!sim->biomes.biome) {
        return SKIM_NO_WATER;
    }
    const float level_m = biomes_water_level_m(&sim->biomes, &sim->terrain, at_m);
    return level_m > terrain_height(&sim->terrain, at_m.x, at_m.y) ? level_m : SKIM_NO_WATER;
}

/* On dry ground or against something solid it is a stone like any other. */
static bool lands(Sim *sim) {
    const SkimFlight *stone = &sim->skim.flight;
    const float half_m = 0.5f * stone->shape.thick_m;
    const Vec3 from = sim->skim.flight_was;
    const ShapePath path = { from, vec3_sub(stone->at, from), half_m };
    ColliderHit hit;
    if (colliders_sweep(&sim->colliders, &path, 0, &hit)) {
        lay_in_pool(sim, &stone->shape, vec3_add(from, vec3_scale(path.by, hit.share)), stone->vel);
        return true;
    }
    const float ground_m = terrain_height(&sim->terrain, stone->at.x, stone->at.y);
    if (stone->at.z > ground_m + half_m) {
        return false;
    }
    if (water_at_m(sim, (Vec2){ stone->at.x, stone->at.y }) > stone->at.z) {
        note_touch(sim, true); /* it lies on the bed of the shallows */
        return true;
    }
    const Vec3 at = { stone->at.x, stone->at.y, ground_m + half_m };
    lay_in_pool(sim, &stone->shape, at, stone->vel);
    return true;
}

static void note_touch(Sim *sim, bool sank) {
    Skim *skim = &sim->skim;
    const SkimFlight *stone = &skim->flight;
    const float had = vec3_dot(stone->came_in, stone->came_in);
    const float has = sank ? 0 : vec3_dot(stone->vel, stone->vel);
    const Vec2 at = { stone->at.x, stone->at.y };
    skim->touches[skim->touched++ % SKIM_TOUCHES] =
        (SkimTouch){ .at = { at.x, at.y, water_at_m(sim, at) },
                     .mps = { stone->came_in.x, stone->came_in.y },
                     .energy_j = 0.5f * stone->shape.mass_kg * fmaxf(had - has, 0),
                     .step = sim->clock.step,
                     .sank = sank };
}

/* field by field; what lies on the shore follows from the seed, the place and what was taken */
uint32_t skim_hash(const Skim *skim) {
    const LooseStones *shore = &skim->shore;
    const SkimFlight *f = &skim->flight;
    const int32_t whole[] = { (int32_t)skim->does, skim->has_stone,        skim->flies,
                              skim->thrown,        (int32_t)skim->touched, shore->taken_count,
                              skim->wanted.col,    skim->wanted.row,       f->is_wet };
    const float parts[] = { skim->since_s,     skim->held_s,      skim->flown_s,
                            shore->around_m.x, shore->around_m.y, f->push_ns,
                            skim->way.x,       skim->way.y,       skim->watch_s };
    const Vec3 ways[] = { f->at, f->vel, f->up, f->momentum, f->came_in };
    uint32_t hash = fnv1a_bytes(skim_pose_hash(&skim->pose), whole, sizeof whole);
    hash = fnv1a_bytes(hash, parts, sizeof parts);
    hash = fnv1a_bytes(hash, ways, sizeof ways);
    return fnv1a_bytes(hash, shore->taken, sizeof shore->taken);
}
