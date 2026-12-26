/* Leaves: how fast they fall and where to, what takes them up again; they change nothing. */
#include <math.h>
#include <stdlib.h>

#include "check.h"

#include "leaves_parts.h"

#define HIGH_M 6.0f
#define FALLING 200
#define MAY_DAY 135

typedef struct {
    Sim sim;
    Leaves *leaves;
    int32_t her;
} Garden;

static bool garden_setup(Garden *fixture) {
    const SimConfig config = { .seed = 7 };
    if (!sim_init(&fixture->sim, &config)) {
        return false;
    }
    sim_hold_weather(&fixture->sim, REGIME_CLEAR);
    wind_set_mean(&fixture->sim.wind, (Vec2){ 0, 0 });
    fixture->her = world_add_entity(&fixture->sim.world, (Vec3){ 60, 60, 0 }, 0.3f, 1.7f);
    sim_set_hero(&fixture->sim, fixture->her);
    fixture->leaves = leaves_make();
    if (fixture->leaves) {
        leaves_step(fixture->leaves, &fixture->sim); /* it has seen the day */
    }
    return fixture->leaves != NULL;
}

static void garden_teardown(Garden *fixture) {
    leaves_free(fixture->leaves);
    sim_shutdown(&fixture->sim);
}

FIXTURE(Garden, garden_setup, garden_teardown)

static void step(Garden *garden, int32_t steps, Vec2 move, bool runs) {
    Input in = input_neutral();
    in.move = move;
    in.held[ACT_RUN] = runs;
    for (int32_t i = 0; i < steps; i++) {
        sim_step(&garden->sim, &in);
        leaves_step(garden->leaves, &garden->sim);
    }
}

static void let_fall(Garden *garden, LeafKind kind, int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        const Leaf leaf = leaf_new(kind, (Vec3){ 64, 64, HIGH_M }, 330, hash_u32((uint32_t)i));
        CHECK(leaf_fly(garden->leaves, &leaf));
    }
}

static void lay(Garden *garden, Vec2 middle, float half_m, int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        const uint32_t own = hash_u32((uint32_t)i + 77);
        const Vec3 at = { middle.x + half_m * (2 * hash_unit(0, 2, own) - 1),
                          middle.y + half_m * (2 * hash_unit(1, 2, own) - 1), 1 };
        Leaf leaf = leaf_new(LEAF_MAPLE, at, 330, own);
        const LeafRest rest = leaf_rest_under(garden->leaves->tops, &garden->sim, at, own, true);
        leaf_comes_to_rest(garden->leaves, &leaf, &rest);
    }
}

TEST_F(Garden, a_leaf_falls_at_about_0_9_metres_a_second_and_lies) {
    let_fall(fixture, LEAF_MAPLE, FALLING);
    step(fixture, 120, (Vec2){ 0, 0 }, false);
    float fallen_m = 0;
    for (int32_t i = 0; i < FALLING; i++) {
        fallen_m += HIGH_M - fixture->leaves->flying[i].at.z;
    }
    CHECK_NEAR(fallen_m / FALLING / 2, 0.95f, 0.15f);
    step(fixture, 60 * 12, (Vec2){ 0, 0 }, false);
    CHECK_INT(fixture->leaves->flying_count, 0);
    CHECK_INT(fixture->leaves->lying_count, FALLING);
}

/* those that rock come down below where they began, those that roll glide off */
TEST_F(Garden, only_a_leaf_that_rolls_glides) {
    let_fall(fixture, LEAF_MAPLE, FALLING);
    step(fixture, 120, (Vec2){ 0, 0 }, false);
    for (int32_t i = 0; i < FALLING; i++) {
        const Leaf *leaf = &fixture->leaves->flying[i];
        const float aside_m = vec2_len((Vec2){ leaf->at.x - 64, leaf->at.y - 64 });
        CHECK(leaf->swing_m > 0 ? aside_m < 0.05f : aside_m > 0.3f);
    }
}

TEST_F(Garden, she_sweeps_up_leaves_when_she_runs_and_hardly_any_when_she_stands) {
    lay(fixture, (Vec2){ 66, 60 }, 1.5f, 400);
    step(fixture, 60, (Vec2){ 0, 0 }, false);
    CHECK_INT(fixture->leaves->flying_count, 0);
    int32_t most = 0;
    for (int32_t i = 0; i < 120; i++) {
        step(fixture, 1, (Vec2){ 1, 0 }, true);
        most = fixture->leaves->flying_count > most ? fixture->leaves->flying_count : most;
    }
    CHECK(most > 40);
    CHECK_INT(fixture->leaves->flying_count + fixture->leaves->lying_count, 400);
}

TEST_F(Garden, a_wall_holds_what_the_wind_drives) {
    const Shape wall = shape_wall((Vec3){ 66, 60, 0 }, (Vec2){ 0.2f, 3 }, 1.5f);
    colliders_add(&fixture->sim.colliders, &wall, &SURFACE_STONE);
    step(fixture, 1, (Vec2){ 0, 0 }, false);
    lay(fixture, (Vec2){ 62, 60 }, 1.5f, 300);
    wind_set_mean(&fixture->sim.wind, (Vec2){ 9, 0 });
    step(fixture, 60 * 40, (Vec2){ 0, 0 }, false);
    int32_t before_it = 0;
    for (int32_t i = 0; i < fixture->leaves->lying_count; i++) {
        const Vec3 at = fixture->leaves->lying[i].at;
        CHECK(fabsf(at.x - 66) > 0.05f || fabsf(at.y - 60) > 3 || at.z > 1.4f);
        before_it += at.x > 65 && at.x < 66 && fabsf(at.y - 60) < 3;
    }
    CHECK(before_it > 30);
}

TEST_F(Garden, an_edge_parts_a_leaf_in_two) {
    const Leaf leaf = leaf_new(LEAF_MAPLE, (Vec3){ 60.8f, 60, 1.2f }, 330, 5);
    CHECK(leaf_fly(fixture->leaves, &leaf));
    SwordSweep *sweep = &fixture->sim.sword.sweep;
    *sweep = (SwordSweep){ .prev_base = { 60.4f, 60.1f, 1.2f }, .prev_tip = { 61.1f, 60.1f, 1.2f },
                           .base = { 60.4f, 59.9f, 1.2f },      .tip = { 61.1f, 59.9f, 1.2f },
                           .edge = { 0, -1, 0 },                .tip_mps = 12 };
    leaves_step(fixture->leaves, &fixture->sim);
    CHECK_INT(fixture->leaves->flying_count, 2);
    const Leaf *half = fixture->leaves->flying;
    CHECK_INT(half[0].mark.along[3], -half[1].mark.along[3]);
    CHECK(fixture->leaves->flying[0].mark.along[3] != 0);
}

TEST_F(Garden, a_leaf_stays_on_her_while_she_stands_and_falls_off_when_she_runs) {
    fixture->sim.hero_has_hat = true;
    step(fixture, 5, (Vec2){ 0, 0 }, false);
    const LeafSeats seats = leaf_seats_on_her(&fixture->sim);
    const Vec3 top = seats.all[SEAT_HEAD].top;
    for (uint32_t i = 0; i < 6; i++) {
        const Leaf leaf = leaf_new(LEAF_MAPLE, (Vec3){ top.x, top.y, top.z + 0.5f }, 330, i);
        CHECK(leaf_fly(fixture->leaves, &leaf));
    }
    step(fixture, 240, (Vec2){ 0, 0 }, false);
    CHECK(fixture->leaves->flying_count >= 1); /* the others are down */
    CHECK_INT(fixture->leaves->flying[0].state, LEAF_ON_HER);
    step(fixture, 300, (Vec2){ 1, 0 }, true);
    for (int32_t i = 0; i < fixture->leaves->flying_count; i++) {
        CHECK(fixture->leaves->flying[i].state != LEAF_ON_HER);
    }
}

TEST(a_gust_tears_off_many_and_a_calm_hardly_one) {
    const float autumn = leaf_season(LEAF_MAPLE, 330).per_s;
    CHECK(autumn * leaf_torn_by(0) < 0.3f); /* one in some seconds */
    CHECK(leaf_torn_by(9) > 5 * leaf_torn_by(6));
    CHECK(leaf_torn_by(40) <= 5);
}

TEST(leaves_fall_in_their_season) {
    CHECK(leaf_season(LEAF_MAPLE, 330).per_s > 20 * leaf_season(LEAF_MAPLE, 200).per_s);
    CHECK(leaf_season(LEAF_PETAL, 99).per_s > 1);
    CHECK(leaf_season(LEAF_PETAL, 200).per_s < 0.001f);
    CHECK(leaf_season(LEAF_BAMBOO, MAY_DAY).per_s > 3 * leaf_season(LEAF_BAMBOO, 300).per_s);
}

TEST_F(Garden, the_same_steps_give_the_same_leaves_and_change_nothing) {
    Garden other;
    CHECK(garden_setup(&other));
    lay(fixture, (Vec2){ 62, 60 }, 1.5f, 200);
    lay(&other, (Vec2){ 62, 60 }, 1.5f, 200);
    step(fixture, 90, (Vec2){ 1, 0 }, true);
    step(&other, 90, (Vec2){ 1, 0 }, true);
    CHECK(leaves_hash(fixture->leaves) == leaves_hash(other.leaves));
    const uint32_t before = sim_hash(&fixture->sim);
    leaves_step(fixture->leaves, &fixture->sim);
    CHECK(sim_hash(&fixture->sim) == before);
    garden_teardown(&other);
}

TEST_F(Garden, a_carpet_lies_once_under_a_tree_and_again_when_she_comes_back) {
    const Tree tree = tree_grown((TreeSort){ TREE_MAPLE, 0.6f, 34 }, (Vec3){ 64, 60, 0 });
    trees_add(&fixture->sim.trees, &tree);
    REQUIRE(trees_settle(&fixture->sim.trees, &fixture->sim.colliders));
    sim_set_calendar(&fixture->sim, 330, 43200);
    step(fixture, 40, (Vec2){ 0, 0 }, false);
    const int32_t first = fixture->leaves->lying_count;
    CHECK(first > 500);
    const Vec3 one = fixture->leaves->lying[7].at;
    CHECK(one.z > terrain_height(&fixture->sim.terrain, one.x, one.y) + 0.005f); /* on it, not in */
    step(fixture, 200, (Vec2){ 0, 0 }, false);
    CHECK(abs(fixture->leaves->lying_count - first) < 60);
    sim_place_hero(&fixture->sim, (Vec2){ 64, 100 });
    step(fixture, 400, (Vec2){ 0, 0 }, false);
    CHECK_INT(fixture->leaves->lying_count, 0);
    sim_place_hero(&fixture->sim, (Vec2){ 60, 60 });
    step(fixture, 40, (Vec2){ 0, 0 }, false);
    CHECK(fixture->leaves->lying_count > 500);
}
