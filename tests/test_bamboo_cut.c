/* What a blade does to culms: what a cut costs, how what it cut off slides, falls and comes to
 * rest. */
#include "check.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "bamboo_fall.h"
#include "clock.h"
#include "physics_constants.h"

#define SIDE 65
#define SEED 5u
#define WALL_J_PER_M2 8e3f
#define WALL_SHARE 0.36f /* of a full round: walls of a tenth of the thickness */
#define LAST (BAMBOO_PART_NODES - 1)

static const Vec2 MIDDLE = { 32, 32 };

typedef struct { /* level ground in still air, and no culm but those of the test */
    Terrain terrain;
    Biomes biomes;
    Colliders colliders;
    Bamboo bamboo;
    WindField wind;
    Clippings leaves;
} Yard;

static bool yard_setup(Yard *yard);
static void yard_teardown(Yard *yard);
static int32_t set_culm(Yard *yard, Vec2 at, float radius_m, float height_m);
static BladeStrike swing_north(Yard *yard, float energy_j);
static void cut(Yard *yard, const BladeStrike *strike);
static void sever_at(Yard *yard, int32_t i, float up_m, float slant_deg);
static void step(Yard *yard, int32_t steps);
static BambooAround around(Yard *yard);

FIXTURE(Yard, yard_setup, yard_teardown)

/* Two beside each other along the blade, so that it is in both at once, and one more behind. */
TEST_F(Yard, one_swing_goes_through_several_and_pays_for_their_walls) {
    set_culm(fixture, (Vec2){ 32.30f, 32.0f }, 0.02f, 5);
    set_culm(fixture, (Vec2){ 32.45f, 32.0f }, 0.02f, 5);
    set_culm(fixture, (Vec2){ 32.40f, 32.1f }, 0.02f, 5);
    const BladeStrike strike = swing_north(fixture, 100);
    REQUIRE(strike.through_count == 3);
    CHECK_REL(strike.energy_j, 3 * WALL_J_PER_M2 * WALL_SHARE * PI_F * 0.02f * 0.02f, 0.05);
    cut(fixture, &strike);
    CHECK_INT(bamboo_parts_count(&fixture->bamboo), 3);
    for (int32_t i = 0; i < 3; i++) {
        CHECK_NEAR(fixture->bamboo.culms[i].cut_m, 1, 0.002);
    }
}

/* 14 cm need 44 J. What is paid counts for the next blow. */
TEST_F(Yard, thick_culm_holds_the_blade_and_gives_way_to_the_second_blow) {
    const int32_t culm = set_culm(fixture, (Vec2){ 32.4f, 32.0f }, 0.07f, 15);
    const BladeStrike first = swing_north(fixture, 30);
    CHECK_INT(first.kind, STRIKE_STUCK);
    cut(fixture, &first);
    CHECK(fixture->bamboo.culms[culm].cut_m == 0);
    CHECK(fixture->bamboo.rate_y[culm] > 0); /* it only swings */
    const BladeStrike second = swing_north(fixture, 30);
    REQUIRE(second.through_count == 1);
    CHECK(second.through[0].is_out && second.through[0].is_severed);
}

/* The tip that only scratches it fells nothing. */
TEST_F(Yard, graze_does_not_fell_it) {
    set_culm(fixture, (Vec2){ 32.72f, 32.0f }, 0.03f, 6);
    const BladeStrike strike = swing_north(fixture, 90);
    REQUIRE(strike.through_count == 1);
    cut(fixture, &strike);
    CHECK_INT(bamboo_parts_count(&fixture->bamboo), 0);
}

/* A straight pole pushed at its lower end alone gives way there by 1/M + d^2/I. On a slope of 45
 * degrees with a friction of 0.5 the face pushes it aside with tan(45 - 26.6) of what it bears; the
 * pole sinks as fast as its end goes aside: a = g / (1 + 1 / (that M (1/M + d^2/I))). */
TEST_F(Yard, part_slides_down_the_slant_as_a_pole_does) {
    const int32_t culm = set_culm(fixture, MIDDLE, 0.06f, 5);
    fixture->bamboo.lean_x[culm] = fixture->bamboo.lean_y[culm] = 0;
    sever_at(fixture, culm, 1, 45);
    const BambooPart *part = &fixture->bamboo.parts[0];
    float kg = 0, moment = 0, inertia = 0;
    for (int32_t n = 0; n < BAMBOO_PART_NODES; n++) {
        kg += part->kg[n];
        moment += part->kg[n] * part->at[n].z;
    }
    const float middle_m = moment / kg;
    for (int32_t n = 0; n < BAMBOO_PART_NODES; n++) {
        inertia += part->kg[n] * powf(part->at[n].z - middle_m, 2);
    }
    const float arm_m = middle_m - part->at[0].z;
    const float gives = 1 + kg * arm_m * arm_m / inertia;
    const float aside = tanf(PI_F / 4 - atanf(0.5f)) * gives;
    const float falls_mps2 = GRAVITY_MPS2 / (1 + 1 / aside);
    const float from_m = part->at[0].z;
    int32_t waited = 0;
    while (part->waits_steps > 1) { /* for a breath it does not move at all */
        step(fixture, 1);
        waited++;
        REQUIRE(part->at[0].z == from_m && waited < 60);
    }
    CHECK(waited > 3);
    step(fixture, 6);
    CHECK_REL(from_m - part->at[0].z, 0.5f * falls_mps2 * 0.01f, 0.2);
    CHECK(part->on_stump);
}

/* She steps onto it: it is as high as it is thick, on the ground, and gone once it moves again. */
TEST_F(Yard, lying_culm_is_solid) {
    const int32_t culm = set_culm(fixture, MIDDLE, 0.05f, 7);
    sever_at(fixture, culm, 1, 40);
    const int32_t before = fixture->colliders.count;
    step(fixture, 12 * SIM_HZ);
    BambooPart *part = &fixture->bamboo.parts[0];
    REQUIRE(part->is_asleep && part->step_count > 20);
    CHECK_INT(fixture->colliders.count, before + part->step_count);
    const Shape *step_of_it = &colliders_get(&fixture->colliders, part->steps[3])->shape;
    CHECK(step_of_it->z1 > 0.05f && step_of_it->z1 < 0.25f);
    bamboo_part_wake(part, &fixture->colliders);
    CHECK_INT(fixture->colliders.count, before);
}

/* Cut in the middle of others: all of it comes down, stays above the ground and as long as it was,
 * and sleeps; the same again to the last bit. */
TEST_F(Yard, what_is_cut_comes_to_rest_on_the_ground) {
    uint32_t hash[2];
    for (int32_t run = 0; run < 2; run++) {
        bamboo_shutdown(&fixture->bamboo);
        colliders_shutdown(&fixture->colliders);
        REQUIRE(colliders_init(&fixture->colliders, 2048));
        REQUIRE(bamboo_plant(&fixture->bamboo, (MappedLand){ &fixture->terrain, &fixture->biomes },
                             &fixture->colliders, SEED));
        for (int32_t i = 0; i < 16; i++) {
            const Vec2 at = { 31 + 0.6f * (float)(i % 4), 31 + 0.6f * (float)(i / 4) };
            set_culm(fixture, at, i % 3 == 0 ? 0.045f : 0.02f, i % 3 == 0 ? 11 : 5);
        }
        bamboo_settle(&fixture->bamboo);
        const uint32_t before = bamboo_hash(&fixture->bamboo);
        for (int32_t i = 0; i < 16; i++) {
            sever_at(fixture, i, 0.8f + 0.05f * (float)i, 40);
        }
        CHECK(bamboo_hash(&fixture->bamboo) != before);
        step(fixture, 20 * SIM_HZ);
        hash[run] = bamboo_hash(&fixture->bamboo);
    }
    CHECK_INT(hash[0], hash[1]);
    for (int32_t i = 0; i < 16; i++) {
        const BambooPart *part = &fixture->bamboo.parts[i];
        CHECK(part->is_asleep);
        CHECK(part->at[LAST].z < 1.5f); /* it does not lean on anything */
        for (int32_t n = 0; n < BAMBOO_PART_NODES; n++) {
            CHECK(part->at[n].z > 0);
        }
        for (int32_t n = 0; n < LAST; n++) {
            CHECK_REL(vec3_len(vec3_sub(part->at[n + 1], part->at[n])), part->long_m, 0.02);
        }
    }
}

static bool yard_setup(Yard *yard) {
    yard->biomes.posts_x = yard->biomes.posts_y = SIDE;
    yard->biomes.biome = calloc(SIDE * SIDE, 1); /* set to meadow below */
    if (!terrain_init(&yard->terrain, SIDE, SIDE) || !yard->biomes.biome ||
        !clippings_init(&yard->leaves) || !colliders_init(&yard->colliders, 2048)) {
        return false;
    }
    memset(yard->biomes.biome, BIOME_MEADOW, SIDE * SIDE);
    wind_init(&yard->wind, SEED, MIDDLE, (Vec2){ 0, 0 });
    memset(yard->wind.spline_u, 0, sizeof yard->wind.spline_u);
    memset(yard->wind.spline_v, 0, sizeof yard->wind.spline_v);
    return bamboo_plant(&yard->bamboo, (MappedLand){ &yard->terrain, &yard->biomes },
                        &yard->colliders, SEED);
}

static void yard_teardown(Yard *yard) {
    bamboo_shutdown(&yard->bamboo);
    colliders_shutdown(&yard->colliders);
    clippings_shutdown(&yard->leaves);
    free(yard->biomes.biome);
    terrain_shutdown(&yard->terrain);
}

/* all in one tile: they keep the order in which they were set */
static int32_t set_culm(Yard *yard, Vec2 at, float radius_m, float height_m) {
    const BambooCulm culm = { .x_m = at.x,
                              .y_m = at.y,
                              .height_m = height_m,
                              .radius_m = radius_m,
                              .leaf_from = 0.5f,
                              .seed = 77u + (uint32_t)yard->bamboo.count };
    CHECK(bamboo_add(&yard->bamboo, &culm, (Vec2){ 0.2f, 0.1f }, &yard->colliders));
    bamboo_settle(&yard->bamboo);
    return yard->bamboo.count - 1;
}

/* level, 1 m up, from 32 to 32.71 east, through 0.4 m in a step */
static BladeStrike swing_north(Yard *yard, float energy_j) {
    const BladeLine from = { { 32, 31.85f, 1 }, { 32.71f, 31.85f, 1 } };
    const BladeLine to = { { 32, 32.25f, 1 }, { 32.71f, 32.25f, 1 } };
    BladeWay way = { .edge_from = { 0, 1, 0 },
                     .edge_to = { 0, 1, 0 },
                     .vel_base = { 0, 24, 0 },
                     .vel_tip = { 0, 24, 0 },
                     .energy_j = energy_j,
                     .dt_s = SIM_DT_S };
    blade_way_through(&way, &from, &to);
    return blade_strike(&way, COLLIDER_NONE, &yard->colliders, NULL);
}

static void cut(Yard *yard, const BladeStrike *strike) {
    const BambooAround near = around(yard);
    bamboo_feel_blade(&yard->bamboo, &yard->colliders, strike, (Vec3){ 0, 24, 0 }, &near);
}

static void sever_at(Yard *yard, int32_t i, float up_m, float slant_deg) {
    const BambooCulm *culm = &yard->bamboo.culms[i];
    const float slant = slant_deg * PI_F / 180;
    BladeStrike strike = { .kind = STRIKE_THROUGH, .collider = culm->collider, .through_count = 1 };
    strike.through[0] = (BladeThrough){ .collider = culm->collider,
                                        .at = { culm->x_m, culm->y_m, up_m },
                                        .normal = { sinf(slant), 0, cosf(slant) },
                                        .is_out = true,
                                        .is_severed = true };
    cut(yard, &strike);
}

static void step(Yard *yard, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        const BambooAround near = around(yard);
        bamboo_step(&yard->bamboo, &yard->wind, MIDDLE, SIM_DT_S);
        bamboo_fall_step(&yard->bamboo, &yard->colliders, &near, SIM_DT_S);
    }
}

static BambooAround around(Yard *yard) {
    return (
        BambooAround){ .wind = &yard->wind, .terrain = &yard->terrain, .leaves = &yard->leaves };
}
