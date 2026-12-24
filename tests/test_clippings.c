/* The tops of cut grass in the air and on the ground, against what a rod in air must do. */
#include "check.h"

#include <math.h>

#include "clippings.h"
#include "clock.h"
#include "physics_constants.h"

#define WORLD_POSTS 32

typedef struct {
    Terrain terrain;
    WindField wind;
    Clippings clippings;
} Air;

static bool air_setup(Air *fixture);
static void air_teardown(Air *fixture);
static Clipping lying_across(float up_m);
static void step(Air *air, int32_t steps);

FIXTURE(Air, air_setup, air_teardown)

/* struck at its end at right angles a free rod gets J = m u / 4: its middle goes with u / 4, and
 * its struck end, v + w x r, with all of u */
TEST(struck_end_goes_as_fast_as_the_blade_and_the_middle_a_quarter) {
    Clipping piece = { .way = { 0, 0, 1 }, .length_m = 0.4f };
    clipping_strike(&piece, (Vec3){ 12, 5, 0 });
    CHECK_NEAR(piece.vel_mps.x, 3, 1e-5);
    CHECK_NEAR(piece.vel_mps.y, 1.25, 1e-5);
    CHECK_NEAR(vec3_dot(piece.spin_rad_s, piece.way), 0, 1e-5);
    const Vec3 to_end = vec3_scale(piece.way, -piece.length_m / 2);
    const Vec3 end = vec3_add(piece.vel_mps, vec3_cross(piece.spin_rad_s, to_end));
    CHECK_NEAR(end.x, 12, 1e-4);
    CHECK_NEAR(end.y, 5, 1e-4);
}

/* sqrt(g / k), k = 1.2 kg/m3 / 2 * 1.2 * 2 / pi / (800 kg/m3 * 0.3 mm) = 1.91 to 1.95 per metre */
TEST_F(Air, leaf_falls_with_the_speed_that_its_drag_carries) {
    const Clipping piece = lying_across(12);
    clippings_add(&fixture->clippings, &piece);
    step(fixture, 2 * SIM_HZ);
    CHECK_NEAR(fixture->clippings.pieces[0].vel_mps.z, -2.26, 0.08);
}

TEST_F(Air, wind_takes_it_along) {
    wind_set_mean(&fixture->wind, (Vec2){ 5, 0 });
    wind_step(&fixture->wind, (Vec2){ 16, 16 }, (Vec2){ 0, 0 }, SIM_DT_S);
    const Clipping piece = lying_across(3);
    clippings_add(&fixture->clippings, &piece);
    step(fixture, SIM_HZ);
    const Clipping *now = &fixture->clippings.pieces[0];
    CHECK(now->at.x > piece.at.x + 0.5f);
    CHECK(now->at.x < piece.at.x + 5.0f);
}

/* thrown up spinning, from low down: whatever way they come down, no end is in the ground */
TEST_F(Air, all_come_to_lie_on_the_ground_and_stay) {
    for (int32_t i = 0; i < 200; i++) {
        Clipping piece = lying_across(0.1f + 0.003f * (float)i);
        piece.length_m = 0.05f + 0.003f * (float)i;
        piece.at.y += 0.02f * (float)i;
        const float turn = 0.1f * (float)i;
        piece.way = (Vec3){ cosf(turn), 0, sinf(turn) };
        clipping_strike(&piece, (Vec3){ 6, 14, 7 });
        clippings_add(&fixture->clippings, &piece);
    }
    float deepest_m = 0;
    for (int32_t s = 0; s < 4 * SIM_HZ; s++) {
        step(fixture, 1);
        for (int32_t i = 0; i < 200; i++) {
            const Clipping *p = &fixture->clippings.pieces[i];
            if (p->at.z < p->length_m) {
                const float low = p->at.z - fabsf(p->way.z) * p->length_m / 2;
                deepest_m = fmaxf(deepest_m, -low);
            }
            CHECK_NEAR(vec3_len(p->way), 1, 1e-3);
        }
    }
    CHECK(deepest_m < 1e-4f);
    step(fixture, (int32_t)(CLIPPING_SETTLES_S * SIM_HZ));
    CHECK_INT(fixture->clippings.first_awake, 200);
    const uint32_t lies = clippings_hash(&fixture->clippings);
    step(fixture, SIM_HZ);
    CHECK_INT(clippings_hash(&fixture->clippings), lies);
}

TEST_F(Air, what_falls_into_the_sea_stays_on_it) {
    fixture->terrain.sea_level_m = 1.5f; /* over a bed at 0 */
    const Clipping piece = lying_across(3);
    clippings_add(&fixture->clippings, &piece);
    step(fixture, 4 * SIM_HZ);
    CHECK_NEAR(fixture->clippings.pieces[0].at.z, 1.52, 0.011);
}

TEST_F(Air, spin_dies_away_and_never_turns_back) {
    Clipping piece = lying_across(20);
    clipping_strike(&piece, (Vec3){ 0, 0, 20 });
    clippings_add(&fixture->clippings, &piece);
    const float first = vec3_len(piece.spin_rad_s);
    step(fixture, 1);
    CHECK(vec3_dot(fixture->clippings.pieces[0].spin_rad_s, piece.spin_rad_s) > 0);
    step(fixture, 30);
    const float later = vec3_len(fixture->clippings.pieces[0].spin_rad_s);
    /* 1 / w grows by 12 / 32 k L each second: 0.39 for k = 1.95 and L = 0.4, less 3 % for the steps
     */
    CHECK_REL(1 / later - 1 / first, 0.375 * 1.95 * 0.4 * 31 / 60, 0.05);
}

TEST_F(Air, newest_take_the_place_of_the_oldest) {
    for (int32_t i = 0; i < CLIPPINGS_MAX + 5; i++) {
        Clipping piece = lying_across(1);
        piece.length_m = (float)(i + 1);
        clippings_add(&fixture->clippings, &piece);
    }
    CHECK_INT(clippings_count(&fixture->clippings), CLIPPINGS_MAX);
    CHECK_NEAR(fixture->clippings.pieces[4].length_m, CLIPPINGS_MAX + 5, 0);
    CHECK_NEAR(fixture->clippings.pieces[5].length_m, 6, 0);
    CHECK_INT(fixture->clippings.made - fixture->clippings.first_awake, CLIPPINGS_MAX);
}

TEST(piece_dries_over_days) {
    const Clipping piece = { .cut_day = 172.5f };
    CHECK_NEAR(clipping_dryness(&piece, 172.5), 0, 0);
    CHECK_NEAR(clipping_dryness(&piece, 173.5), 0.632, 1e-3);
    CHECK_NEAR(clipping_dryness(&piece, 177.5), 0.993, 1e-3);
    CHECK_NEAR(clipping_dryness(&piece, 100), 0, 0); /* the calendar was set back */
}

TEST_F(Air, every_part_of_a_piece_is_in_the_hash) {
    const Clipping piece = lying_across(1);
    clippings_add(&fixture->clippings, &piece);
    const uint32_t before = clippings_hash(&fixture->clippings);
    Clipping *p = fixture->clippings.pieces;
    float *const parts[] = { &p->at.x,         &p->vel_mps.y, &p->way.z,
                             &p->spin_rad_s.x, &p->length_m,  &p->cut_day };
    for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) {
        const float was = *parts[i];
        *parts[i] += 0.25f;
        CHECK(clippings_hash(&fixture->clippings) != before);
        *parts[i] = was;
    }
    p->down_s = 1;
    CHECK(clippings_hash(&fixture->clippings) != before);
}

static bool air_setup(Air *fixture) {
    wind_init(&fixture->wind, 3, (Vec2){ 16, 16 }, (Vec2){ 0, 0 });
    wind_set_mean(&fixture->wind, (Vec2){ 0, 0 });
    wind_step(&fixture->wind, (Vec2){ 16, 16 }, (Vec2){ 0, 0 }, SIM_DT_S);
    return terrain_init(&fixture->terrain, WORLD_POSTS, WORLD_POSTS) &&
           clippings_init(&fixture->clippings);
}

static void air_teardown(Air *fixture) {
    clippings_shutdown(&fixture->clippings);
    terrain_shutdown(&fixture->terrain);
}

static Clipping lying_across(float up_m) {
    return (Clipping){ .at = { 14.3f, 12.1f, up_m }, .way = { 0, 1, 0 }, .length_m = 0.4f };
}

static void step(Air *air, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        clippings_step(&air->clippings, &air->wind, &air->terrain, SIM_DT_S);
    }
}
