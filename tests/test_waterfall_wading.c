#include <math.h>
#include <stdlib.h>

#include "check.h"

#include "fall_sound.h"
#include "scene.h"
#include "waterfall_fixture.h"

#define SECONDS(s) ((int32_t)((s) * SIM_HZ))
#define WALK_MPS 1.35f

typedef struct { /* what the water of a run did to her */
    float slowest_mps, heaviest_n, deepest_m, lowest_sink_m;
    Vec2 ends; /* waterfall_local */
} Bath;

static Vec2 her_local(const Sim *sim);
static Bath wade(Scene *scene, Vec2 to_local, int32_t steps);
static bool walk_line(Sim *sim, Vec2 from_m, Vec2 to_m);
static bool walk_to(Sim *sim, Vec2 to_m);
static SoundSides heard_at(const Valley *there, Vec2 local, float height_m, SoundBed *out_hiss);

TEST(she_wades_slowly_is_pressed_down_under_it_and_comes_through_behind) {
    Scene *scene = at_the_fall();
    REQUIRE(scene);
    const Bath in = wade(scene, (Vec2){ 3.4f, -0.4f }, SECONDS(14));
    CHECK(in.deepest_m > 0.7f);
    CHECK(in.heaviest_n < 1);
    CHECK_NEAR(in.ends.x, 3.4, 0.4);
    const Bath under = wade(scene, (Vec2){ 0.2f, 0.6f }, SECONDS(16));
    /* what comes down on her in a second, times its speed: kg/s m/s. Half of her weight at least */
    CHECK(under.heaviest_n > 250 && under.heaviest_n < 900);
    CHECK(under.lowest_sink_m > 0.05f);
    CHECK(under.slowest_mps < 0.35f);
    CHECK(under.ends.x < 0.75f); /* behind the sheet, which lands at 1.6 */
    const Bath behind = wade(scene, (Vec2){ 0.2f, 0.4f }, SECONDS(3));
    CHECK(behind.heaviest_n < 60);
    const Bath out = wade(scene, (Vec2){ 7.6f, -2.6f }, SECONDS(25));
    CHECK(out.ends.x > 6.8f); /* and out again */
    scene_shutdown(scene);
}

/* against a column that stands free in the basin: she comes no nearer than her own width lets her
 */
TEST(columns_are_solid) {
    Scene *scene = at_the_fall();
    REQUIRE(scene);
    const FallRock *rock = &scene->sim.fall_rock;
    int32_t tried = 0;
    for (int32_t i = 0; i < rock->count && tried < 3; i++) {
        const FallColumn *column = &rock->columns[i];
        const Vec2 local = waterfall_local(&scene->sim.waterfall, column->at);
        const Vec2 before = { local.x + 1.6f, local.y * 0.75f };
        const Vec2 from = waterfall_world(&scene->sim.waterfall, before);
        if (local.x < 1.5f || local.x > 6 || column->top_m < scene->sim.waterfall.level_m + 1 ||
            fall_rock_at(rock, from) || waterfall_before_face_m(before) < 0.8f) {
            continue;
        }
        tried++;
        sim_place_hero(&scene->sim, from);
        float nearest_m = INFINITY;
        for (int32_t step = 0; step < SECONDS(3); step++) {
            const Vec3 at = scene->sim.world.ents[scene->sim.hero_entity].pos;
            const Vec2 way = vec2_sub(column->at, (Vec2){ at.x, at.y });
            nearest_m = fminf(nearest_m, vec2_len(way));
            Input in = input_neutral();
            in.move = vec2_norm(way);
            sim_step(&scene->sim, &in);
        }
        CHECK(nearest_m > 0.4f);
    }
    CHECK(tried > 0);
    scene_shutdown(scene);
}

TEST(water_only_ever_slows_her) {
    CHECK_NEAR(fall_pace_factor(6.5f, 0, 0), 1, 0); /* not a hair on dry ground */
    float last = 1.01f;
    for (float depth_m = 0; depth_m < 1.1f; depth_m += 0.1f) {
        const float factor = fall_pace_factor(WALK_MPS, depth_m, 0);
        CHECK(factor < last && factor > 0.3f);
        last = factor;
    }
    CHECK(fall_pace_factor(WALK_MPS, 0.9f, 500) < 0.6f * fall_pace_factor(WALK_MPS, 0.9f, 0));
    /* nobody runs through water to the chest */
    CHECK(4.5f * fall_pace_factor(4.5f, 0.9f, 0) < 1.0f);
}

/* thrown level through the sheet half way up, and beside it */
TEST(a_stone_thrown_into_it_is_carried_down) {
    Scene *scene = at_the_fall();
    REQUIRE(scene);
    Sim *sim = &scene->sim;
    const Waterfall *fall = &sim->waterfall;
    float past_m[2];
    for (int32_t aside = 0; aside < 2; aside++) {
        const Vec2 from = waterfall_world(fall, (Vec2){ 4.0f, aside ? 3.9f : -1.6f });
        const Vec3 at = { from.x, from.y, fall->level_m + 0.45f * fall->high_m };
        BodySpawn stone = body_spawn_sphere(at, 0.035f, 0.45f);
        stone.vel_mps = (Vec3){ -6 * fall->way.x, -6 * fall->way.y, 0 };
        const BodyId id = bodies_add(&sim->bodies, &stone);
        REQUIRE(id != BODY_NONE);
        float lowest_mps = 0;
        const Input still = input_neutral();
        for (int32_t i = 0; i < 26; i++) {
            scene_step(scene, &still);
            lowest_mps = fminf(lowest_mps, sim->bodies.vel_z[id]);
        }
        past_m[aside] = -lowest_mps;
        bodies_remove(&sim->bodies, id);
    }
    CHECK(past_m[0] > past_m[1] + 1.0f); /* it fell faster in the water */
    scene_shutdown(scene);
}

/* the way in along the stream, from the gate of the village, and the way round to the lip */
TEST(she_can_walk_there_and_up_to_the_lip) {
    static Sim sim;
    REQUIRE(sim_init(&sim, &(SimConfig){ .seed = SEED, .ground = SIM_GROUND_ISLAND }));
    sim_set_hero(&sim, world_add_entity(&sim.world, (Vec3){ 0 }, HERO_RADIUS_M, HERO_HEIGHT_M));
    const Vec2 shore = waterfall_shore(&sim.waterfall);
    CHECK(walk_line(&sim, VILLAGE_GATE_M, shore));
    const uint32_t steps = sim_step_count(&sim);
    CHECK(steps < (uint32_t)SECONDS(200)); /* two to three minutes */
    const Vec2 over = waterfall_world(&sim.waterfall, (Vec2){ -6.0f, 5.0f });
    CHECK(walk_line(&sim, shore, over));
    sim_shutdown(&sim);
}

TEST(its_roar_carries_and_its_hiss_does_not) {
    const Valley *there = valley();
    SoundBed near_hiss, far_hiss, behind_hiss;
    const SoundSides near = heard_at(there, (Vec2){ 8, 0 }, 1.6f, &near_hiss);
    const SoundSides far = heard_at(there, (Vec2){ 45, 0 }, 1.6f, &far_hiss);
    const SoundSides behind = heard_at(there, (Vec2){ 0.2f, 0 }, 1.6f, &behind_hiss);
    CHECK(near.left > 3 * far.left && far.left > 1e-3f);
    CHECK(near_hiss.pa.left / near.left > 3 * far_hiss.pa.left / far.left);
    CHECK(behind_hiss.noise.high_hz < 0.5f * near_hiss.noise.high_hz);
    CHECK(behind_hiss.pa.left / behind.left < 0.6f * near_hiss.pa.left / near.left);
    const SoundSides beside = heard_at(there, (Vec2){ 10, 25 }, 1.6f, &near_hiss);
    CHECK(fabsf(beside.left - beside.right) > 0.1f * beside.left);
}

static Vec2 her_local(const Sim *sim) {
    const Vec3 at = sim->world.ents[sim->hero_entity].pos;
    return waterfall_local(&sim->waterfall, (Vec2){ at.x, at.y });
}

/* the keys towards a place, let go when she is there */
static Bath wade(Scene *scene, Vec2 to_local, int32_t steps) {
    Sim *sim = &scene->sim;
    Bath bath = { .slowest_mps = 9 };
    for (int32_t i = 0; i < steps; i++) {
        const Entity *she = &sim->world.ents[sim->hero_entity];
        const Vec2 to = waterfall_world(&sim->waterfall, to_local);
        const Vec2 way = { to.x - she->pos.x, to.y - she->pos.y };
        Input in = input_neutral();
        const bool goes = vec2_len(way) > 0.15f;
        in.move = goes ? vec2_norm(way) : (Vec2){ 0, 0 };
        sim_step(sim, &in);
        const FallWater water = sim_fall_water(sim);
        const float load_n = fall_weight_n(&water, she->pos, she->radius_m, she->height_m);
        bath.deepest_m = fmaxf(bath.deepest_m, fall_depth_m(&water, she->pos));
        bath.heaviest_n = fmaxf(bath.heaviest_n, load_n);
        bath.lowest_sink_m = fmaxf(bath.lowest_sink_m, sim->gait.stance.sink_m);
        if (goes && load_n > 100) {
            bath.slowest_mps = fminf(bath.slowest_mps, hypotf(she->vel.x, she->vel.y));
        }
    }
    bath.ends = her_local(sim);
    return bath;
}

/* along the cheapest way that the ways of the island know, with her own legs */
static bool walk_line(Sim *sim, Vec2 from_m, Vec2 to_m) {
    static Vec2 line[FOOTWAY_MOST_POINTS];
    FootwayGround ground;
    Footways ways;
    const FootwayPlan plan = { SEED, { 446, 330 }, 16, { 584, 372 } };
    if (!footway_ground_init(&ground, &sim->terrain, &plan) ||
        !footways_find(&ways, &ground, to_m)) {
        return false;
    }
    const int32_t count = footways_line(&ways, from_m, line);
    footways_free(&ways);
    footway_ground_free(&ground);
    sim_place_hero(sim, from_m);
    bool arrives = count > 0;
    for (int32_t i = 1; i < count && arrives; i++) {
        arrives = walk_to(sim, line[i]);
    }
    return arrives && walk_to(sim, to_m);
}

static bool walk_to(Sim *sim, Vec2 to_m) {
    for (int32_t i = 0; i < SECONDS(12); i++) {
        const Vec3 at = sim->world.ents[sim->hero_entity].pos;
        const Vec2 way = { to_m.x - at.x, to_m.y - at.y };
        if (vec2_len(way) < 0.6f) {
            return true;
        }
        Input in = input_neutral();
        in.move = vec2_norm(way);
        sim_step(sim, &in);
    }
    const Vec2 local = her_local(sim);
    printf("    she stands still at %.1f, %.1f of the fall\n", (double)local.x, (double)local.y);
    return false;
}

static SoundSides heard_at(const Valley *there, Vec2 local, float height_m, SoundBed *out_hiss) {
    const Vec2 at = waterfall_world(&there->fall, local);
    const Ears ears = { { at.x, at.y, there->fall.level_m + height_m }, { 0.866f, -0.5f } };
    const FallWater water = { &there->fall, &there->flow, &there->terrain };
    SoundBed roar;
    fall_sound_hear(&water, &ears, &roar, out_hiss);
    return roar.pa;
}
