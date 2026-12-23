/* Where she cannot go: walls, posts, rock too steep for her shoes, the edge of deep water. Her legs
 * make no step that does not carry her, and she goes along what bars her way when she can. */
#include "check.h"

#include <math.h>

#include "sim.h"

#define POSTS 128
#define START_M 64.0f
#define BAR_M 66.0f /* what bars her way begins here, to the north */
#define SETTLE_STEPS (4 * SIM_HZ)
#define WATCH_S 6
#define WATCH_STEPS (WATCH_S * SIM_HZ)
#define SHORTEST_STEP_M 0.06f
#define RIGHT_ANGLE_RAD (PI_F / 2)

typedef struct {
    Sim sim;
} Place;

static bool place_setup(Place *p);
static void place_teardown(Place *p);
static void start(Place *p);
static void add_wall(Place *p, Vec2 middle, Vec2 half_m);
static void add_post(Place *p, Vec2 at);
static void raise_rock(Place *p, float rise);
static void sink_into_the_sea(Place *p);
static Input key(float way_rad, bool runs);
static void hold(Place *p, Input in, int32_t steps);
static int32_t lifts_in_watch(Place *p, Input in);
static void check_no_step_on_the_spot(Place *p, float way_rad);
static Vec3 at(const Place *p);
static Vec2 forward_of(const BodyAxes *axes, const HeroGait *gait);

FIXTURE(Place, place_setup, place_teardown)

/* square on, and nearly so: then she slides along it very slowly */
TEST_F(Place, she_does_not_walk_on_the_spot_against_a_wall) {
    add_wall(fixture, (Vec2){ START_M, BAR_M }, (Vec2){ 30, 0.1f });
    for (int32_t degrees = 0; degrees <= 6; degrees += 2) {
        check_no_step_on_the_spot(fixture, RIGHT_ANGLE_RAD + (float)degrees * PI_F / 180);
    }
}

TEST_F(Place, she_does_not_walk_on_the_spot_against_posts) {
    add_post(fixture, (Vec2){ START_M, BAR_M });
    check_no_step_on_the_spot(fixture, RIGHT_ANGLE_RAD);
    add_post(fixture, (Vec2){ START_M - 0.35f, BAR_M });
    add_post(fixture, (Vec2){ START_M + 0.35f, BAR_M });
    check_no_step_on_the_spot(fixture, RIGHT_ANGLE_RAD - 0.03f);
}

TEST_F(Place, she_does_not_walk_on_the_spot_in_a_corner) {
    add_wall(fixture, (Vec2){ START_M, BAR_M }, (Vec2){ 3, 0.1f });
    add_wall(fixture, (Vec2){ START_M + 1, START_M }, (Vec2){ 0.1f, 3 });
    check_no_step_on_the_spot(fixture, RIGHT_ANGLE_RAD / 2);
}

TEST_F(Place, she_does_not_walk_on_the_spot_before_rock) {
    static const float RISES[] = { 0.62f, 0.64f, 0.66f, 0.75f, 1, 2 };
    for (size_t i = 0; i < sizeof RISES / sizeof RISES[0]; i++) {
        raise_rock(fixture, RISES[i]);
        check_no_step_on_the_spot(fixture, RIGHT_ANGLE_RAD);
        check_no_step_on_the_spot(fixture, RIGHT_ANGLE_RAD + 0.03f);
    }
}

TEST_F(Place, she_does_not_walk_on_the_spot_at_the_edge_of_deep_water) {
    sink_into_the_sea(fixture);
    check_no_step_on_the_spot(fixture, RIGHT_ANGLE_RAD);
    check_no_step_on_the_spot(fixture, RIGHT_ANGLE_RAD + 0.09f);
}

/* she gets up on it by the speed she has, cannot stay, and is down again */
TEST_F(Place, a_run_up_rock_ends_in_a_slip_back) {
    raise_rock(fixture, 0.9f);
    float highest_m = 0;
    for (int32_t step = 0; step < 6 * SIM_HZ; step++) {
        hold(fixture, key(RIGHT_ANGLE_RAD, true), 1);
        highest_m = fmaxf(highest_m, at(fixture).z);
    }
    CHECK(highest_m > 0.5f);
    CHECK(at(fixture).z < 0.2f);
}

/* and she looks where he wants to go */
TEST_F(Place, rock_leads_her_along_when_the_key_points_partly_along_it) {
    raise_rock(fixture, 1);
    const float slant_rad = RIGHT_ANGLE_RAD - 30 * PI_F / 180;
    hold(fixture, key(slant_rad, false), SETTLE_STEPS);
    const Vec3 before = at(fixture);
    hold(fixture, key(slant_rad, false), 4 * SIM_HZ);
    /* half of her walk, as along a wall */
    CHECK_NEAR((at(fixture).x - before.x) / 4, 0.5f * HERO_WALK_MPS, 0.05f);
    CHECK_NEAR(at(fixture).y, before.y, 0.05f);
    CHECK_NEAR(sim_hero_motion(&fixture->sim).facing_rad, slant_rad, 1e-3f);
}

TEST_F(Place, what_holds_her_she_climbs) {
    raise_rock(fixture, 0.58f);
    hold(fixture, key(RIGHT_ANGLE_RAD, false), SETTLE_STEPS);
    const float before_m = at(fixture).y;
    const int32_t lifts = lifts_in_watch(fixture, key(RIGHT_ANGLE_RAD, false));
    const float came_m = at(fixture).y - before_m;
    CHECK_NEAR(came_m, WATCH_S * HERO_WALK_MPS * hero_slope_factor(0.58f), 0.02f);
    CHECK((float)lifts < came_m / 0.11f); /* slow, but no tripping */
}

TEST_F(Place, she_strives_only_against_what_holds_her) {
    const Sim *sim = &fixture->sim;
    add_wall(fixture, (Vec2){ START_M, BAR_M }, (Vec2){ 30, 0.1f });
    for (int32_t step = 0; step < SIM_HZ / 2; step++) { /* setting out is no striving */
        hold(fixture, key(-RIGHT_ANGLE_RAD, step < SIM_HZ / 4), 1);
        CHECK(vec2_len(sim_hero_motion(sim).strives) < 0.1f);
    }
    for (int32_t step = 0; step < 4 * SIM_HZ; step++) { /* nor is turning about at a run */
        hold(fixture, key(0, true), step == 0 ? SIM_HZ : 0);
        hold(fixture, key(PI_F, true), 1);
        CHECK(vec2_len(sim_hero_motion(sim).strives) < 0.1f);
    }
    Input jump = input_neutral(); /* nor a key she cannot follow in the air */
    hold(fixture, jump, 2 * SIM_HZ);
    jump.pressed[ACT_JUMP] = true;
    hold(fixture, jump, 1);
    hold(fixture, key(0, false), SIM_HZ / 2);
    CHECK(!sim_hero_motion(sim).grounded);
    CHECK(vec2_len(sim_hero_motion(sim).strives) < 0.1f);
    hold(fixture, key(RIGHT_ANGLE_RAD, false), 6 * SIM_HZ);
    CHECK_NEAR(sim_hero_motion(sim).strives.y, 1, 0.02);
    CHECK_NEAR(sim_hero_motion(sim).strives.x, 0, 0.02);
    hold(fixture, input_neutral(), SIM_HZ);
    CHECK_NEAR(vec2_len(sim_hero_motion(sim).strives), 0, 0.02);
}

/* her palms are at the wall, not in it, and she stands upright again when the key is let go */
TEST_F(Place, she_leans_in_with_her_hands_before_her) {
    const HeroGait *gait = &fixture->sim.gait;
    add_wall(fixture, (Vec2){ START_M, BAR_M }, (Vec2){ 30, 0.1f });
    hold(fixture, key(RIGHT_ANGLE_RAD, false), 6 * SIM_HZ);
    const float face_m = BAR_M - 0.1f;
    CHECK(gait->body.chest.up.y > 0.05f);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        CHECK_NEAR(gait->body.joint[joint_of(JOINT_HAND, side)].y, face_m - 0.04f, 0.05f);
    }
    hold(fixture, input_neutral(), 2 * SIM_HZ);
    CHECK(gait->body.chest.up.y < 0.01f);
    CHECK(gait->body.joint[joint_of(JOINT_HAND, SIDE_LEFT)].z < at(fixture).z + 0.9f);
}

TEST_F(Place, she_bends_to_the_slope_she_climbs) {
    const HeroGait *gait = &fixture->sim.gait;
    hold(fixture, key(RIGHT_ANGLE_RAD, false), SIM_HZ);
    const float level = forward_of(&gait->body.chest, gait).y, level_hips_m = gait->hips_m;
    raise_rock(fixture, 0.55f);
    hold(fixture, key(RIGHT_ANGLE_RAD, false), 6 * SIM_HZ);
    CHECK(forward_of(&gait->body.chest, gait).y > level + 0.2f);
    CHECK(gait->hips_m < level_hips_m - 0.03f);
    hold(fixture, key(-RIGHT_ANGLE_RAD, false), SIM_HZ); /* not going down */
    CHECK(forward_of(&gait->body.chest, gait).y < 0.1f);
}

static bool place_setup(Place *p) {
    if (!sim_init_with_terrain(&p->sim, &(SimConfig){ .seed = 1 }, POSTS, POSTS)) {
        return false;
    }
    sim_set_hero(&p->sim, world_add_entity(&p->sim.world, (Vec3){ START_M, START_M, 0 },
                                           HERO_RADIUS_M, HERO_HEIGHT_M));
    start(p);
    return true;
}

static void place_teardown(Place *p) {
    sim_shutdown(&p->sim);
}

/* her clothes move nothing here and would take most of the time */
static void start(Place *p) {
    sim_place_hero(&p->sim, (Vec2){ START_M, START_M });
    p->sim.outfit = (HeroCloth){ 0 };
}

static void add_wall(Place *p, Vec2 middle, Vec2 half_m) {
    const Shape wall = shape_wall((Vec3){ middle.x, middle.y, 0 }, half_m, 2.2f);
    REQUIRE(colliders_add(&p->sim.colliders, &wall, &SURFACE_WOOD) != COLLIDER_NONE);
}

static void add_post(Place *p, Vec2 at_m) {
    const Shape post = shape_post((Vec3){ at_m.x, at_m.y, 0 }, 0.1f, 2.2f);
    REQUIRE(colliders_add(&p->sim.colliders, &post, &SURFACE_WOOD) != COLLIDER_NONE);
}

/* level to BAR_M, then up to the north */
static void raise_rock(Place *p, float rise) {
    Terrain *t = &p->sim.terrain;
    for (int32_t y = 0; y < POSTS; y++) {
        for (int32_t x = 0; x < POSTS; x++) {
            t->height[x + y * POSTS] = rise * fmaxf((float)y - BAR_M, 0);
        }
    }
    terrain_update_height_bounds(t);
    start(p);
}

/* down to the north, with waves in the bed */
static void sink_into_the_sea(Place *p) {
    Terrain *t = &p->sim.terrain;
    t->sea_level_m = 0;
    for (int32_t y = 0; y < POSTS; y++) {
        for (int32_t x = 0; x < POSTS; x++) {
            t->height[x + y * POSTS] = -0.4f * ((float)y - START_M) + 0.1f * sinf((float)x);
        }
    }
    terrain_update_height_bounds(t);
}

static Input key(float way_rad, bool runs) {
    Input in = input_neutral();
    in.move = (Vec2){ cosf(way_rad), sinf(way_rad) };
    in.held[ACT_RUN] = runs;
    return in;
}

static void hold(Place *p, Input in, int32_t steps) {
    for (int32_t step = 0; step < steps; step++) {
        sim_step(&p->sim, &in);
    }
}

/* how often a foot leaves the ground in WATCH_STEPS */
static int32_t lifts_in_watch(Place *p, Input in) {
    int32_t lifts = 0;
    const Foot *foot = p->sim.gait.foot;
    for (int32_t step = 0; step < WATCH_STEPS; step++) {
        const bool down[] = { foot[SIDE_LEFT].planted, foot[SIDE_RIGHT].planted };
        sim_step(&p->sim, &in);
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            lifts += down[side] && !foot[side].planted;
        }
    }
    return lifts;
}

/* from START_M, walking and running: two steps to stand better, and else none that carry her
 * less than a short one */
static void check_no_step_on_the_spot(Place *p, float way_rad) {
    for (int32_t runs = 0; runs < 2; runs++) {
        start(p);
        hold(p, key(way_rad, runs), SETTLE_STEPS);
        const Vec3 before = at(p);
        const int32_t lifts = lifts_in_watch(p, key(way_rad, runs));
        const float came_m = vec3_len(vec3_sub(at(p), before)); /* to and fro is no way */
        CHECK((float)lifts <= 2 + came_m / SHORTEST_STEP_M);
    }
}

static Vec3 at(const Place *p) {
    return sim_hero_motion(&p->sim).pos;
}

/* how far `axes` leans the way she faces, y; 0 aside */
static Vec2 forward_of(const BodyAxes *axes, const HeroGait *gait) {
    const float c = cosf(gait->heading_rad), s = sinf(gait->heading_rad);
    return (Vec2){ axes->up.y * c - axes->up.x * s, axes->up.x * c + axes->up.y * s };
}
