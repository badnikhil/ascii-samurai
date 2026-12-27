/* hero_sword_fixture: what the tests of hero_sword share: test_hero_sword.c,
 * test_hero_sword_arms.c. */
#ifndef HERO_SWORD_FIXTURE_H
#define HERO_SWORD_FIXTURE_H
#include "check.h"

#include "clock.h"
#include "rng.h"
#include "sim.h"

#define MAP_POSTS 256
#define START_M 128.0f
#define PLAY_STEPS test_share(3 * 60 * SIM_HZ)

typedef struct {
    Sim sim;
    Input in;
} Fencer;

typedef struct {
    Vec3 pos;
    float heading_rad;
} Place;

static inline const HeroSword *sword_of(const Fencer *f);
static inline bool fencer_setup(Fencer *fixture);
static inline void fencer_teardown(Fencer *fixture);
static inline void step(Fencer *f);
static inline void press(Fencer *f, Action key);
static inline void wait_steps(Fencer *f, int32_t steps);
static inline void walk(Fencer *f, bool runs);
static inline bool come_to(Fencer *f, SwordMoveId move);
static inline void press_at_random(Fencer *f, Rng *rng);
static inline float own_mps(const Fencer *f, const Place *her, Vec3 before, Vec3 now);
static inline float fastest_joint_mps(const Fencer *f, const Place *her);

static inline const HeroSword *sword_of(const Fencer *f) {
    return &f->sim.sword;
}

static inline bool fencer_setup(Fencer *fixture) {
    const SimConfig config = { .seed = 1 };
    if (!sim_init_with_terrain(&fixture->sim, &config, MAP_POSTS, MAP_POSTS)) {
        return false;
    }
    const Vec3 start = { START_M, START_M, 0 };
    sim_set_hero(&fixture->sim, world_add_entity(&fixture->sim.world, start, 0.22f, 1.65f));
    fixture->sim.outfit = (HeroCloth){ 0 }; /* saves time: her clothes move nothing */
    wait_steps(fixture, 10);
    return true;
}

static inline void fencer_teardown(Fencer *fixture) {
    sim_shutdown(&fixture->sim);
}

static inline void step(Fencer *f) {
    sim_step(&f->sim, &f->in);
    memset(f->in.pressed, 0, sizeof f->in.pressed);
}

static inline void press(Fencer *f, Action key) {
    f->in.pressed[key] = true;
    step(f);
}

static inline void wait_steps(Fencer *f, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        step(f);
    }
}

static inline void walk(Fencer *f, bool runs) {
    f->in.move = (Vec2){ 1, 0 };
    f->in.held[ACT_RUN] = runs;
}

/* two seconds are more than any move takes */
static inline bool come_to(Fencer *f, SwordMoveId move) {
    for (int32_t i = 0; i < 2 * SIM_HZ && f->sim.sword.move != move; i++) {
        step(f);
    }
    return f->sim.sword.move == move;
}

/* another way to go about every second, the sword more often */
static inline void press_at_random(Fencer *f, Rng *rng) {
    if (rng_unit(rng) < 1.0f / SIM_HZ) {
        const float way_rad = TAU_F * rng_unit(rng);
        const bool stands = rng_unit(rng) < 0.4f;
        f->in.move = stands ? (Vec2){ 0, 0 } : (Vec2){ cosf(way_rad), sinf(way_rad) };
        f->in.held[ACT_RUN] = rng_unit(rng) < 0.5f;
    }
    f->in.pressed[ACT_ATTACK] = rng_unit(rng) < 3.0f / SIM_HZ;
    f->in.pressed[ACT_SHEATHE] = rng_unit(rng) < 0.5f / SIM_HZ;
}

/* how fast it goes against her, who walks and turns herself */
static inline float own_mps(const Fencer *f, const Place *her, Vec3 before, Vec3 now) {
    const Vec3 pos = f->sim.world.ents[0].pos, arm = vec3_sub(before, her->pos);
    const float turn_rad = f->sim.gait.heading_rad - her->heading_rad;
    const float c = cosf(turn_rad), s = sinf(turn_rad);
    const Vec3 carried = { arm.x * c - arm.y * s, arm.x * s + arm.y * c, arm.z };
    return vec3_len(vec3_sub(now, vec3_add(pos, carried))) * SIM_HZ;
}

/* of the trunk and the arms: the legs are the gait's */
static inline float fastest_joint_mps(const Fencer *f, const Place *her) {
    const Skeleton *body = &f->sim.gait.body;
    float most_mps = 0;
    for (int32_t i = 0; i < JOINT_HIP; i++) {
        most_mps = fmaxf(most_mps, own_mps(f, her, body->prev[i], body->joint[i]));
    }
    return most_mps;
}
#endif
