/* The waterfall: where it is cut into the island, that nothing else of the island changes, its
 * rock, the ways of its water, what the water does to her and to stones, and its sound. */
#include "check.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "fall_sound.h"
#include "look_scene.h"
#include "physics_constants.h"
#include "scene.h"

#define SEED 7u
#define NO_FALL_SEED 11u
#define POSTS (ISLAND_POSTS * ISLAND_POSTS)
#define HOME_M ((Vec2){ ISLAND_HOME_X_M, ISLAND_HOME_Y_M })
#define VILLAGE_GATE_M ((Vec2){ 554.5f, 409.6f })
#define SECONDS(s) ((int32_t)((s) * SIM_HZ))
#define WALK_MPS 1.35f

typedef struct {
    Terrain terrain;
    Biomes biomes;
    Waterfall fall;
    FallRock rock;
    FallFlow flow;
    float *before_m; /* the land as biomes_make left it */
} Valley;

typedef struct { /* what the water of a run did to her */
    float slowest_mps, heaviest_n, deepest_m, lowest_sink_m;
    Vec2 ends; /* waterfall_local */
} Bath;

static const Valley *valley(void);
static bool valley_make(Valley *made, uint32_t seed);
static void valley_free(Valley *made);
static int32_t faults_of_the_stream(const Valley *there);
static Scene *at_the_fall(void);
static bool walk_line(Sim *sim, Vec2 from_m, Vec2 to_m);
static bool walk_to(Sim *sim, Vec2 to_m);
static bool stands_out_near(const Valley *there, Vec2 off);
static Bath wade(Scene *scene, Vec2 to_local, int32_t steps);
static Vec2 her_local(const Sim *sim);
static float lane_speed_down(const FallFlow *flow, int32_t lane, int32_t moment);
static SoundSides heard_at(const Valley *there, Vec2 local, float height_m, SoundBed *out_hiss);

TEST(seed_7_has_its_fall_and_keeps_it) {
    const Valley *there = valley();
    REQUIRE(there->fall.is_there);
    CHECK_GOLDEN("waterfall_of_seed_7", there->fall.hash);
    CHECK_GOLDEN("rock_of_seed_7", there->rock.hash);
    const Vec2 lip = { there->fall.lip.x, there->fall.lip.y };
    CHECK(vec2_len(vec2_sub(lip, VILLAGE_GATE_M)) < 180);
    CHECK(there->fall.high_m >= 7 && there->fall.high_m <= 10);
    /* towards the camera, which looks 60 degrees north of east */
    CHECK(-there->fall.way.x * 0.5f - there->fall.way.y * 0.866f > 0.9f);
}

TEST(only_the_gorge_is_lower_and_nothing_is_higher) {
    const Valley *there = valley();
    const Vec2 lip = { there->fall.lip.x, there->fall.lip.y };
    int32_t changed = 0;
    bool rises = false, is_far = false, on_a_path = false;
    for (int32_t post = 0; post < POSTS; post++) {
        const float now_m = there->terrain.height[post], was_m = there->before_m[post];
        const Vec2 at = { (float)(post % ISLAND_POSTS), (float)(post / ISLAND_POSTS) };
        rises = rises || now_m > was_m;
        if (now_m < was_m) {
            changed++;
            is_far = is_far || vec2_len(vec2_sub(at, lip)) > 100;
            on_a_path = on_a_path || there->biomes.biome[post] == BIOME_PATH ||
                        there->biomes.biome[post] == BIOME_VILLAGE;
        }
    }
    CHECK(!rises);
    CHECK(!is_far);
    CHECK(!on_a_path);
    CHECK(changed > 300 && changed < 2500);
}

/* on islands of other seeds: the paths of the map were laid before the gorge */
TEST(no_gorge_cuts_a_path) {
    static const uint32_t SEEDS[] = { 13, 27, 14 }; /* there the best place of all would cut one */
    int32_t falls = 0;
    for (int32_t k = 0; k < 3; k++) {
        static Valley other;
        REQUIRE(valley_make(&other, SEEDS[k]));
        const PathSpan last = other.biomes.paths[PLACE_COUNT - 1];
        int32_t cut = 0;
        for (int32_t i = 0; i < last.first + last.count; i++) {
            const Vec2 at = other.biomes.path_points[i];
            const int32_t post = (int32_t)(at.x + 0.5f) + (int32_t)(at.y + 0.5f) * ISLAND_POSTS;
            cut += other.terrain.height[post] < other.before_m[post] - 0.1f;
        }
        CHECK_INT(cut, 0);
        for (int32_t lane = 0; lane < FALL_LANES; lane++) { /* and all its water has a place */
            CHECK(other.flow.lands_s[lane] < (FALL_MOMENTS - 0.5f) * FALL_MOMENT_S);
        }
        falls += other.fall.is_there;
        valley_free(&other);
    }
    CHECK_INT(falls, 3);
}

/* on every island: the stream has water wherever it runs, stays out of the rock, and lies over its
 * bed. The first ones bent away, ran into the columns, lost their water or cut a path. */
TEST(streams_of_many_islands_hold_their_water) {
    static const uint32_t FIRST[] = { 47, 36, 32, 14, 2, 24 };
    for (int32_t k = 0; k < test_part(60); k++) {
        static Valley other;
        const uint32_t seed = k < 6 ? FIRST[k] : (uint32_t)k + 1;
        REQUIRE(valley_make(&other, seed));
        const int32_t faults = faults_of_the_stream(&other);
        if (faults > 0) {
            printf("    seed %u\n", seed);
        }
        CHECK_INT(faults, 0);
        valley_free(&other);
    }
}

/* it wells up as a trickle and swells, not at its full width out of the leaves */
TEST(stream_begins_narrow_at_a_spring) {
    const Waterfall *fall = &valley()->fall;
    const FallLinePoint spring = fall->line[0];
    CHECK(spring.along_m < -20);
    CHECK(spring.half_m < 0.2f);
    const Terrain *t = &valley()->terrain;
    const int32_t post = (int32_t)spring.at.x + (int32_t)spring.at.y * ISLAND_POSTS;
    CHECK_NEAR(terrain_height(t, spring.at.x, spring.at.y), valley()->before_m[post], 0.1);
    for (int32_t i = 1; fall->line[i].along_m < -7; i++) {
        CHECK(fall->line[i].half_m >= fall->line[i - 1].half_m - 0.05f);
    }
}

TEST(a_seed_without_a_fit_valley_is_left_as_it_was) {
    static Valley other;
    REQUIRE(valley_make(&other, NO_FALL_SEED));
    CHECK(!other.fall.is_there);
    CHECK_INT(other.rock.count, 0);
    CHECK_INT(memcmp(other.before_m, other.terrain.height, POSTS * sizeof *other.before_m), 0);
    float level_m;
    CHECK(!waterfall_level_at(&other.fall, HOME_M, &level_m));
    CHECK_NEAR(waterfall_draws_the_eye(&other.fall, HOME_M), 0, 0);
    valley_free(&other);
}

/* along the middle of the stream: the lip over the pool by the height of the fall at once, and from
 * there on the bed and the level never rise again */
TEST(the_stream_falls_once_and_then_runs_downhill) {
    const Waterfall *fall = &valley()->fall;
    const Vec2 before = waterfall_world(fall, (Vec2){ -4.5f, 0 });
    const Vec2 behind = waterfall_world(fall, (Vec2){ 3.0f, 0 });
    const Terrain *t = &valley()->terrain;
    CHECK(terrain_height(t, before.x, before.y) - terrain_height(t, behind.x, behind.y) >
          fall->high_m - 0.3f);
    for (int32_t i = 1; i < fall->line_count; i++) {
        CHECK(fall->line[i].level_m <= fall->line[i - 1].level_m + 1e-4f);
    }
    const FallLinePoint last = fall->line[fall->line_count - 1];
    CHECK(terrain_height(t, last.at.x, last.at.y) < last.level_m); /* there the old bed goes on */
}

TEST(the_pool_holds_its_water_and_is_nowhere_over_her_chest) {
    const Valley *there = valley();
    float deepest_m = 0;
    for (int32_t i = 0; i < 400; i++) {
        const float turn = TAU_F * (float)(i % 40) / 40, far = (float)(i / 40) / 9;
        const Vec2 local = { FALL_POOL_AT_M + far * FALL_POOL_LONG_M * cosf(turn),
                             far * FALL_POOL_WIDE_M * sinf(turn) };
        const Vec2 at = waterfall_world(&there->fall, local);
        const float ground_m = terrain_height(&there->terrain, at.x, at.y);
        deepest_m = fmaxf(deepest_m, there->fall.level_m - ground_m);
    }
    CHECK(deepest_m > 0.8f && deepest_m < 1.0f);
}

/* no gap to look or to step through: over the face every point lies in a column */
TEST(the_face_is_closed_rock_with_a_hollow_behind_the_water) {
    const Valley *there = valley();
    int32_t open = 0;
    for (int32_t i = 0; i < 120; i++) {
        const float y = -5.9f + 0.1f * (float)i;
        bool is_closed = false;
        for (float x = -4.6f; x < 1.5f && !is_closed; x += 0.1f) {
            const Vec2 at = waterfall_world(&there->fall, (Vec2){ x, y });
            const FallColumn *column = fall_rock_at(&there->rock, at);
            is_closed = column && column->top_m > there->fall.lip.z - 1 &&
                        column->foot_m < there->fall.level_m;
        }
        open += !is_closed;
    }
    CHECK_INT(open, 0);
    const FallColumn *roof =
        fall_rock_at(&there->rock, waterfall_world(&there->fall, (Vec2){ -1.0f, 0 }));
    REQUIRE(roof);
    CHECK(roof->foot_m > there->fall.level_m + 2.5f); /* she stands upright under it */
    CHECK(roof->top_m > there->fall.lip.z - 0.2f);
}

/* v = sqrt(2 g h), for lanes that strike nothing on their way */
TEST(water_falls_as_fast_as_anything_falls) {
    const FallFlow *flow = &valley()->flow;
    const float high_m = valley()->fall.high_m;
    int32_t free_lanes = 0;
    for (int32_t lane = 0; lane < FALL_LANES; lane++) {
        const int32_t last = (int32_t)(flow->lands_s[lane] / FALL_MOMENT_S) - 1;
        const float down_m = -flow->way[lane][last].at.z;
        const float wanted = sqrtf(2 * GRAVITY_MPS2 * down_m);
        if (lane_speed_down(flow, lane, last) > 0.9f * wanted) {
            free_lanes++;
            CHECK_NEAR(lane_speed_down(flow, lane, last), wanted, 0.4);
        }
        CHECK_NEAR(flow->way[lane][FALL_MOMENTS - 1].at.z, -high_m, 1e-3);
    }
    CHECK(free_lanes > FALL_LANES / 3);
    CHECK(free_lanes < FALL_LANES); /* ledges stop the others */
    CHECK(flow->strike_count > 4);
}

TEST(all_of_the_stream_comes_down) {
    const FallFlow *flow = &valley()->flow;
    float sum = 0;
    for (int32_t lane = 0; lane < FALL_LANES; lane++) {
        sum += flow->share[lane];
        CHECK(flow->share[lane] >= 0);
        CHECK(flow->lands_s[lane] < 2.5f ||
              flow->share[lane] * FALL_LANES < 0.03f); /* the period of a sign in fall_water.glsl */
    }
    CHECK_NEAR(sum, 1, 1e-4);
    /* on level ground at a free edge v = sqrt(g d) / 0.715 */
    CHECK_NEAR(flow->lip_mps * flow->lip_deep_m * 0.715f * 2 * FALL_LIP_HALF_M,
               valley()->fall.flow_m3s, 0.01);
}

/* Columns that stand out of the stream part it: dry lanes behind them, tongues between. */
TEST(stones_at_the_edge_part_the_sheet) {
    const Valley *there = valley();
    const FallFlow *flow = &there->flow;
    int32_t tongues = 0, dry_rows = 0;
    bool was_wet = false;
    float least = INFINITY, most = -INFINITY;
    for (int32_t lane = 0; lane < FALL_LANES; lane++) {
        const Vec3 at = flow->way[lane][0].at;
        const Vec2 off = { at.x, at.y };
        const float edge_m = vec2_dot(off, there->fall.way);
        const bool is_wet = flow->share[lane] * FALL_LANES > 0.1f;
        tongues += is_wet && !was_wet;
        was_wet = is_wet;
        least = fminf(least, edge_m);
        most = fmaxf(most, edge_m);
        if (!is_wet && lane > 2 && lane < FALL_LANES - 3) {
            dry_rows++;
            CHECK(stands_out_near(there, off));
        }
    }
    CHECK(tongues >= 3);
    CHECK(dry_rows > 6 && dry_rows < FALL_LANES / 2);
    CHECK(most - least > 0.4f); /* and the edge is no straight line */
}

/* as much goes over as comes, at the depth that a broad crest asks for */
TEST(stream_stands_as_high_as_its_edge_makes_it) {
    const Valley *there = valley();
    CHECK(there->flow.level_m > 0.08f && there->flow.level_m < 0.3f);
    static FallFlow fuller;
    Waterfall fall = there->fall;
    fall.flow_m3s *= 2;
    fall_flow_make(&fuller, &fall, &there->rock);
    CHECK(fuller.level_m > there->flow.level_m + 0.03f);
}

TEST(rain_makes_it_fuller_up_to_a_limit) {
    Waterfall fall = valley()->fall;
    waterfall_follow_rain(&fall, 0);
    CHECK_NEAR(fall.fullness, 1, 0);
    waterfall_follow_rain(&fall, 10);
    const float after_a_shower = fall.fullness;
    waterfall_follow_rain(&fall, 60);
    CHECK(after_a_shower > 1.2f && fall.fullness > after_a_shower && fall.fullness < 3);
}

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

/* The pool lies 7 m under the stream at the lip: what it mirrors must not hang between the two. */
TEST(mirror_lies_in_the_pool_also_from_behind_the_water) {
    static LookScene look;
    Scene *scene = at_the_fall();
    REQUIRE(scene && look_scene_init(&look));
    const Waterfall *fall = &scene->sim.waterfall;
    static const Vec2 PLACES[] = { { -1.2f, 0.2f }, { 3, 0 }, { 6, -1 }, { -5.2f, 0 } };
    for (int32_t i = 0; i < 4; i++) {
        sim_place_hero(&scene->sim, waterfall_world(fall, PLACES[i]));
        const LookFrom from = {
            &scene->sim, &scene->orbit, &scene->eye, NIGHT_DARK, 1, 1.6f, NULL
        };
        look_scene_collect(&look, &from);
        CHECK(look.has_mirror);
        const float wanted_m = i < 3 ? fall->level_m : fall->lip.z + 0.25f;
        CHECK_NEAR(look.mirror_m, wanted_m, i < 3 ? 0.3 : 0.45); /* up there the stream is steep */
    }
    look_scene_shutdown(&look);
    scene_shutdown(scene);
}

/* what floats on the pool goes round in it or out over the sill, and through no shore */
TEST(foam_keeps_to_the_water) {
    static LookFall look;
    const Valley *there = valley();
    look_fall_collect(&look, &there->fall, &there->rock);
    REQUIRE(look.is_there);
    int32_t ashore = 0, still = 0;
    for (int32_t i = 0; i < POOL_WAYS * POOL_MOMENTS; i++) {
        const PoolMoment moment = look.pool[i];
        const Vec2 local = waterfall_local(&there->fall, (Vec2){ there->fall.lip.x + moment.at.x,
                                                                 there->fall.lip.y + moment.at.y });
        ashore += local.x < 6 && waterfall_in_pool(local) < -0.12f;
        still += vec2_len(moment.mps) < 0.01f;
    }
    CHECK(ashore < POOL_WAYS * POOL_MOMENTS / 100);
    CHECK(still < POOL_WAYS * POOL_MOMENTS / 20);
    look_fall_free(&look);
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

static bool valley_make(Valley *made, uint32_t seed) {
    memset(made, 0, sizeof *made);
    made->before_m = malloc(POSTS * sizeof *made->before_m);
    if (!made->before_m || !terrain_generate(&made->terrain, seed) ||
        !biomes_make(&made->biomes, &made->terrain, &(PlacesConfig){ seed, HOME_M })) {
        return false;
    }
    memcpy(made->before_m, made->terrain.height, POSTS * sizeof *made->before_m);
    waterfall_make(&made->fall, &made->terrain, &made->biomes);
    fall_rock_make(&made->rock, &made->fall, &made->terrain);
    fall_flow_make(&made->flow, &made->fall, &made->rock);
    return true;
}

static void valley_free(Valley *made) {
    free(made->before_m);
    biomes_free(&made->biomes);
    terrain_shutdown(&made->terrain);
}

/* points without a level, in a column, or under the ground */
static int32_t faults_of_the_stream(const Valley *there) {
    int32_t faults = 0;
    for (int32_t i = 0; i < there->fall.line_count; i++) {
        const FallLinePoint point = there->fall.line[i];
        const float ground_m = terrain_height(&there->terrain, point.at.x, point.at.y);
        float level_m;
        if (point.along_m > -5 && point.along_m < 1) {
            continue; /* it runs over the columns there */
        }
        faults += !waterfall_level_at(&there->fall, point.at, &level_m);
        faults += point.along_m > 1 && ground_m > point.level_m;
        faults += point.along_m > 8 && fall_rock_at(&there->rock, point.at) != NULL;
    }
    return faults;
}

/* made once for all tests of this file */
static const Valley *valley(void) {
    static Valley made;
    if (!made.before_m && !valley_make(&made, SEED)) {
        abort();
    }
    return &made;
}

/* the caller shuts it down */
static Scene *at_the_fall(void) {
    static Scene scene;
    const SceneConfig config = { .def = scene_find("waterfall"),
                                 .sim = { .seed = SEED },
                                 .view = VIEW_WORLD,
                                 .cells_per_metre = 16 };
    return scene_init(&scene, &config) ? &scene : NULL;
}

/* a column higher than the stream, between a metre behind the edge and the edge */
static bool stands_out_near(const Valley *there, Vec2 off) {
    for (float on_m = -0.7f; on_m < 1; on_m += 0.05f) {
        const Vec2 at = vec2_add(vec2_add((Vec2){ there->fall.lip.x, there->fall.lip.y }, off),
                                 vec2_scale(there->fall.way, on_m));
        const FallColumn *column = fall_rock_at(&there->rock, at);
        if (column && column->top_m > there->fall.lip.z + there->flow.level_m) {
            return true;
        }
    }
    return false;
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

static float lane_speed_down(const FallFlow *flow, int32_t lane, int32_t moment) {
    const float before = flow->way[lane][moment - 1].at.z, after = flow->way[lane][moment].at.z;
    return (before - after) / FALL_MOMENT_S;
}

static SoundSides heard_at(const Valley *there, Vec2 local, float height_m, SoundBed *out_hiss) {
    const Vec2 at = waterfall_world(&there->fall, local);
    const Ears ears = { { at.x, at.y, there->fall.level_m + height_m }, { 0.866f, -0.5f } };
    const FallWater water = { &there->fall, &there->flow, &there->terrain };
    SoundBed roar;
    fall_sound_hear(&water, &ears, &roar, out_hiss);
    return roar.pa;
}
