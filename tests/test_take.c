/* A take: its file, her way through its points, its cues, and how a loop is judged. */
#include "take.h"

#include <string.h>

#include "check.h"
#include "loop_gap.h"

static Take take;
static TakeRun run;
static Scene scene;

static bool begin(const char *const *lines, int32_t count);
static void step_to(float *at_s, float end_s);

TEST(a_take_refuses_what_it_does_not_understand) {
    static const char *const BAD[] = { "go 1",          "go 1 two",     "stop 1 2 0",
                                       "pace 5",        "light by 1 2", "ahead by:2",
                                       "time 400 3",    "dance 1",      "eye 0 1 1 1 1 1 1",
                                       "look 1 2 3 4 5",
                                       "place nowhere 1 2",  "snow 2 5",
                                       "key 1 dance 1 2 3",  "key 1 throw 0 2 3" };
    for (size_t i = 0; i < sizeof BAD / sizeof BAD[0]; i++) {
        take = (Take){ 0 };
        CHECK(!take_parse_line(&take, BAD[i]));
    }
    CHECK(take_parse_line(&take, "  # a remark"));
    CHECK(take_parse_line(&take, "light by:1.5 3 4 # there"));
    CHECK(take.cues[take.cue_count - 1].by_distance);
    CHECK(take_parse_line(&take, "key 5 throw 0.9 3 4"));
    CHECK_INT(take.cues[take.cue_count - 1].key, ACT_THROW);
}

TEST(she_is_seen_through_things_only_in_a_take_that_asks_for_it) {
    take = (Take){ 0 };
    CHECK(take_parse_line(&take, "rain 2") && !take.shows_through);
    CHECK(!take_parse_line(&take, "through 1"));
    CHECK(take_parse_line(&take, "through") && take.shows_through);
}

TEST(she_walks_evenly_stands_and_goes_on_and_no_foot_slides) {
    static const char *const LINES[] = { "pace 1.2", "go 4 0", "stop 4 4 1.5", "go 8 4",
                                         "eye 0 0 0 1 1 0 1" };
    CHECK(begin(LINES, 5));
    float at_s = 0;
    step_to(&at_s, 2);
    float slowest = 9, fastest = 0;
    while (at_s < 3) {
        step_to(&at_s, at_s + SIM_DT_S);
        const Vec3 vel = scene.sim.world.ents[scene.marker].vel;
        slowest = fminf(slowest, vec3_len(vel));
        fastest = fmaxf(fastest, vec3_len(vel));
    }
    CHECK_NEAR(slowest, 1.2f, 0.03f);
    CHECK_NEAR(fastest, 1.2f, 0.03f);
    float stood_s = 0;
    while (at_s < 16) {
        Foot was[SIDE_COUNT];
        memcpy(was, scene.sim.gait.foot, sizeof was);
        step_to(&at_s, at_s + SIM_DT_S);
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const Foot *now = &scene.sim.gait.foot[side];
            if (was[side].planted && now->planted) {
                CHECK_NEAR(vec3_len(vec3_sub(now->sole, was[side].sole)), 0, 1e-4);
            }
        }
        const Entity *her = &scene.sim.world.ents[scene.marker];
        if (vec3_len(her->vel) < 0.02f && at_s < 12) {
            stood_s += SIM_DT_S;
            CHECK_NEAR(her->pos.x - run.from_m.x, 4, 0.2f);
            CHECK_NEAR(her->pos.y - run.from_m.y, 4, 0.2f);
        }
    }
    CHECK(stood_s > 0.7f && stood_s < 2);
    CHECK_NEAR(scene.sim.world.ents[scene.marker].pos.x - run.from_m.x, 8, 0.3f);
    scene_shutdown(&scene);
}

TEST(a_lamp_is_lit_as_she_reaches_it_and_she_looks_at_it) {
    static const char *const LINES[] = { "go 9 0", "light by:1 5 0.5", "out 6 5 0.5",
                                         "look by:2 5 1.5 1.8", "eye 0 0 0 1 1 0 1" };
    CHECK(begin(LINES, 5));
    const LampOrders *orders = &scene.sim.lamp_orders;
    float at_s = 0;
    step_to(&at_s, 2);
    CHECK_INT(orders->count, 0);
    step_to(&at_s, 3.7f);
    CHECK_INT(orders->count, 1);
    CHECK(orders->all[0].burns);
    CHECK(scene.sim.gait.look_rad > 0.4f);
    step_to(&at_s, 6.1f);
    CHECK(!orders->all[0].burns);
    scene_shutdown(&scene);
}

TEST(the_snow_fills_all_her_prints_in_the_seconds_it_is_given) {
    static const char *const LINES[] = { "snow 2 -2", "go 9 0", "fill 4 2", "eye 0 0 0 1 1 0 1" };
    CHECK(begin(LINES, 4));
    const Snow *snow = &scene.sim.snow;
    float at_s = 0;
    step_to(&at_s, 3.9f);
    REQUIRE(snow->trodden > 4);
    const SnowPrint first = snow->prints[1];
    const float deep_m = snow_print_deep_m(snow, &first);
    CHECK(deep_m > 0.02f);
    step_to(&at_s, 5);
    CHECK_NEAR(snow_print_deep_m(snow, &first), deep_m / 2, 0.2f * deep_m);
    step_to(&at_s, 6.1f);
    CHECK_NEAR(snow_print_deep_m(snow, &first), 0, 1e-3);
    scene_shutdown(&scene);
}

TEST(above_a_walk_she_holds_the_run_key_and_the_glare_takes_her_in_its_seconds) {
    static const char *const LINES[] = { "pace 1.2", "go 2 0", "pace 3", "go 30 0", "gone 1 2",
                                         "eye 0 0 0 1 1 0 1" };
    CHECK(begin(LINES, 6));
    Input in;
    take_step(&take, &run, &scene, 0, &in);
    CHECK(!in.held[ACT_RUN]);
    float at_s = 0;
    step_to(&at_s, 0.9f);
    CHECK_NEAR(scene.sim.hero_gone, 0, 1e-6);
    step_to(&at_s, 2);
    CHECK_NEAR(scene.sim.hero_gone, 0.5f, 0.02f);
    step_to(&at_s, 4);
    CHECK_NEAR(scene.sim.hero_gone, 1, 1e-6);
    take_step(&take, &run, &scene, at_s, &in);
    CHECK(in.held[ACT_RUN]);
    scene_shutdown(&scene);
}

TEST(a_loop_is_judged_by_its_light_and_not_by_the_places_of_the_drops) {
    enum { SIDE = 2 * LOOP_SQUARE_PX, BYTES = SIDE * SIDE * 3 };
    static uint8_t first[BYTES], last[BYTES];
    memset(first, 10, BYTES);
    memset(last, 10, BYTES);
    first[0] = 250;
    last[30] = 250; /* the same drop elsewhere */
    CHECK_NEAR(loop_gap(first, last, SIDE, SIDE).worst, 0, 1e-6);
    for (int32_t i = 0; i < LOOP_SQUARE_PX * 3; i++) {
        last[i] = 50;
    }
    last[30] = 50;
    const LoopGap gap = loop_gap(first, last, SIDE, SIDE);
    CHECK_NEAR(gap.worst, 40.0f / LOOP_SQUARE_PX - 240.0f / (BYTES / 4), 0.01f);
    CHECK_INT(gap.worst_x + gap.worst_y, 0);
}

static bool begin(const char *const *lines, int32_t count) {
    take = (Take){ .day = 200, .hour = 21, .lens_deg = 18 };
    for (int32_t i = 0; i < count; i++) {
        if (!take_parse_line(&take, lines[i])) {
            return false;
        }
    }
    const SceneConfig config = { .def = scene_find("flat"),
                                 .sim = { .seed = 7 },
                                 .view = VIEW_WORLD,
                                 .cells_per_metre = 8 };
    if (!scene_init(&scene, &config)) {
        return false;
    }
    take_begin(&take, &run, &scene);
    return true;
}

static void step_to(float *at_s, float end_s) {
    for (; *at_s < end_s; *at_s += SIM_DT_S) {
        Input in;
        take_step(&take, &run, &scene, *at_s, &in);
        scene_step(&scene, &in);
    }
}

/* onestone.take has no way, and the script of its scene took the keys from it: she never threw */
TEST(keys_of_a_take_are_not_those_of_its_scene) {
    Take one;
    REQUIRE(take_load(&one, "onestone"));
    CHECK_INT(one.way_count, 0);
    CHECK(take_leads_her(&one));
    REQUIRE(take_load(&one, "hearth"));
    CHECK(!take_leads_her(&one));
}
