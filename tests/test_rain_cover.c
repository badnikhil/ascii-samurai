#include <math.h>

#include "check.h"

#include "lane_set.h"
#include "rain.h"
#include "rain_fixture.h"
#include "scene.h"

typedef struct {
    int32_t ground, solid, roof, leaves, ground_in;
} Counted;

static Counted count_landings(const Rain *rain, Vec2 low, Vec2 high);

FIXTURE(Yard, yard_setup, yard_teardown)

TEST_F(Yard, nothing_falls_under_a_roof_and_wind_moves_the_dry_patch) {
    const RainCover roof = flat_roof();
    const Vec2 low = { roof.at.x - 1.8f, roof.at.y - 1.8f };
    const Vec2 high = { roof.at.x + 1.8f, roof.at.y + 1.8f };
    Rain *rain = &fixture->rain;
    REQUIRE(rain_add_cover(rain, &roof));
    fixture->air.rain_rate_mm_h = 10;
    step_n(fixture, rain, 2 * SETTLE_STEPS);
    CHECK_INT(count_landings(rain, low, high).ground_in, 0);
    CHECK(count_landings(rain, low, high).roof > 5);
    CHECK_NEAR(rain_rate_at(rain, roof.at), 0, 0);
    CHECK(rain_rate_at(rain, (Vec2){ roof.at.x + 3, roof.at.y }) > 1);

    set_wind(fixture, 5);
    step_n(fixture, rain, 3 * SETTLE_STEPS);
    CHECK(count_landings(rain, low, high).ground_in > 0);
    /* a drop of 1.45 mm (half the water is in larger ones) falls at 5.3 m/s, the wind is 5 * 0.83:
     * 0.38 * 0.783 / sqrt(0.783^2 + 1.65^2) = 0.163, 0.5 m farther east when it is 3 m lower */
    CHECK_NEAR(rain->slant.x, 0.163, 0.003);
    CHECK_NEAR(rain_rate_at(rain, (Vec2){ roof.at.x + 2.3f, roof.at.y }), 0, 0);
    CHECK(rain_rate_at(rain, (Vec2){ roof.at.x - 1.9f, roof.at.y }) > 1);
    CHECK(rain_rate_at(rain, (Vec2){ roof.at.x + 2.9f, roof.at.y }) > 1);
}

/* a sloping roof, no wind: what it catches comes down in a row before its lower edge */
TEST_F(Yard, roof_drips_from_its_lower_edge_what_it_has_caught) {
    RainCover roof = flat_roof();
    roof.rise.y = 0.5f;
    Rain *rain = &fixture->rain;
    REQUIRE(rain_add_cover(rain, &roof));
    fixture->air.rain_rate_mm_h = 20;
    double caught_mm3 = 0, dripped_mm3 = 0;
    for (int32_t i = 0; i < 1200; i++) {
        uint32_t from = rain->landed;
        step_n(fixture, rain, 1);
        for (; from != rain->landed; from++) {
            const RainLanding *landing = &rain->landings[from % RAIN_LANDINGS];
            const double d = landing->diameter_mm;
            if (landing->surface == RAIN_ON_ROOF) {
                caught_mm3 += d * d * d;
            } else if (landing->diameter_mm == 5) {
                dripped_mm3 += d * d * d;
                CHECK_NEAR(landing->at.y, roof.at.y - 2, 0.35);
                CHECK_NEAR(landing->at.x, roof.at.x, 2.01);
            }
        }
    }
    CHECK(caught_mm3 > 2000);
    CHECK_REL(dripped_mm3, caught_mm3, 0.15); /* the last ones hang or are on their way */
}

/* she stands 9 m west of the middle of a roof of 4 m, then 11 m: the box ends 10.2 m from her */
TEST_F(Yard, eaves_drip_nowhere_but_at_the_roof) {
    RainCover roof = flat_roof();
    roof.rise.y = 0.5f;
    Rain *rain = &fixture->rain;
    REQUIRE(rain_add_cover(rain, &roof));
    fixture->air.rain_rate_mm_h = 20;
    set_wind(fixture, 6);
    int32_t dripped = 0;
    for (int32_t i = 0; i < 1500; i++) {
        fixture->around.centre_m = (Vec2){ roof.at.x - (i < 900 ? 9.0f : 11.0f), roof.at.y };
        uint32_t from = rain->landed;
        step_n(fixture, rain, 1);
        for (; from != rain->landed; from++) {
            const RainLanding *landing = &rain->landings[from % RAIN_LANDINGS];
            if (landing->diameter_mm == 5) {
                CHECK_NEAR(landing->at.x, roof.at.x, 2.01 + 0.8);
                dripped++;
            }
        }
    }
    CHECK(dripped > 20);
}

/* a shelf of 2 cm, thinner than a step of the fall */
TEST_F(Yard, thin_cover_lets_nothing_through) {
    RainCover shelf = flat_roof();
    shelf.thick_m = 0.02f;
    Rain *rain = &fixture->rain;
    REQUIRE(rain_add_cover(rain, &shelf));
    fixture->air.rain_rate_mm_h = 20;
    step_n(fixture, rain, 5 * SETTLE_STEPS);
    const Vec2 low = { shelf.at.x - 1.8f, shelf.at.y - 1.8f };
    CHECK_INT(count_landings(rain, low, (Vec2){ low.x + 3.6f, low.y + 3.6f }).ground_in, 0);
    CHECK_NEAR(rain_rate_at(rain, shelf.at), 0, 0);
}

/* a pillar 4 m high: its windward side is hit all the way up, not only its top */
TEST_F(Yard, drops_that_the_wind_drives_against_a_side_land_on_the_side) {
    const Shape pillar = shape_post((Vec3){ 66, 64, 0 }, 1, 4);
    const SurfaceProps stone = { 0 };
    Rain *rain = &fixture->rain;
    REQUIRE(colliders_add(&fixture->colliders, &pillar, &stone) != COLLIDER_NONE);
    set_wind(fixture, 15);
    fixture->air.rain_rate_mm_h = 20;
    step_n(fixture, rain, 10 * SETTLE_STEPS);
    int32_t low = 0, high = 0;
    for (uint32_t i = 0; i < rain->landed && i < RAIN_LANDINGS; i++) {
        const RainLanding *landing = &rain->landings[i];
        low += landing->surface == RAIN_ON_SOLID && landing->at.z < 2;
        high += landing->surface == RAIN_ON_SOLID && landing->at.z == 4;
    }
    CHECK(low > 0);
    CHECK(high > low);
}

TEST_F(Yard, hash_sees_what_hangs_on_a_roof_and_the_slant) {
    const RainCover roof = flat_roof();
    REQUIRE(rain_add_cover(&fixture->rain, &roof));
    const uint32_t before = rain_hash(&fixture->rain);
    fixture->rain.covers[0].held_mm3 = 1;
    const uint32_t wet = rain_hash(&fixture->rain);
    CHECK(wet != before);
    fixture->rain.slant.y = 0.1f;
    CHECK(rain_hash(&fixture->rain) != wet);
}

TEST_F(Yard, full_list_of_covers_takes_no_more) {
    const RainCover roof = flat_roof();
    for (int32_t i = 0; i < RAIN_COVERS_MAX; i++) {
        CHECK(rain_add_cover(&fixture->rain, &roof));
    }
    CHECK(!rain_add_cover(&fixture->rain, &roof));
    CHECK_INT(fixture->rain.cover_count, RAIN_COVERS_MAX);
}

TEST(in_the_lane_the_house_and_the_pine_keep_the_rain_off) {
    static Scene scene;
    REQUIRE(scene_init(&scene, &(SceneConfig){ .def = scene_find("lane"),
                                               .sim = { .seed = SEED },
                                               .cells_per_metre = 16 }));
    scene_hold_rain(&scene, 20);
    wind_set_mean(&scene.sim.wind, (Vec2){ 0, 0 });
    const Input still = input_neutral();
    for (int32_t i = 0; i < 600; i++) {
        scene_step(&scene, &still);
    }
    const Vec2 lane = LANE_AT_M;
    const Counted under_eaves =
        count_landings(&scene.sim.rain, (Vec2){ lane.x - 6, lane.y + LANE_HOUSE_SOUTH_M - 0.3f },
                       (Vec2){ lane.x + 1.2f, lane.y + LANE_HOUSE_NORTH_M + 0.3f });
    CHECK(under_eaves.roof > 50);
    CHECK(under_eaves.leaves > 5);
    CHECK_INT(under_eaves.ground_in, 0);
    int32_t inside = 0; /* behind the edge of the eaves and below the roof */
    for (int32_t i = 0; i < scene.sim.rain.count; i++) {
        const float x = scene.sim.rain.x_m[i] - lane.x, y = scene.sim.rain.y_m[i] - lane.y;
        inside += x > LANE_HOUSE_WEST_M && x < LANE_HOUSE_EAST_M && y > 2.5f && y < 7 &&
                  scene.sim.rain.z_m[i] < 2.5f;
    }
    CHECK_INT(inside, 0);
    CHECK(rain_rate_at(&scene.sim.rain, lane) > 0);
    CHECK_NEAR(rain_rate_at(&scene.sim.rain, (Vec2){ lane.x + 4.7f, lane.y + 0.7f }), 0, 0);
    scene_shutdown(&scene);
}

/* ground_in: those of the ground inside the rectangle */
static Counted count_landings(const Rain *rain, Vec2 low, Vec2 high) {
    Counted count = { 0 };
    for (uint32_t i = 0; i < rain->landed && i < RAIN_LANDINGS; i++) {
        const RainLanding *landing = &rain->landings[i];
        const bool is_in = landing->at.x > low.x && landing->at.x < high.x &&
                           landing->at.y > low.y && landing->at.y < high.y;
        count.ground += landing->surface == RAIN_ON_GROUND;
        count.solid += landing->surface == RAIN_ON_SOLID;
        count.roof += landing->surface == RAIN_ON_ROOF;
        count.leaves += landing->surface == RAIN_ON_LEAVES;
        count.ground_in += landing->surface == RAIN_ON_GROUND && is_in;
    }
    return count;
}
