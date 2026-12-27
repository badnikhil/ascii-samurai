/* puddles: that no water is lost or made, that it lies level in the hollows, that rain fills them
 * and soil, sun and wind empty them, also while nobody is there, and that her steps splash */
#include "check.h"

#include <math.h>
#include <string.h>

#include "puddles.h"

#define SEED 7u
#define POSTS 65
#define TURNS 12 /* steps in which every row has its turn */
#define HOUR_STEPS 3600
#define MIDDLE { 32, 32 }
#define UNITS_PER_M 1e5f

typedef struct {
    Puddles puddles;
    Atmosphere air;
    SkyLight sky;
    Terrain terrain;
    Colliders colliders;
    Grass grass;
    GroundGrid grid;
    Rain rain;
    SimClock clock;
    Biomes biomes; /* no map */
    PuddlesAround around;
} Yard;

static bool yard_setup(Yard *fixture);
static void yard_teardown(Yard *fixture);
static void step_n(Yard *yard, int32_t steps);
static void soil_everywhere(Yard *yard, uint8_t cover);
static uint64_t water_in(const Puddles *p, GroundRect rect);
static double mean_mm(const Yard *yard);
static double share_under_water(const Yard *yard);
static void ground_changes(Yard *yard);
static float level_m(const Yard *yard, GroundCell cell);
static uint16_t *water_at(Yard *yard, Vec2 at);

FIXTURE(Yard, yard_setup, yard_teardown)

TEST_F(Yard, dry_weather_leaves_the_ground_dry) {
    step_n(fixture, 5 * TURNS);
    CHECK_INT(water_in(&fixture->puddles, ground_bounds(&fixture->grid)), 0);
    CHECK_NEAR(puddles_wetness_at(&fixture->puddles, (Vec2)MIDDLE), 0, 0);
}

/* time stands: no rain, no soaking, no drying; only the flow is left */
TEST_F(Yard, water_that_runs_is_neither_lost_nor_made) {
    clock_set_time_scale(&fixture->clock, 0);
    step_n(fixture, TURNS); /* the dry minutes before the start are over */
    *water_at(fixture, (Vec2){ 30, 31 }) = 60000;
    *water_at(fixture, (Vec2){ 33, 32 }) = 45000;
    const uint64_t before = water_in(&fixture->puddles, ground_bounds(&fixture->grid));
    for (int32_t i = 0; i < 20; i++) {
        step_n(fixture, TURNS);
        CHECK_INT(water_in(&fixture->puddles, ground_bounds(&fixture->grid)), before);
    }
    CHECK(*water_at(fixture, (Vec2){ 30, 31 }) < 6000);
}

/* a dip of 30 cm: the water of its rim ends in its middle, with a level surface */
TEST_F(Yard, water_runs_downhill_and_comes_to_rest_level) {
    terrain_add_hill(&fixture->terrain, (Vec2)MIDDLE, -0.3f, 3);
    clock_set_time_scale(&fixture->clock, 0);
    for (int32_t i = 0; i < 10; i++) {
        *water_at(fixture, (Vec2){ 29.0f + (float)i * 0.5f, 34 }) = 50000;
    }
    step_n(fixture, 400 * TURNS);
    const GroundCell middle = ground_cell_of((Vec2)MIDDLE);
    const float level = level_m(fixture, middle);
    CHECK(puddles_depth_mm(&fixture->puddles, (Vec2)MIDDLE) > 10);
    int32_t standing = 0;
    for (int32_t i = -12; i <= 12; i++) {
        const GroundCell cell = { middle.ix + i, middle.iy };
        if (puddles_depth_mm(&fixture->puddles, ground_cell_centre(cell)) > 0) {
            CHECK_NEAR(level_m(fixture, cell), level, 0.001);
            standing++;
        }
    }
    CHECK(standing >= 4);
    CHECK_INT(*water_at(fixture, (Vec2){ 32, 38 }), 0);
}

/* 10 mm of rain in an hour: trodden earth lets 6 in and the mud in its hollows 2, sand all of it,
 * and the skin stays wet */
TEST_F(Yard, rain_stands_on_earth_and_goes_into_sand) {
    fixture->rain.rate_mm_h = 10;
    step_n(fixture, HOUR_STEPS);
    const double dried = fixture->puddles.sum.drying / (double)PUDDLES_UNITS_PER_MM;
    CHECK(mean_mm(fixture) > 10 - 6 - dried);
    CHECK(mean_mm(fixture) < 10 - 2 - dried);
    CHECK(dried > 0.05);
    fixture->terrain.sea_level_m = -1; /* the yard is a beach now */
    ground_changes(fixture);
    step_n(fixture, HOUR_STEPS); /* the hollows hold more than two centimetres */
    CHECK_NEAR(mean_mm(fixture), PUDDLES_SKIN_MM, 0.05);
}

TEST_F(Yard, turf_takes_what_earth_leaves_standing) {
    soil_everywhere(fixture, 255);
    fixture->rain.rate_mm_h = 8;
    step_n(fixture, HOUR_STEPS / 2);
    CHECK(mean_mm(fixture) < (double)PUDDLES_SKIN_MM + 0.05);
    CHECK_NEAR(puddles_wetness_at(&fixture->puddles, (Vec2)MIDDLE), 1, 0.05);
}

/* the hollows of level trodden ground: wet after minutes, puddles after an hour, never a lake */
TEST_F(Yard, level_ground_has_puddles_and_ways_between_them) {
    fixture->rain.rate_mm_h = 4;
    step_n(fixture, HOUR_STEPS / 6);
    CHECK_NEAR(share_under_water(fixture), 0, 0);
    step_n(fixture, HOUR_STEPS * 5 / 6);
    CHECK(share_under_water(fixture) < 0.10);
    fixture->rain.rate_mm_h = 20;
    step_n(fixture, HOUR_STEPS / 6);
    CHECK(share_under_water(fixture) > 0.10);
    CHECK(share_under_water(fixture) < 0.50);
}

TEST_F(Yard, each_ground_of_the_map_has_its_own_thirst) {
    static const Biome WETTER[] = { BIOME_RIVER, BIOME_FOREST, BIOME_PATH, BIOME_WETLAND };
    static uint8_t map[POSTS * POSTS];
    double left[4];
    fixture->rain.rate_mm_h = 45;
    fixture->biomes = (Biomes){ .posts_x = POSTS, .posts_y = POSTS, .biome = map };
    for (int32_t i = 0; i < 4; i++) {
        memset(map, WETTER[i], sizeof map);
        ground_changes(fixture);
        memset(fixture->puddles.water, 0, 256 * 256 * sizeof(uint16_t));
        step_n(fixture, HOUR_STEPS / 4);
        left[i] = mean_mm(fixture);
    }
    CHECK_NEAR(left[0], 0, 0.7); /* what fell since its last turn, and the skin */
    CHECK(left[1] > left[0]);
    CHECK(left[2] > left[1] + 3);
    CHECK(left[3] > left[2] + 0.5);
}

/* the grass goes by blocks of a metre; a puddle that reached it would be cut off straight */
TEST_F(Yard, puddles_end_before_the_grass) {
    const GroundGrid *grid = &fixture->grid;
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        fixture->grass.cover[i] = i / grid->cols % 32 < 12 ? 0 : 255; /* paths 3 m wide */
    }
    ground_changes(fixture);
    fixture->rain.rate_mm_h = 20;
    step_n(fixture, HOUR_STEPS / 2);
    int32_t middle = 0, edge = 0;
    const GroundRect rect = ground_clip(grid, grid->active);
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            const bool is_deep =
                puddles_depth_mm(&fixture->puddles, ground_cell_centre((GroundCell){ ix, iy })) >=
                PUDDLES_DEEP_MM;
            middle += is_deep && (iy % 32 == 5 || iy % 32 == 6);
            edge += is_deep && (iy % 32 == 0 || iy % 32 == 11);
        }
    }
    CHECK(middle > 50);
    CHECK(edge < middle / 5);
}

/* a rain held from the start is ten minutes old: the ground is dark, the puddles are to come */
TEST_F(Yard, held_rain_began_ten_minutes_ago) {
    atmosphere_hold_rain(&fixture->air, 20);
    atmosphere_settle(&fixture->air, clock_calendar_day(&fixture->clock));
    fixture->rain.rate_mm_h = 20;
    step_n(fixture, TURNS);
    CHECK_NEAR(puddles_wetness_at(&fixture->puddles, (Vec2)MIDDLE), 1, 0);
    CHECK(share_under_water(fixture) < 0.05);
}

TEST_F(Yard, sun_and_wind_dry_the_ground_within_hours) {
    uint64_t left[2];
    for (int32_t sunny = 0; sunny < 2; sunny++) {
        fixture->sky.sun_dir = (Vec3){ 0, 0, 1 };
        fixture->sky.sun_lux = sunny ? 1e5f : 0;
        *water_at(fixture, (Vec2)MIDDLE) = PUDDLES_SKIN;
        step_n(fixture, HOUR_STEPS / 2);
        left[sunny] = *water_at(fixture, (Vec2)MIDDLE);
    }
    CHECK(left[0] > left[1]);
    CHECK(left[0] < PUDDLES_SKIN);
    step_n(fixture, 5 * HOUR_STEPS);
    CHECK_INT(*water_at(fixture, (Vec2)MIDDLE), 0);
}

TEST_F(Yard, house_keeps_its_ground_dry_and_its_eaves_wet_a_strip) {
    const RainCover roof = { { 32, 32 }, { 3, 2 }, 3, 0.2f, { 0, 0.4f }, false, RAIN_ON_ROOF, 0 };
    CHECK(rain_add_cover(&fixture->rain, &roof));
    const Shape wall = shape_wall((Vec3){ 32, 32, 0 }, (Vec2){ 2, 1 }, 2.5f);
    CHECK(colliders_add(&fixture->colliders, &wall, &SURFACE_HARD_SOIL) != COLLIDER_NONE);
    fixture->rain.rate_mm_h = 4;
    step_n(fixture, 2 * TURNS);
    const GroundRect inside = ground_rect_covering((Vec2){ 30.1f, 31.1f }, (Vec2){ 33.8f, 32.8f });
    CHECK_INT(water_in(&fixture->puddles, inside), 0);
    CHECK(puddles_wetness_at(&fixture->puddles, (Vec2){ 32, 29.9f }) >
          4 * puddles_wetness_at(&fixture->puddles, (Vec2){ 32, 27 }));
    CHECK(puddles_wetness_at(&fixture->puddles, (Vec2){ 32, 34.1f }) > 0);
    CHECK_NEAR(puddles_wetness_at(&fixture->puddles, (Vec2){ 32, 34.1f }),
               puddles_wetness_at(&fixture->puddles, (Vec2){ 32, 27 }), 0.05);
}

/* it rains 30 hours while she is elsewhere, and then it is as wet as if she had stood there */
TEST_F(Yard, ground_that_slept_has_had_its_rain_and_its_drying) {
    step_n(fixture, TURNS);
    atmosphere_hold_rain(&fixture->air, 6);
    atmosphere_settle(&fixture->air, clock_calendar_day(&fixture->clock));
    clock_set_calendar(&fixture->clock, fixture->clock.day_of_year, fixture->clock.day_s + 3600);
    step_n(fixture, TURNS);
    CHECK_NEAR(puddles_wetness_at(&fixture->puddles, (Vec2)MIDDLE), 1, 0);
    CHECK(mean_mm(fixture) > (double)PUDDLES_SKIN_MM - 0.05);
    CHECK(mean_mm(fixture) < 4);
    atmosphere_hold_rain(&fixture->air, 0);
    atmosphere_settle(&fixture->air, clock_calendar_day(&fixture->clock));
    clock_set_calendar(&fixture->clock, fixture->clock.day_of_year + 2, fixture->clock.day_s);
    step_n(fixture, TURNS);
    CHECK_INT(water_in(&fixture->puddles, fixture->grid.active), 0);
}

TEST_F(Yard, her_foot_splashes_once_and_only_where_water_stands) {
    HeroGait gait = { .vigour = 1 };
    Foot *foot = &gait.foot[SIDE_LEFT];
    foot->sole = (Vec3){ 32, 32, 0 };
    foot->planted = true;
    puddles_tread(&fixture->puddles, &gait, &(KoiPond){ 0 }, &fixture->rain);
    CHECK_INT(fixture->rain.landed, 0);
    foot->planted = false;
    puddles_tread(&fixture->puddles, &gait, &(KoiPond){ 0 }, &fixture->rain);
    *water_at(fixture, (Vec2)MIDDLE) = PUDDLES_SKIN + 500;
    foot->planted = true;
    puddles_tread(&fixture->puddles, &gait, &(KoiPond){ 0 }, &fixture->rain);
    const uint32_t splashed = fixture->rain.landed;
    CHECK(splashed > 0);
    CHECK_INT(fixture->rain.landings[0].surface, RAIN_BY_FOOT);
    puddles_tread(&fixture->puddles, &gait, &(KoiPond){ 0 }, &fixture->rain);
    CHECK_INT(fixture->rain.landed, splashed);
}

TEST_F(Yard, same_rain_leaves_the_same_puddles) {
    fixture->rain.rate_mm_h = 12;
    step_n(fixture, 900);
    CHECK_GOLDEN("a_quarter_of_an_hour_of_12_mm_h", puddles_hash(&fixture->puddles));
    const uint32_t before = puddles_hash(&fixture->puddles);
    *water_at(fixture, (Vec2)MIDDLE) += 1;
    CHECK(puddles_hash(&fixture->puddles) != before);
}

static bool yard_setup(Yard *fixture) {
    clock_init(&fixture->clock);
    rain_init(&fixture->rain, SEED);
    fixture->air.temp_c = 20;
    fixture->air.dew_point_c = 12;
    fixture->air.wind_mean_mps = (Vec2){ 3, 0 };
    fixture->air.is_held = true;
    fixture->around =
        (PuddlesAround){ &fixture->air,   &fixture->sky,  &fixture->terrain, &fixture->colliders,
                         &fixture->grass, &fixture->rain, &fixture->clock,   &fixture->biomes };
    const GroundRect extent = { 0, 0, 256, 256 };
    if (!terrain_init(&fixture->terrain, POSTS, POSTS) ||
        !colliders_init(&fixture->colliders, 16) ||
        !ground_init(&fixture->grid, extent, &fixture->clock) ||
        !grass_init(&fixture->grass, &fixture->grid, SEED)) {
        return false;
    }
    fixture->terrain.sea_level_m = -50;
    ground_step(&fixture->grid, (Vec2)MIDDLE, &fixture->clock);
    return puddles_init(&fixture->puddles, &fixture->grid, SEED);
}

static void yard_teardown(Yard *fixture) {
    puddles_shutdown(&fixture->puddles);
    grass_shutdown(&fixture->grass);
    ground_shutdown(&fixture->grid);
    colliders_shutdown(&fixture->colliders);
    terrain_shutdown(&fixture->terrain);
}

static void step_n(Yard *yard, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        clock_step(&yard->clock);
        ground_step(&yard->grid, (Vec2)MIDDLE, &yard->clock);
        puddles_step(&yard->puddles, &yard->around);
    }
}

static void soil_everywhere(Yard *yard, uint8_t cover) {
    memset(yard->grass.cover, cover, (size_t)yard->grid.cols * (size_t)yard->grid.rows);
    ground_changes(yard);
}

static uint64_t water_in(const Puddles *p, GroundRect rect) {
    uint64_t sum = 0;
    rect = ground_clip(p->grid, rect);
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            sum += p->water[ground_index(p->grid, ix, iy)];
        }
    }
    return sum;
}

static double mean_mm(const Yard *yard) {
    return (double)water_in(&yard->puddles, yard->grid.active) /
           ((double)PUDDLES_CELLS * (double)PUDDLES_UNITS_PER_MM);
}

static double share_under_water(const Yard *yard) {
    int32_t puddle = 0, all = 0;
    const GroundRect rect = ground_clip(&yard->grid, yard->grid.active);
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++, all++) {
            const Vec2 at = ground_cell_centre((GroundCell){ ix, iy });
            puddle += puddles_depth_mm(&yard->puddles, at) >= PUDDLES_DEEP_MM;
        }
    }
    return (double)puddle / all;
}

static void ground_changes(Yard *yard) {
    yard->grass.fields_hash++;
}

static float level_m(const Yard *yard, GroundCell cell) {
    const Puddles *p = &yard->puddles;
    const int32_t near =
        cell.ix % GROUND_ACTIVE_COLS + cell.iy % GROUND_ACTIVE_ROWS * GROUND_ACTIVE_COLS;
    return (float)p->bed[near] / UNITS_PER_M + puddles_depth_mm(p, ground_cell_centre(cell)) / 1000;
}

static uint16_t *water_at(Yard *yard, Vec2 at) {
    return &yard->puddles.water[ground_index_at(&yard->grid, at)];
}
