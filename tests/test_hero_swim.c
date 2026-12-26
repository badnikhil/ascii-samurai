/* she in deep water: the forces alone, on a level bed; her posture; and the pool of the river */
#include "check.h"

#include <math.h>

#include "biomes_fixture.h"
#include "clock.h"
#include "hero_gait.h"
#include "hero_swim.h"
#include "hero_swim_pose.h"
#include "river_pool.h"

#define BED_M (-3.0f)

typedef struct {
    Terrain terrain;
    Colliders colliders;
    HeroSwim swim;
    Hero hero;
    Entity body;
    HeroWater water;
} Basin;

static bool basin_setup(Basin *b);
static void basin_teardown(Basin *b);
FIXTURE(Basin, basin_setup, basin_teardown)

static bool basin_setup(Basin *b) {
    *b = (Basin){ .body = { .radius_m = HERO_RADIUS_M,
                            .height_m = HERO_HEIGHT_M,
                            .wade_depth_m = INFINITY,
                            .step_m = HERO_STEP_M },
                  .water = { 0, BED_M, { 0, 0 }, 0 } };
    if (!terrain_init(&b->terrain, 64, 64) || !colliders_init(&b->colliders, 4)) {
        return false;
    }
    for (int32_t i = 0; i < 64 * 64; i++) {
        b->terrain.height[i] = BED_M;
    }
    terrain_update_height_bounds(&b->terrain);
    hero_init(&b->hero);
    hero_swim_reset(&b->swim);
    entity_place(&b->body, (Vec3){ 20, 20, -SWIM_DRAFT_M });
    return true;
}

static void basin_teardown(Basin *b) {
    colliders_shutdown(&b->colliders);
    terrain_shutdown(&b->terrain);
}

static void swim_on(Basin *b, Vec2 move, float seconds) {
    const Input in = { .move = { move.x, move.y } };
    const EntitySurroundings around = { &b->terrain, &b->colliders };
    for (int32_t i = 0; i < (int32_t)(seconds * SIM_HZ); i++) {
        CHECK(hero_swim_begin(&b->swim, &b->water, &b->body));
        hero_swim_control(&b->swim, &b->hero, &b->body, &in, &b->terrain, SIM_DT_S);
        entity_step(&b->body, &around, SIM_DT_S);
        hero_swim_end(&b->swim, &b->body, SIM_DT_S);
    }
}

TEST_F(Basin, she_floats_with_the_water_at_her_shoulders_and_the_current_takes_her_along) {
    Basin *b = fixture;
    b->water.flow_mps = (Vec2){ 0.4f, 0 };
    swim_on(b, (Vec2){ 0, 0 }, 12);
    CHECK_NEAR(b->body.pos.z, -SWIM_DRAFT_M, 0.06f);
    CHECK_NEAR(b->body.vel.x, 0.4f, 0.04f);
    CHECK_NEAR(b->body.vel.y, 0, 1e-3f);
}

TEST_F(Basin, she_swims_in_pulses_slower_than_she_walks) {
    Basin *b = fixture;
    swim_on(b, (Vec2){ 1, 0 }, 6);
    float least = INFINITY, most = 0;
    const float from_m = b->body.pos.x;
    for (int32_t i = 0; i < 3 * SIM_HZ; i++) {
        swim_on(b, (Vec2){ 1, 0 }, 1.5f / SIM_HZ);
        least = fminf(least, b->body.vel.x);
        most = fmaxf(most, b->body.vel.x);
    }
    CHECK_NEAR((b->body.pos.x - from_m) / 3, 0.78f, 0.10f);
    CHECK(most > least + 0.2f && most < HERO_WALK_MPS);
}

TEST_F(Basin, falling_water_presses_her_under_and_she_comes_up_again) {
    Basin *b = fixture;
    b->water.load_n = 500;
    swim_on(b, (Vec2){ 0, 0 }, 3);
    CHECK(b->body.pos.z < -HERO_HEIGHT_M - 0.3f); /* her head too */
    b->water.load_n = 0;
    swim_on(b, (Vec2){ 0, 0 }, 6);
    CHECK_NEAR(b->body.pos.z, -SWIM_DRAFT_M, 0.08f);
}

TEST_F(Basin, at_the_depth_between_she_goes_on_with_what_she_does) {
    Basin *b = fixture;
    b->water.bed_m = -1.1f;
    b->body.pos.z = -1.1f;
    CHECK(!hero_swim_begin(&b->swim, &b->water, &b->body));
    b->water.bed_m = b->body.pos.z = -1.2f;
    CHECK(hero_swim_begin(&b->swim, &b->water, &b->body));
    b->water.bed_m = b->body.pos.z = -1.1f;
    CHECK(hero_swim_begin(&b->swim, &b->water, &b->body));
    b->water.bed_m = b->body.pos.z = -1.0f;
    CHECK(!hero_swim_begin(&b->swim, &b->water, &b->body));
}

static float bone_m(const Skeleton *body, Joint a, Joint b, int32_t side) {
    return vec3_len(vec3_sub(body->joint[joint_of(a, side)], body->joint[joint_of(b, side)]));
}

/* half way between walking and swimming too */
TEST_F(Basin, no_bone_of_hers_changes_its_length_in_a_stroke) {
    Basin *b = fixture;
    HeroGait stands = { 0 };
    const EntitySurroundings around = { &b->terrain, &b->colliders };
    hero_gait_stand(&stands, &(HeroMotion){ .pos = { 20, 20, BED_M }, .grounded = true }, &around);
    b->swim.water = b->water;
    b->swim.floats = true;
    float off_m = 0;
    for (int32_t i = 0; i < 200; i++) {
        Skeleton body = stands.body;
        b->swim.stroke = (float)(i % 50) / 50;
        b->swim.lies = i < 100 ? 1 : 0;
        b->swim.share = i % 100 < 50 ? 1 : 0.5f;
        hero_swim_pose(&body, &b->swim, 0.7f, -SWIM_DRAFT_M);
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            off_m = fmaxf(off_m, fabsf(bone_m(&body, JOINT_HIP, JOINT_KNEE, side) - THIGH_M));
            off_m = fmaxf(off_m, fabsf(bone_m(&body, JOINT_KNEE, JOINT_ANKLE, side) - SHANK_M));
            off_m = fmaxf(off_m,
                          fabsf(bone_m(&body, JOINT_SHOULDER, JOINT_ELBOW, side) - UPPER_ARM_M));
            off_m = fmaxf(off_m, fabsf(bone_m(&body, JOINT_ELBOW, JOINT_WRIST, side) - FOREARM_M));
        }
        CHECK(i % 100 >= 50 || body.joint[JOINT_HEAD].z > 0); /* she can breathe */
    }
    CHECK(off_m < 1e-3f);
}

/* on a copy of the island: the others need it as it is */
TEST(pool_of_the_river_is_deep_and_its_surface_is_that_of_the_river) {
    const Island *island = default_island();
    Terrain t = island->terrain;
    Biomes biomes = island->biomes;
    t.height = malloc(POSTS * sizeof *t.height);
    biomes.biome = malloc(POSTS);
    REQUIRE(t.height && biomes.biome);
    memcpy(t.height, island->terrain.height, POSTS * sizeof *t.height);
    memcpy(biomes.biome, island->biomes.biome, POSTS);
    river_pool_make(&t, &biomes, &(Waterfall){ 0 });
    REQUIRE(t.pool.deep_m > 0);
    CHECK_NEAR(river_level_m(&t, t.pool.at_m), river_level_m(&island->terrain, t.pool.at_m), 1e-4f);
    int32_t deep = 0, raised = 0, below_sea = 0;
    for (int32_t post = 0; post < POSTS; post++) {
        const float was_m = island->terrain.height[post], is_m = t.height[post];
        raised += is_m > was_m;
        below_sea += is_m < was_m && is_m < t.sea_level_m;
        deep += is_m < was_m && river_level_m(&t, point_of(post)) - is_m > 1.3f;
    }
    CHECK(deep > 80);
    CHECK_INT(raised, 0);
    CHECK_INT(below_sea, 0);
    free(t.height);
    free(biomes.biome);
}
