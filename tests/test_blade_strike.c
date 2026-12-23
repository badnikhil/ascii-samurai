/* The blade against things whose answer is known: impulse and energy of a stone it hits, the depth
 * of a cut in a round post, the speed it is thrown back with. */
#include "check.h"

#include "blade_strike.h"
#include "clock.h"
#include "rng.h"

#define BLADE_M 0.71f
#define STONE_KG 1.4f
#define STONE_M 0.05f
#define POST_M 0.08f
#define WOOD_J_PER_M2 25e3f
#define AREA_REL 0.04f /* a cut goes in pieces of 3 mm */

typedef struct {
    Colliders colliders;
    Bodies bodies;
} Yard;

static bool yard_setup(Yard *yard);
static void yard_teardown(Yard *yard);
static BladeWay way_north(float mps, float energy_j);
static BladeStrike strike_in(Yard *yard, const BladeWay *way);
static BodyId add_stone(Yard *yard, Vec3 at, Vec3 vel_mps, bool carried);
static Vec3 vel_of(const Yard *yard, BodyId id);
static void add_post(Yard *yard, float north_m, float radius_m, const SurfaceProps *surface);
static float cut_area(float radius_m, float depth_m);
static float nearest_m(const BladeWay *way, Vec3 from, Vec3 by, float share);
static float nearest_on_grid_m(const BladeWay *way, const Shape *thing);

FIXTURE(Yard, yard_setup, yard_teardown)

/* A stone in the way of 40 J at 20 m/s: the blade is 0.2 kg there, so the stone gets
 * (1 + e) m v / (m + M) and the pair keeps what momentum it had. */
TEST_F(Yard, stone_flies_off_with_the_momentum_the_blade_lost) {
    const BladeWay way = way_north(20, 40);
    const BodyId stone = add_stone(fixture, (Vec3){ 0.5f, 0.2f, 1 }, (Vec3){ 0, 0, 0 }, false);
    const BladeStrike strike = strike_in(fixture, &way);
    const float blade_kg = 2 * 40 / (20.0f * 20.0f), back = 0.5f;
    const float stone_mps = (1 + back) * blade_kg * 20 / (blade_kg + STONE_KG);
    CHECK_INT(strike.body, stone);
    CHECK_NEAR(vel_of(fixture, stone).x, 0, 0.01);
    CHECK_REL(vel_of(fixture, stone).y, stone_mps, 0.005);
    CHECK_NEAR(vel_of(fixture, stone).z, 0, 0.01);
    const float blade_mps = 20 - stone_mps * STONE_KG / blade_kg;
    CHECK_INT(strike.kind, STRIKE_THROWN); /* the stone is seven times as heavy */
    CHECK_REL(strike.vel_tip.y, blade_mps, 0.01);
    /* what the two have left is less than what there was, and what is missing is accounted for */
    const float left_j = 0.5f * blade_kg * blade_mps * blade_mps;
    CHECK_REL(strike.energy_j, 40 - left_j, 0.01);
    CHECK(left_j + 0.5f * STONE_KG * stone_mps * stone_mps < 40);
    CHECK_NEAR(strike.share, (0.2f - STONE_M) / (20 * SIM_DT_S), 0.002);
}

/* the blade is a line, so it pushes from where it touches towards the middle of the stone */
TEST_F(Yard, stone_hit_above_its_middle_is_driven_down) {
    const BladeWay way = way_north(20, 40);
    const Vec3 at = { 0.5f, 0.2f, 1 - 0.5f * STONE_M };
    const BodyId stone = add_stone(fixture, at, (Vec3){ 0, 0, 0 }, false);
    strike_in(fixture, &way);
    const Vec3 vel = vel_of(fixture, stone);
    CHECK(vel.y > 1);
    CHECK_REL(vel.z, -vel.y * tanf(PI_F / 6), 0.02);
}

/* a pebble of 20 g hardly slows it, and it is off before the blade gets to where it was */
TEST_F(Yard, light_stone_is_knocked_away_and_the_blow_goes_on) {
    const BladeWay way = way_north(20, 40);
    const BodyId stone = add_stone(fixture, (Vec3){ 0.5f, 0.2f, 1 }, (Vec3){ 0, 0, 0 }, false);
    fixture->bodies.mass_kg[stone] = 0.02f;
    const BladeStrike strike = strike_in(fixture, &way);
    CHECK_INT(strike.kind, STRIKE_KNOCKED);
    CHECK_REL(strike.speed_left, 1 - 1.5f * 0.02f / 0.22f, 0.01);
    CHECK(strike.share > 0.9f && strike.share < 1);
    const float blade_m = 20 * SIM_DT_S * strike.share;
    CHECK(fixture->bodies.pos_y[stone] - STONE_M > blade_m);
    CHECK(vel_of(fixture, stone).y > 20);
}

TEST_F(Yard, knocked_stone_does_not_fly_through_a_wall) {
    const BladeWay way = way_north(20, 40);
    const BodyId stone = add_stone(fixture, (Vec3){ 0.5f, 0.1f, 1 }, (Vec3){ 0, 0, 0 }, false);
    fixture->bodies.mass_kg[stone] = 0.02f;
    const Shape wall = shape_wall((Vec3){ 0.5f, 0.21f, 0 }, (Vec2){ 1, 0.01f }, 2);
    REQUIRE(colliders_add(&fixture->colliders, &wall, &SURFACE_STONE) != COLLIDER_NONE);
    strike_in(fixture, &way);
    CHECK(fixture->bodies.pos_y[stone] < 0.2f - STONE_M + 0.001f);
}

/* she and the animals are bodies that their owners carry */
TEST_F(Yard, carried_body_is_left_alone) {
    const BladeWay way = way_north(20, 40);
    const BodyId hers = add_stone(fixture, (Vec3){ 0.5f, 0.2f, 1 }, (Vec3){ 0, 0, 0 }, true);
    CHECK_INT(strike_in(fixture, &way).kind, STRIKE_NONE);
    CHECK_NEAR(vel_of(fixture, hers).y, 0, 0);
}

/* both on their way: a search in 2000 steps says how near they come */
TEST_F(Yard, no_stone_is_missed_however_fast_and_none_hit_that_passes) {
    Rng rng;
    rng_seed(&rng, 7);
    int32_t hits = 0;
    for (int32_t i = 0; i < test_share(2000); i++) {
        const BladeWay way = way_north(rng_range(&rng, 5, 30), 40);
        const Vec3 from = { rng_range(&rng, -0.2f, 0.9f), rng_range(&rng, 0.06f, 0.6f),
                            rng_range(&rng, 0.7f, 1.3f) };
        const Vec3 vel = { rng_range(&rng, -20, 20), rng_range(&rng, -30, 10),
                           rng_range(&rng, -20, 20) };
        const Vec3 by = vec3_scale(vel, SIM_DT_S);
        float gap_m = 1;
        for (int32_t k = 0; k <= 2000; k++) {
            gap_m = fminf(gap_m, nearest_m(&way, from, by, (float)k / 2000) - STONE_M);
        }
        const BodyId stone = add_stone(fixture, from, vel, false);
        Bodies *b = &fixture->bodies;
        b->pos_x[stone] += by.x;
        b->pos_y[stone] += by.y;
        b->pos_z[stone] += by.z;
        const bool is_hit = strike_in(fixture, &way).kind != STRIKE_NONE;
        if (fabsf(gap_m) > 0.001f) {
            CHECK_INT(is_hit, gap_m < 0);
        }
        hits += is_hit;
        bodies_remove(b, stone);
    }
    CHECK(hits > test_share(2000) / 20);
}

/* The blade lays open a part of the round of the post: as deep as its energy pays for. */
TEST_F(Yard, blade_sticks_in_a_thick_post_as_deep_as_its_energy_goes) {
    static const float ENERGY_J[] = { 20, 50, 100, 200 };
    add_post(fixture, 0.1f, POST_M, &SURFACE_WOOD);
    for (int32_t i = 0; i < 4; i++) {
        const BladeWay way = way_north(20, ENERGY_J[i]);
        const BladeStrike strike = strike_in(fixture, &way);
        CHECK_INT(strike.kind, STRIKE_STUCK);
        CHECK_REL(strike.energy_j, ENERGY_J[i], 1e-4);
        const float depth_m = strike.share * 20 * SIM_DT_S - (0.1f - POST_M);
        CHECK_REL(WOOD_J_PER_M2 * cut_area(POST_M, depth_m), ENERGY_J[i], AREA_REL);
    }
}

/* 3 cm across: 17.7 J for all of the round */
TEST_F(Yard, thin_post_is_cut_through_and_paid_for) {
    add_post(fixture, 0.1f, 0.015f, &SURFACE_WOOD);
    const BladeWay way = way_north(20, 100);
    const BladeStrike strike = strike_in(fixture, &way);
    const float cost_j = WOOD_J_PER_M2 * PI_F * 0.015f * 0.015f;
    CHECK_INT(strike.kind, STRIKE_THROUGH);
    CHECK_REL(strike.energy_j, cost_j, AREA_REL);
    CHECK_REL(strike.speed_left, sqrtf(1 - cost_j / 100), 0.01);
    CHECK_INT(strike.inside, COLLIDER_NONE);
    CHECK_NEAR(strike.share, 1, 0);
}

/* the step ends in the middle of the post: the next one goes on there and pays for the rest */
TEST_F(Yard, post_cut_in_two_steps_costs_as_much_as_in_one) {
    add_post(fixture, 20 * SIM_DT_S, 0.015f, &SURFACE_WOOD);
    BladeWay way = way_north(20, 100);
    const BladeStrike first = strike_in(fixture, &way);
    CHECK(first.inside != COLLIDER_NONE);
    BladeLine from = way.line[CUT_PIECES], to = from;
    to.base.y += 20 * SIM_DT_S;
    to.tip.y += 20 * SIM_DT_S;
    blade_way_through(&way, &from, &to);
    const BladeStrike second =
        blade_strike(&way, first.inside, &fixture->colliders, &fixture->bodies);
    CHECK_REL(first.energy_j + second.energy_j, WOOD_J_PER_M2 * PI_F * 0.015f * 0.015f, AREA_REL);
    CHECK_NEAR(first.energy_j, second.energy_j, 1);
    CHECK_INT(second.inside, COLLIDER_NONE);
}

TEST_F(Yard, flat_of_the_blade_does_not_cut_wood) {
    add_post(fixture, 0.1f, 0.015f, &SURFACE_WOOD);
    BladeWay way = way_north(20, 100);
    way.edge_from = way.edge_to = (Vec3){ 0, 0, 1 };
    const BladeStrike strike = strike_in(fixture, &way);
    CHECK_INT(strike.kind, STRIKE_THROWN);
    CHECK_REL(strike.vel_tip.y, -0.5f * 20, 0.01);
}

/* Into a stone wall at 45 degrees: the way along the wall stays, the way into it comes back with
 * half the speed. */
TEST_F(Yard, stone_wall_throws_the_blade_back_and_lets_it_glance_off) {
    const Shape ball = shape_ball((Vec3){ 0.35f, 0.3f, 1 - 0.2f * sqrtf(0.5f) }, 0.2f);
    REQUIRE(colliders_add(&fixture->colliders, &ball, &SURFACE_STONE) != COLLIDER_NONE);
    const BladeWay way = way_north(20, 40);
    const BladeStrike strike = strike_in(fixture, &way);
    CHECK_INT(strike.kind, STRIKE_THROWN);
    CHECK_NEAR(strike.normal.y, -sqrtf(0.5f), 0.003);
    const float in_mps = -vec3_dot(way.vel_tip, strike.normal);
    const Vec3 after = strike.vel_tip;
    CHECK_REL(vec3_dot(after, strike.normal), 0.5f * in_mps, 0.01);
    const Vec3 along = { 0, sqrtf(0.5f), sqrtf(0.5f) };
    CHECK_REL(vec3_dot(after, along), vec3_dot(way.vel_tip, along), 0.01);
}

/* what is touched first counts, whichever was there first */
TEST_F(Yard, nearest_of_three_things_is_met_first) {
    add_post(fixture, 0.25f, 0.02f, &SURFACE_STONE);
    add_post(fixture, 0.12f, 0.02f, &SURFACE_STONE);
    add_post(fixture, 0.2f, 0.02f, &SURFACE_STONE);
    const BladeWay way = way_north(20, 40);
    CHECK_INT(strike_in(fixture, &way).collider, 1);
}

/* what the first one took is missing at the second */
TEST_F(Yard, second_stone_gets_what_the_first_one_left) {
    const BodyId first = add_stone(fixture, (Vec3){ 0.3f, 0.12f, 1 }, (Vec3){ 0, 0, 0 }, false);
    const BodyId second = add_stone(fixture, (Vec3){ 0.5f, 0.2f, 1 }, (Vec3){ 0, 0, 0 }, false);
    fixture->bodies.mass_kg[first] = fixture->bodies.mass_kg[second] = 0.02f;
    const BladeWay way = way_north(20, 40);
    const BladeStrike strike = strike_in(fixture, &way);
    const float gives = 1.5f * 0.2f / 0.22f, left = 1 - 1.5f * 0.02f / 0.22f;
    CHECK_INT(strike.body, second);
    CHECK_REL(vel_of(fixture, first).y, 20 * gives, 0.01);
    CHECK_REL(vel_of(fixture, second).y, 20 * left * gives, 0.01);
    CHECK_REL(strike.speed_left, left * left, 0.01);
}

/* its own speed counts for the impulse, and it is hit where it was then */
TEST_F(Yard, stone_that_comes_flying_is_hit_harder_and_where_it_was) {
    const Vec3 vel = { 0, -10, 0 };
    const BodyId stone = add_stone(fixture, (Vec3){ 0.5f, 0.3f, 1 }, vel, false);
    fixture->bodies.pos_y[stone] += vel.y * SIM_DT_S;
    const BladeWay way = way_north(20, 40);
    const BladeStrike strike = strike_in(fixture, &way);
    const float blade_kg = 0.2f, impulse_ns = 1.5f * 30 / (1 / blade_kg + 1 / STONE_KG);
    CHECK_INT(strike.kind, STRIKE_THROWN);
    CHECK_REL(vel_of(fixture, stone).y, -10 + impulse_ns / STONE_KG, 0.01);
    CHECK_NEAR(strike.share, (0.3f - STONE_M) / (30 * SIM_DT_S), 0.002);
    CHECK_NEAR(fixture->bodies.pos_y[stone], 0.3f - 10 * SIM_DT_S * strike.share, 0.001);
    CHECK_NEAR(strike.at.y, 20 * SIM_DT_S * strike.share, 0.001);
}

/* an upright one is met along its whole height, and flies to a wall and not through it */
TEST_F(Yard, upright_body_is_hit_at_its_upper_end) {
    const BodyId log = bodies_add(&fixture->bodies, &(BodySpawn){ .pos = { 0.5f, 0.1f, 0.4f },
                                                                  .radius_m = STONE_M,
                                                                  .height_m = 0.75f,
                                                                  .mass_kg = 0.02f });
    const Shape bar = shape_ball((Vec3){ 0.5f, 0.3f, 0.95f }, 0.1f);
    colliders_add(&fixture->colliders, &bar, &SURFACE_STONE);
    const BladeWay way = way_north(20, 40);
    CHECK_INT(strike_in(fixture, &way).kind, STRIKE_THROWN); /* the blade meets the bar too */
    CHECK_REL(vel_of(fixture, log).y, 20 * 0.2f / 0.22f, 0.01);
    CHECK(fixture->bodies.pos_y[log] < 0.2f - STONE_M + 0.001f);
}

TEST_F(Yard, soft_thing_gives_back_no_more_than_it_can) {
    SurfaceProps mud = SURFACE_STONE;
    mud.restitution = 0.2f;
    add_post(fixture, 0.2f, 0.05f, &mud);
    const BladeWay way = way_north(20, 40);
    CHECK_REL(strike_in(fixture, &way).vel_tip.y, -0.2f * 20, 0.01);
}

/* it keeps 1 - 1.5 M / (m + M): half at a third, and the blade is 0.2 kg */
TEST_F(Yard, blow_ends_at_a_stone_of_half_the_weight_of_the_blade) {
    static const float STONES_KG[] = { 0.097f, 0.103f };
    static const StrikeKind KINDS[] = { STRIKE_KNOCKED, STRIKE_THROWN };
    for (int32_t i = 0; i < 2; i++) {
        const BodyId stone = add_stone(fixture, (Vec3){ 0.5f, 0.2f, 1 }, (Vec3){ 0, 0, 0 }, false);
        fixture->bodies.mass_kg[stone] = STONES_KG[i];
        const BladeWay way = way_north(20, 40);
        CHECK_INT(strike_in(fixture, &way).kind, KINDS[i]);
        bodies_remove(&fixture->bodies, stone);
    }
}

/* up to 45 degrees off, and never with its back */
TEST_F(Yard, edge_bites_only_when_it_goes_first) {
    static const float OFF_DEG[] = { 0, 44, 47, 180 };
    static const StrikeKind KINDS[] = { STRIKE_STUCK, STRIKE_STUCK, STRIKE_THROWN, STRIKE_THROWN };
    add_post(fixture, 0.2f, POST_M, &SURFACE_WOOD);
    for (int32_t i = 0; i < 4; i++) {
        BladeWay way = way_north(20, 40);
        const float off_rad = OFF_DEG[i] * PI_F / 180;
        way.edge_from = way.edge_to = (Vec3){ 0, cosf(off_rad), sinf(off_rad) };
        CHECK_INT(strike_in(fixture, &way).kind, KINDS[i]);
    }
}

/* it begins 5 cm deep in the post, which it did not cut into */
TEST_F(Yard, thing_the_blade_is_in_already_lets_it_out) {
    add_post(fixture, 0.03f, POST_M, &SURFACE_STONE);
    const BladeWay way = way_north(20, 40);
    CHECK_INT(strike_in(fixture, &way).kind, STRIKE_NONE);
    CHECK_NEAR(blade_gap_m(&way.line[0], &fixture->colliders), 0.03f - POST_M, 1e-4);
}

/* on its way through from the step before the touch is where it is deepest */
TEST_F(Yard, strike_says_where_it_is_in_the_wood) {
    add_post(fixture, 0.05f, POST_M, &SURFACE_WOOD);
    const BladeWay way = way_north(20, 40);
    const BladeStrike strike = blade_strike(&way, 0, &fixture->colliders, NULL);
    CHECK_INT(strike.kind, STRIKE_STUCK);
    CHECK_NEAR(vec3_len(vec3_sub(strike.at, (Vec3){ 0.5f, 0, 1 })), 0, 0.01);
    CHECK_NEAR(strike.normal.y, -1, 0.01);
}

/* so near to an upright edge the gap has the normal of either side */
TEST_F(Yard, corner_of_a_wall_stops_the_blade_from_every_side) {
    Rng rng;
    rng_seed(&rng, 5);
    const int32_t tries = test_share(40000);
    int32_t missed = 0, struck = 0;
    for (int32_t i = 0; i < tries; i++) {
        const Vec2 half_m = { 0.3f, 0.3f };
        const float turned_rad = rng_range(&rng, 0.1f, 0.9f);
        const BladeLine from = { { 0, 0, 1 }, { BLADE_M, 0, 1 } };
        const Vec3 base = { rng_range(&rng, -0.1f, 0.1f), 0.05f, 1 };
        const Vec3 blade = { BLADE_M * cosf(turned_rad), BLADE_M * sinf(turned_rad), 0 };
        const BladeLine to = { base, vec3_add(base, blade) };
        BladeWay way = way_north(20, 40);
        blade_way_through(&way, &from, &to);
        /* one of its corners within a hair of where the blade comes by */
        const float share = rng_range(&rng, 0.1f, 0.9f), out = i % 2 ? 1 : rng_range(&rng, 0, 1);
        const BladeLine there = blade_line_between(&from, &to, share);
        const Vec3 at = vec3_lerp(there.base, there.tip, out);
        const Vec2 side = { i & 2 ? 1 : -1, i & 4 ? 1 : -1 };
        const Vec3 foot = { at.x + side.x * half_m.x + rng_range(&rng, -3e-4f, 3e-4f),
                            at.y + side.y * half_m.y + rng_range(&rng, -3e-4f, 3e-4f), 0 };
        const Shape wall = shape_wall(foot, half_m, 2);
        const ColliderId id = colliders_add(&fixture->colliders, &wall, &SURFACE_STONE);
        const bool is_free = blade_gap_m(&from, &fixture->colliders) > 0;
        const bool strikes = strike_in(fixture, &way).kind != STRIKE_NONE;
        struck += strikes;
        missed += is_free && !strikes && nearest_on_grid_m(&way, &wall) < -0.002f;
        colliders_remove(&fixture->colliders, id);
    }
    CHECK(struck > tries / 3);
    CHECK_INT(missed, 0);
}

static bool yard_setup(Yard *yard) {
    return colliders_init(&yard->colliders, 8) &&
           bodies_init(&yard->bodies, &(BodiesConfig){ .capacity = 8 });
}

static void yard_teardown(Yard *yard) {
    bodies_shutdown(&yard->bodies);
    colliders_shutdown(&yard->colliders);
}

/* for one step, all of it as fast, level, 1 m up, pointing east, the edge first */
static BladeWay way_north(float mps, float energy_j) {
    const Vec3 vel = { 0, mps, 0 }, by = vec3_scale(vel, SIM_DT_S), edge = { 0, 1, 0 };
    BladeWay way = { .edge_from = edge,
                     .edge_to = edge,
                     .vel_base = vel,
                     .vel_tip = vel,
                     .energy_j = energy_j,
                     .dt_s = SIM_DT_S };
    const BladeLine from = { { 0, 0, 1 }, { BLADE_M, 0, 1 } };
    const BladeLine to = { vec3_add(from.base, by), vec3_add(from.tip, by) };
    blade_way_through(&way, &from, &to);
    return way;
}

static BladeStrike strike_in(Yard *yard, const BladeWay *way) {
    return blade_strike(way, COLLIDER_NONE, &yard->colliders, &yard->bodies);
}

static BodyId add_stone(Yard *yard, Vec3 at, Vec3 vel_mps, bool carried) {
    return bodies_add(&yard->bodies, &(BodySpawn){ .pos = at,
                                                   .vel_mps = vel_mps,
                                                   .radius_m = STONE_M,
                                                   .mass_kg = STONE_KG,
                                                   .restitution = 0.8f,
                                                   .friction = 0.5f,
                                                   .kinematic = carried });
}

static Vec3 vel_of(const Yard *yard, BodyId id) {
    const Bodies *b = &yard->bodies;
    return (Vec3){ b->vel_x[id], b->vel_y[id], b->vel_z[id] };
}

static void add_post(Yard *yard, float north_m, float radius_m, const SurfaceProps *surface) {
    const Shape post = shape_post((Vec3){ 0.5f, north_m, 0 }, radius_m, 2);
    colliders_add(&yard->colliders, &post, surface);
}

/* of the part of a circle that a straight edge has gone over */
static float cut_area(float radius_m, float depth_m) {
    const float left_m = radius_m - depth_m;
    return radius_m * radius_m * acosf(left_m / radius_m) -
           left_m * sqrtf(radius_m * radius_m - left_m * left_m);
}

static float nearest_m(const BladeWay *way, Vec3 from, Vec3 by, float share) {
    const BladeLine line = blade_line_between(&way->line[0], &way->line[CUT_PIECES], share);
    const Vec3 at = vec3_add(from, vec3_scale(by, share));
    const float out_m = clampf(at.x - line.base.x, 0, BLADE_M);
    return vec3_len(vec3_sub(at, vec3_add(line.base, (Vec3){ out_m, 0, 0 })));
}

/* of 41 points of the blade at 41 moments */
static float nearest_on_grid_m(const BladeWay *way, const Shape *thing) {
    float nearest = 1;
    for (int32_t i = 0; i <= 40 * 40 + 40; i++) {
        const float at = (float)(i / 41) / 40 * CUT_PIECES;
        const int32_t piece = at < CUT_PIECES - 1 ? (int32_t)at : CUT_PIECES - 1;
        const BladeLine *a = &way->line[piece], *b = &way->line[piece + 1];
        const Vec3 base = vec3_lerp(a->base, b->base, at - (float)piece);
        const Vec3 tip = vec3_lerp(a->tip, b->tip, at - (float)piece);
        const Vec3 point = vec3_lerp(base, tip, (float)(i % 41) / 40);
        nearest = fminf(nearest, shape_gap(thing, point).gap_m);
    }
    return nearest;
}
