/* J on the way up to a thing: from any pace and at any moment the cut meets it or free air, soon,
 * and nothing ends inside. And the steps she takes for it end where the ground holds her. */
#include "check.h"

#include "clock.h"
#include "hero_distance.h"
#include "hero_sword_hold.h"
#include "rng.h"
#include "sim.h"

#define MAP_POSTS 256
#define START_M 128.0f
#define ROOM_M 0.8f     /* that she keeps with the sword in her hands */
#define REACH_M 0.95f   /* nearer than this the blade meets it for certain */
#define STRIKE_J 5.0f   /* less is a touch */
#define SLOWEST_S 1.05f /* running in she has to come to a stop first, and to step back */
#define DRAWN_S 0.42f
#define AFTER_J_S 2.0f
#define LEAP_MPS 7.0f

typedef struct {
    Sim sim;
    Input in;
    ColliderId thing;
    float stands_x;
    float aside_m; /* of her way there the thing stands */
} Yard;

typedef enum { AT_POST, AT_WALL, AT_ROCK, AT_STONE_POST, THING_COUNT } Thing;
typedef enum { WALKS, RUNS, SPRINTS, PACE_COUNT } Pace;

typedef struct { /* one way up to a thing */
    Thing thing;
    Pace pace;
    float j_at_m; /* J is pressed when it is so near */
    bool sword_out, keeps_key;
} Arrival;

typedef struct {
    int32_t strikes;
    float strike_s;   /* from J to the first one; below 0 without */
    float strike_j;   /* what the blade spent in it */
    float cut_room_m; /* as the edge looked straight ahead */
    float deepest_m;  /* the blade in it, once she stands again */
    float leaps_mps;  /* the tip, by so much faster than in the step before, outside the blow */
    float tip_mps;    /* then */
} Arrived;

static bool yard_setup(Yard *yard);
static void yard_teardown(Yard *yard);
static void place(Yard *yard, Thing thing, float gap_m);
static void take_sword_out(Yard *yard);
static void go(Yard *yard, Pace pace);
static Arrived arrive(Yard *yard, const Arrival *arrival);
static void note(const Yard *yard, float since_j_s, Arrived *out);
static void step(Yard *yard, bool cuts);
static float room_m(const Yard *yard);
static float depth_m(const Yard *yard);
static void fall_off_behind(Yard *yard, float slope);

FIXTURE(Yard, yard_setup, yard_teardown)

TEST_F(Yard, j_at_any_moment_of_the_way_there_strikes_it_or_free_air) {
    Rng rng;
    rng_seed(&rng, 5);
    int32_t strikes = 0;
    const int32_t arrivals = test_share(240);
    for (int32_t i = 0; i < arrivals; i++) {
        const Pace pace = (Pace)(i / THING_COUNT % PACE_COUNT);
        const float from_m = pace == WALKS ? 1.6f : 2.6f;
        const Arrival arrival = { (Thing)(i % THING_COUNT), pace, rng_range(&rng, 0.23f, from_m),
                                  rng_unit(&rng) < 0.5f, rng_unit(&rng) < 0.5f };
        const Arrived end = arrive(fixture, &arrival);
        strikes += end.strike_s >= 0;
        CHECK(end.cut_room_m > REACH_M || end.strike_j > STRIKE_J);
        CHECK(end.strike_s < (arrival.sword_out ? DRAWN_S : SLOWEST_S));
        CHECK_NEAR(end.deepest_m, 0, 0.005);
    }
    CHECK(strikes > arrivals / 2);
}

/* the draw has begun when she sees that she cannot stop: she raises the sword on her way back */
TEST_F(Yard, draw_without_room_goes_over_into_a_raised_cut) {
    for (float at_m = 1.3f; at_m < 1.65f; at_m += 0.05f) {
        const Arrival arrival = { AT_WALL, RUNS, at_m, false, true };
        const Arrived end = arrive(fixture, &arrival);
        CHECK(end.strike_s > 0 && end.strike_s < SLOWEST_S);
        CHECK(end.leaps_mps < LEAP_MPS);
    }
}

/* with the key held into it, and again and again; and with the sword away she walks up to it */
TEST_F(Yard, j_while_she_leans_on_the_key_strikes_every_time) {
    fixture->aside_m = 0.03f; /* she could slide round a post */
    for (int32_t thing = 0; thing < THING_COUNT; thing++) {
        place(fixture, (Thing)thing, 1.5f);
        take_sword_out(fixture);
        go(fixture, WALKS);
        for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
            step(fixture, false);
        }
        CHECK_NEAR(room_m(fixture), ROOM_M, 0.1);
        CHECK(depth_m(fixture) < 0.005f);
        Arrived end = { .strike_s = -1 };
        for (int32_t i = 0; i < 6 * SIM_HZ; i++) {
            step(fixture, i % SIM_HZ == 0);
            note(fixture, 0, &end);
        }
        CHECK_INT(end.strikes, 6);
        CHECK(end.strike_j > 6 * STRIKE_J);
        CHECK_NEAR(fixture->sim.world.ents[0].pos.y, START_M, 0.05);
        fixture->in.pressed[ACT_SHEATHE] = true;
        step(fixture, false);
        fixture->in.pressed[ACT_SHEATHE] = false;
        for (int32_t i = 0; i < 4 * SIM_HZ; i++) {
            step(fixture, false);
        }
        CHECK(thing != AT_WALL || room_m(fixture) < 0.35f);
    }
}

/* however the key looks at it, a little past square or a little short of it */
TEST_F(Yard, key_along_a_thing_takes_her_along_it_in_the_cut) {
    static const float KEY_DEG[] = { 70, 80, 89, 91, 100 };
    for (int32_t i = 0; i < 5; i++) {
        place(fixture, AT_WALL, 0.6f);
        const float key_rad = KEY_DEG[i] * RAD_PER_DEG;
        step(fixture, true);
        fixture->in.move = (Vec2){ cosf(key_rad), sinf(key_rad) };
        for (int32_t k = 0; k < SIM_HZ / 4; k++) {
            step(fixture, false);
        }
        CHECK(fixture->sim.world.ents[0].vel.y > 0.7f);
    }
}

/* at a run aslant to it, and she looks past it */
TEST_F(Yard, she_runs_no_nearer_to_a_wall_at_her_side) {
    place(fixture, AT_WALL, 1.4f);
    take_sword_out(fixture);
    fixture->in.move = (Vec2){ 0.57f, -0.82f };
    fixture->in.held[ACT_RUN] = true;
    fixture->sim.world.ents[0].pos.y += 2;
    for (int32_t i = 0; i < 2 * SIM_HZ && fixture->sim.world.ents[0].pos.y > START_M - 1; i++) {
        step(fixture, false);
        CHECK(room_m(fixture) > ROOM_M - 0.25f);
    }
    CHECK(room_m(fixture) < ROOM_M + 0.2f);
}

/* what she cannot do in a jump she is not asked for */
TEST_F(Yard, in_the_air_the_keys_are_hers) {
    place(fixture, AT_WALL, ROOM_M - 0.1f);
    take_sword_out(fixture);
    Entity body = fixture->sim.world.ents[0];
    const Swordswoman she = { &fixture->sim.hero, &fixture->sim.sword, &body };
    const EntitySurroundings around = { &fixture->sim.terrain, &fixture->sim.colliders };
    fixture->in.move = (Vec2){ 1, 0 };
    CHECK_NEAR(hero_keep_distance(&she, &around, &fixture->in).move.x, 0, 0);
    body.grounded = false;
    CHECK_NEAR(hero_keep_distance(&she, &around, &fixture->in).move.x, 1, 0);
}

/* that the last cut had to wait does not count for this one */
TEST_F(Yard, each_cut_waits_for_itself) {
    place(fixture, AT_WALL, 0.23f);
    fixture->sim.sword.waited_s = 1;
    step(fixture, true);
    CHECK(fixture->sim.sword.waited_s < 0.05f);
}

/* it need not stand on the ground */
TEST_F(Yard, she_makes_room_before_a_thing_at_her_chest) {
    place(fixture, AT_POST, 5);
    colliders_remove(&fixture->sim.colliders, fixture->thing);
    const Shape ball = shape_ball((Vec3){ START_M + 0.6f, START_M, 1.35f }, 0.2f);
    fixture->thing = colliders_add(&fixture->sim.colliders, &ball, &SURFACE_STONE);
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture, i == 0);
    }
    CHECK_NEAR(room_m(fixture), ROOM_M, 0.1);
}

/* she brakes and goes back without turning away from it */
TEST_F(Yard, she_looks_at_it_while_she_makes_room) {
    place(fixture, AT_POST, 3);
    go(fixture, RUNS);
    while (room_m(fixture) > 0.95f) {
        step(fixture, false);
    }
    fixture->in.move = (Vec2){ 0, 0 };
    float back_mps = 0;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture, i == 0);
        back_mps = fmaxf(back_mps, -fixture->sim.world.ents[0].vel.x);
        CHECK_NEAR(fixture->sim.gait.facing_rad, 0, 0.02);
        CHECK_NEAR(fixture->sim.world.ents[0].pos.y, START_M, 0.02);
    }
    CHECK(back_mps > 1.5f);
    CHECK_NEAR(room_m(fixture), ROOM_M, 0.1);
}

/* on a slope that would not hold her, and on the edge of a block */
TEST_F(Yard, she_steps_over_no_edge) {
    static const float FROM_M[] = { 0.3f, 0.4f, 0.5f, 0.7f };
    for (int32_t i = 0; i < 8; i++) {
        fall_off_behind(fixture, i < 4 ? 1.0f : 50.0f);
        fixture->stands_x = START_M + FROM_M[i % 4];
        place(fixture, AT_POST, 0.24f);
        for (int32_t k = 0; k < 5 * SIM_HZ; k++) {
            step(fixture, k % SIM_HZ == 0);
        }
        CHECK_NEAR(fixture->sim.world.ents[0].pos.z, 0, 0.02);
    }
    fall_off_behind(fixture, 0);
    colliders_remove(&fixture->sim.colliders, fixture->thing);
    const Shape block =
        shape_wall((Vec3){ fixture->stands_x, START_M, 0 }, (Vec2){ 0.8f, 0.8f }, 1);
    fixture->thing = colliders_add(&fixture->sim.colliders, &block, &SURFACE_STONE);
    fixture->sim.world.ents[0].pos.z = 1;
    const float from_x = fixture->sim.world.ents[0].pos.x;
    for (int32_t k = 0; k < 6 * SIM_HZ; k++) {
        step(fixture, k > SIM_HZ && k % SIM_HZ == 0);
    }
    CHECK_NEAR(fixture->sim.world.ents[0].pos.z, 1, 0.02);
    CHECK(fixture->sim.world.ents[0].pos.x > from_x + 0.1f);
}

static bool yard_setup(Yard *yard) {
    if (!sim_init_with_terrain(&yard->sim, &(SimConfig){ .seed = 1 }, MAP_POSTS, MAP_POSTS)) {
        return false;
    }
    const Vec3 start = { START_M, START_M, 0 };
    sim_set_hero(&yard->sim, world_add_entity(&yard->sim.world, start, 0.22f, 1.65f));
    yard->in = input_neutral();
    yard->thing = COLLIDER_NONE;
    yard->stands_x = START_M;
    return true;
}

static void yard_teardown(Yard *yard) {
    sim_shutdown(&yard->sim);
}

/* she stands before it, the sword in its sheath */
static void place(Yard *yard, Thing thing, float gap_m) {
    Sim *sim = &yard->sim;
    if (yard->thing != COLLIDER_NONE) {
        colliders_remove(&sim->colliders, yard->thing);
    }
    sim->hero.facing_rad = 0;
    sim_place_hero(sim, (Vec2){ yard->stands_x, START_M });
    hero_sword_put_on(&sim->sword, &sim->gait.body);
    const Vec3 at = { yard->stands_x + gap_m, START_M + yard->aside_m, 0 };
    const Shape shapes[THING_COUNT] = {
        [AT_POST] = shape_post((Vec3){ at.x + 0.08f, at.y, 0 }, 0.08f, 2),
        [AT_WALL] = shape_wall((Vec3){ at.x + 0.4f, at.y, 0 }, (Vec2){ 0.4f, 1.5f }, 2),
        [AT_ROCK] = shape_ball((Vec3){ at.x + 0.45f, at.y, 0.9f }, 0.45f),
        [AT_STONE_POST] = shape_post((Vec3){ at.x + 0.15f, at.y, 0 }, 0.15f, 2),
    };
    yard->thing = colliders_add(&sim->colliders, &shapes[thing],
                                thing == AT_POST ? &SURFACE_WOOD : &SURFACE_STONE);
    yard->in = input_neutral();
    step(yard, false);
}

static void take_sword_out(Yard *yard) {
    hero_sword_begin(&yard->sim.sword, MOVE_GUARD, 0);
    step(yard, false);
}

static void go(Yard *yard, Pace pace) {
    yard->in = input_neutral();
    yard->in.move = (Vec2){ 1, 0 };
    yard->in.held[ACT_RUN] = pace != WALKS;
    yard->sim.hero.sprints = pace == SPRINTS;
}

static Arrived arrive(Yard *yard, const Arrival *arrival) {
    place(yard, arrival->thing, arrival->j_at_m + (arrival->pace == WALKS ? 1 : 5));
    if (arrival->sword_out) {
        take_sword_out(yard);
    }
    go(yard, arrival->pace);
    for (int32_t i = 0; i < 4 * SIM_HZ && room_m(yard) > arrival->j_at_m; i++) {
        step(yard, false);
    }
    Arrived end = { .strike_s = -1, .cut_room_m = 9 };
    if (!arrival->keeps_key) {
        yard->in = input_neutral();
    }
    for (int32_t i = 0; i < AFTER_J_S * SIM_HZ; i++) {
        step(yard, i == 0);
        note(yard, (float)(i + 1) * SIM_DT_S, &end);
    }
    end.deepest_m = depth_m(yard);
    return end;
}

static void note(const Yard *yard, float since_j_s, Arrived *out) {
    const HeroSword *sword = &yard->sim.sword;
    const SwordSweep *s = &sword->sweep;
    const bool is_ahead = (s->tip.y - START_M) * (s->prev_tip.y - START_M) <= 0;
    if (s->cutting && is_ahead) {
        out->cut_room_m = fminf(out->cut_room_m, room_m(yard));
    }
    if (!s->cutting && sword->steps_since_strike > SIM_HZ / 4) {
        out->leaps_mps = fmaxf(out->leaps_mps, s->tip_mps - out->tip_mps);
    }
    out->tip_mps = s->tip_mps;
    if (sword->steps_since_strike > 0) {
        return;
    }
    out->strikes += sword->last_strike.kind != STRIKE_THROUGH;
    out->strike_s = out->strike_s < 0 ? since_j_s : out->strike_s;
    out->strike_j += sword->last_strike.energy_j;
}

static void step(Yard *yard, bool cuts) {
    yard->in.pressed[ACT_ATTACK] = cuts;
    sim_step(&yard->sim, &yard->in);
}

static float room_m(const Yard *yard) {
    const Vec3 at = yard->sim.world.ents[0].pos;
    const Shape *thing = &colliders_get(&yard->sim.colliders, yard->thing)->shape;
    return shape_footprint_gap(thing, (Vec2){ at.x, at.y }).gap_m;
}

static float depth_m(const Yard *yard) {
    const SwordSweep *s = &yard->sim.sword.sweep;
    return fmaxf(-blade_gap_m(&(BladeLine){ s->base, s->tip }, &yard->sim.colliders), 0);
}

/* so steep, west of START_M */
static void fall_off_behind(Yard *yard, float slope) {
    Terrain *terrain = &yard->sim.terrain;
    for (int32_t i = 0; i < MAP_POSTS * MAP_POSTS; i++) {
        const float beyond_m = START_M - (float)(i % MAP_POSTS);
        terrain->height[i] = -fminf(fmaxf(beyond_m, 0) * slope, 20);
    }
    terrain_update_height_bounds(terrain);
}
