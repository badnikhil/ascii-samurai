#include "check.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bamboo.h"
#include "physics_constants.h"
#include "sim.h"

#define SEED 11u
#define SIDE 65 /* posts of the test's own land */
#define COLLIDERS 8192
#define PATH_ROW 32
#define STEPS_PER_S 60
#define FULL_TURN 6.2831853f

static const Vec2 MIDDLE = { 32, 32 };

typedef struct { /* level ground, bamboo all over it but for one way through from west to east */
    Terrain terrain;
    Biomes biomes;
    Colliders colliders;
    Bamboo bamboo;
    WindField wind;
} Grove;

static bool grove_setup(Grove *fixture);
static void grove_teardown(Grove *fixture);
static bool plant_with(Grove *grove, uint32_t seed);
static void blow(Grove *grove, Vec2 mean_mps, int32_t steps);
static int32_t lonely_culm(const Bamboo *bamboo);
static void take_wind_away(WindField *wind);
static float deepest_overlap_m(const Bamboo *bamboo);
static BambooRun leave_only_two(Grove *grove);
static float speed_up_to(const Bamboo *bamboo);

FIXTURE(Grove, grove_setup, grove_teardown)

/* First frequencies by the method of finite elements (80 beam elements with their weight), of tubes
 * of 12 GPa and 1100 kg/m^3 with 0.3 of their mass in leaves above 0.6 of the height. */
TEST(culm_sways_as_fast_as_a_beam_of_its_size) {
    static const struct {
        float thick_m, height_m;
        double hz;
    } BEAMS[] = { { 0.05f, 8, 0.349 },  { 0.07f, 10, 0.295 }, { 0.09f, 12, 0.244 },
                  { 0.12f, 15, 0.177 }, { 0.06f, 10, 0.234 }, { 0.10f, 12, 0.283 },
                  { 0.08f, 12, 0.201 }, { 0.11f, 15, 0.148 }, { 0.14f, 18, 0.093 } };
    for (size_t i = 0; i < sizeof BEAMS / sizeof BEAMS[0]; i++) {
        const BambooBeam beam = bamboo_beam(BEAMS[i].height_m, BEAMS[i].thick_m / 2, 0.6f);
        CHECK_REL(sqrtf(beam.spring_per_s2) / FULL_TURN, BEAMS[i].hz, 0.12);
    }
}

TEST_F(Grove, culm_let_go_swings_at_its_own_frequency_and_comes_to_rest) {
    Bamboo *bamboo = &fixture->bamboo;
    const int32_t culm = lonely_culm(bamboo);
    REQUIRE(culm >= 0);
    take_wind_away(&fixture->wind);
    bamboo->rest_x[culm] = bamboo->rest_y[culm] = bamboo->lean_y[culm] =
        0; /* bent ones are stiffer */
    bamboo->lean_x[culm] = 0.05f;
    int32_t crossings = 0, last = 0, first = 0;
    for (int32_t step = 1; step <= 30 * STEPS_PER_S; step++) {
        const float before = bamboo->lean_x[culm] - bamboo->rest_x[culm];
        bamboo_step(bamboo, &fixture->wind, MIDDLE, SIM_DT_S);
        const float after = bamboo->lean_x[culm] - bamboo->rest_x[culm];
        if (before > 0 && after <= 0) {
            first = crossings == 0 ? step : first;
            last = step;
            crossings++;
        }
    }
    REQUIRE(crossings > 2);
    const double hz = (double)(crossings - 1) * STEPS_PER_S / (last - first);
    CHECK_REL(hz, sqrtf(bamboo->spring[culm]) / FULL_TURN, 0.03);
    for (int32_t step = 0; step < 60 * STEPS_PER_S; step++) {
        bamboo_step(bamboo, &fixture->wind, MIDDLE, SIM_DT_S);
    }
    CHECK_NEAR(bamboo->lean_x[culm], bamboo->rest_x[culm], 1e-3);
}

TEST_F(Grove, grove_stands_still_in_still_air) {
    take_wind_away(&fixture->wind);
    for (int32_t step = 0; step < 60 * STEPS_PER_S;
         step++) { /* those that hang into each other part */
        bamboo_step(&fixture->bamboo, &fixture->wind, MIDDLE, SIM_DT_S);
    }
    const uint32_t knocked = fixture->bamboo.knocked;
    for (int32_t step = 0; step < 10 * STEPS_PER_S; step++) {
        bamboo_step(&fixture->bamboo, &fixture->wind, MIDDLE, SIM_DT_S);
    }
    CHECK(speed_up_to(&fixture->bamboo) < 0.02f);
    CHECK_INT(fixture->bamboo.knocked, knocked);
}

TEST_F(Grove, stronger_wind_bends_it_further_the_way_it_blows) {
    double breeze = 0, gale = 0, across = 0;
    const Bamboo *bamboo = &fixture->bamboo;
    blow(fixture, (Vec2){ 5, 0 }, 10 * STEPS_PER_S);
    for (int32_t i = 0; i < bamboo->count; i++) {
        breeze += (double)(bamboo->lean_x[i] - bamboo->rest_x[i]) / bamboo->count;
    }
    blow(fixture, (Vec2){ 15, 0 }, 10 * STEPS_PER_S);
    for (int32_t i = 0; i < bamboo->count; i++) {
        gale += (double)(bamboo->lean_x[i] - bamboo->rest_x[i]) / bamboo->count;
        across += (double)(bamboo->lean_y[i] - bamboo->rest_y[i]) / bamboo->count;
    }
    printf("    mean lean in 5 m/s %.3f rad, in 15 m/s %.3f\n", breeze, gale);
    CHECK(breeze > 0.02);
    CHECK(gale > 2.5 * breeze);
    CHECK(gale < 1.5); /* no culm lies down */
    CHECK(fabs(across) < 0.3 * gale);
}

/* two gusts at places far apart do not come at the same moment */
TEST_F(Grove, gust_goes_through_it_as_a_wave) {
    double same = 0, early = 0, late = 0;
    static float west[20 * STEPS_PER_S], east[20 * STEPS_PER_S];
    const Bamboo *bamboo = &fixture->bamboo;
    blow(fixture, (Vec2){ 8, 0 }, 20 * STEPS_PER_S);
    for (int32_t step = 0; step < 20 * STEPS_PER_S; step++) {
        blow(fixture, (Vec2){ 8, 0 }, 1);
        for (int32_t i = 0; i < bamboo->count; i++) {
            west[step] += bamboo->culms[i].x_m < 16 ? bamboo->lean_x[i] : 0;
            east[step] += bamboo->culms[i].x_m > 48 ? bamboo->lean_x[i] : 0;
        }
    }
    double mean_w = 0, mean_e = 0;
    const int32_t count = 20 * STEPS_PER_S, lag = 5 * STEPS_PER_S; /* 48 m, at 8 to 12 m/s */
    for (int32_t step = 0; step < count; step++) {
        mean_w += (double)west[step] / count;
        mean_e += (double)east[step] / count;
    }
    for (int32_t step = lag; step < count - lag; step++) {
        const double here = (double)west[step] - mean_w;
        same += here * ((double)east[step] - mean_e);
        late += here * ((double)east[step + lag] - mean_e);
        early += here * ((double)east[step - lag] - mean_e);
    }
    CHECK(late > same);
    CHECK(late > early);
}

/* Two of the same size run into each other: they part, more slowly than they came, their pushes
 * are equal, and the sound hears of it once. */
TEST_F(Grove, neighbours_knock_and_are_thrown_back) {
    Bamboo *bamboo = &fixture->bamboo;
    const BambooRun two = leave_only_two(fixture);
    const int32_t a = two.from, b = two.to;
    bamboo->rate_x[a] = 0.6f; /* 4 m of arm at the top: more than the gap */
    int32_t step = 0;
    while (bamboo->knocked == 0 && step++ < 5 * STEPS_PER_S) {
        CHECK_NEAR(bamboo->rate_x[b], 0, 1e-6);
        bamboo_step(bamboo, &fixture->wind, MIDDLE, SIM_DT_S);
    }
    REQUIRE(bamboo->knocked == 1);
    const BambooKnock knock = bamboo->knocks[0];
    CHECK(knock.speed_mps > 0.5f && knock.speed_mps < 0.6f * 4);
    CHECK(knock.at_m.z > 6 && knock.at_m.z <= 12.01f);
    CHECK_NEAR(knock.at_m.y, 32, 0.01);
    CHECK_INT(knock.step, bamboo->step);
    CHECK(bamboo->rate_x[b] > bamboo->rate_x[a]); /* they part */
    CHECK((bamboo->rate_x[b] - bamboo->rate_x[a]) * 4 < knock.speed_mps);
    for (step = 0; step < 5; step++) { /* it came fast and was past the other above the knock */
        bamboo_step(bamboo, &fixture->wind, MIDDLE, SIM_DT_S);
    }
    CHECK_NEAR(deepest_overlap_m(bamboo), 0, 0.001);
}

/* the way between them is nothing but rounding there: it must not push them aside or through */
TEST_F(Grove, two_that_cross_exactly_go_back_to_their_own_sides) {
    Bamboo *bamboo = &fixture->bamboo;
    const BambooRun two = leave_only_two(fixture);
    bamboo->culms[two.to].y_m += 4e-6f; /* the least step of a float there */
    bamboo->lean_x[two.from] = 0.1f;
    bamboo->lean_x[two.to] = -0.1f;
    bamboo_step(bamboo, &fixture->wind, MIDDLE, SIM_DT_S);
    CHECK(bamboo->lean_x[two.from] < 0.099f && bamboo->lean_x[two.to] > -0.099f);
    CHECK_NEAR(bamboo->lean_y[two.from], 0, 1e-3);
    CHECK_NEAR(bamboo->lean_y[two.to], 0, 1e-3);
}

TEST_F(Grove, culms_do_not_stand_in_each_other_in_a_gale) {
    blow(fixture, (Vec2){ 14, 5 }, 20 * STEPS_PER_S);
    CHECK(fixture->bamboo.knocked > 10);
    CHECK(deepest_overlap_m(&fixture->bamboo) <
          0.02f); /* one pass a step: a few push each other in */
    for (int32_t i = 0; i < fixture->bamboo.count; i++) {
        REQUIRE(isfinite(fixture->bamboo.lean_x[i]) && isfinite(fixture->bamboo.lean_y[i]));
    }
}

TEST_F(Grove, culms_have_the_sizes_of_bamboo) {
    const Bamboo *bamboo = &fixture->bamboo;
    int32_t shoots = 0;
    for (int32_t i = 0; i < bamboo->count; i++) {
        const BambooCulm *culm = &bamboo->culms[i];
        if (bamboo_is_shoot(culm)) {
            shoots++;
            CHECK(culm->height_m <= 1.5f);
            continue;
        }
        CHECK(culm->height_m >= 12 && culm->height_m <= 18);
        CHECK(bamboo->spring[i] > 0); /* else it falls over by its own weight */
        CHECK(culm->radius_m >= 0.04f && culm->radius_m <= 0.07f);
        CHECK(colliders_get(&fixture->colliders, culm->collider) != NULL);
        CHECK_NEAR(bamboo_radius_m(culm, 0), culm->radius_m, 1e-6);
        CHECK_NEAR(bamboo_radius_m(culm, culm->height_m), BAMBOO_TIP_RADIUS_M, 1e-6);
    }
    CHECK(shoots > 20 && shoots < bamboo->count / 8);
    CHECK(bamboo->count > 1500 && bamboo->count < 3500); /* of 64 x 64 m, some 0.65 for each m^2 */
}

TEST_F(Grove, nothing_grows_on_a_way_or_in_water_or_so_near_that_it_is_in_the_way) {
    static const Biome FREE[] = { BIOME_PATH, BIOME_RIVER,   BIOME_BROOK, BIOME_POND,
                                  BIOME_SEA,  BIOME_VILLAGE, BIOME_ROCK };
    for (size_t kind = 0; kind < sizeof FREE / sizeof FREE[0]; kind++) {
        memset(fixture->biomes.biome + PATH_ROW * SIDE, FREE[kind], SIDE);
        REQUIRE(plant_with(fixture, SEED));
        int32_t beside = 0, on_it = 0;
        for (int32_t i = 0; i < fixture->bamboo.count; i++) {
            const float off_m = fabsf(fixture->bamboo.culms[i].y_m - PATH_ROW);
            on_it += off_m <= 0.5f + 0.5f; /* half the way, and her shoulders */
            beside += off_m < 3;
        }
        CHECK_INT(on_it, 0);
        CHECK(beside > 60); /* and the wall begins right behind that */
    }
}

/* else those at the edge are pushed for ever and never swing back */
TEST_F(Grove, culms_too_far_away_stand_still) {
    Bamboo *bamboo = &fixture->bamboo;
    const Vec2 far = { MIDDLE.x - 4 * BAMBOO_TILE_M, MIDDLE.y };
    blow(fixture, (Vec2){ 12, 5 }, 5 * STEPS_PER_S);
    int32_t asleep = 0, moving = 0, moved = 0;
    static float lean[BAMBOO_MAX];
    for (int32_t step = 0; step <= 20 * STEPS_PER_S; step++) {
        bamboo_step(bamboo, &fixture->wind, far, SIM_DT_S);
        if (step == 0) {
            memcpy(lean, bamboo->lean_x, sizeof lean);
        }
    }
    for (int32_t i = 0; i < bamboo->count; i++) {
        if (bamboo->culms[i].x_m > far.x + BAMBOO_AWAKE_M + BAMBOO_TILE_M) {
            asleep++;
            moving += bamboo->rate_x[i] != 0 || bamboo->rate_y[i] != 0;
            moved += lean[i] != bamboo->lean_x[i];
        }
    }
    CHECK(asleep > 200);
    CHECK_INT(moving, 0);
    CHECK_INT(moved, 0);
}

/* thickets with gaps in which she is seen, and the ground pale with leaves where they stand thick
 */
TEST_F(Grove, culms_stand_in_thickets_and_their_leaves_lie_under_them) {
    const Bamboo *bamboo = &fixture->bamboo;
    int32_t empty = 0, thick = 0;
    double under_thick = 0, under_empty = 0;
    for (int32_t square = 0; square < 16 * 16; square++) { /* of 4 m */
        const int32_t x = square % 16 * 4, y = square / 16 * 4;
        int32_t grown = 0;
        for (int32_t i = 0; i < bamboo->count; i++) {
            const BambooCulm *culm = &bamboo->culms[i];
            grown += culm->leaf_from < 1 && floorf(culm->x_m / 4) * 4 == (float)x &&
                     floorf(culm->y_m / 4) * 4 == (float)y;
        }
        const double lies = bamboo->fallen[x + 2 + (y + 2) * bamboo->tiles_x * BAMBOO_TILE_M];
        empty += grown == 0;
        thick += grown >= 10;
        under_empty += grown == 0 ? lies : 0;
        under_thick += grown >= 10 ? lies : 0;
    }
    REQUIRE(empty > 10 && thick > 40);
    CHECK(under_thick / thick > 200);
    CHECK(under_empty / empty < 100);
}

TEST_F(Grove, same_seed_plants_the_same_grove_and_another_seed_another) {
    const uint32_t first = bamboo_hash(&fixture->bamboo);
    REQUIRE(plant_with(fixture, SEED));
    CHECK_INT(bamboo_hash(&fixture->bamboo), first);
    REQUIRE(plant_with(fixture, SEED + 1));
    CHECK(bamboo_hash(&fixture->bamboo) != first);
}

TEST_F(Grove, moves_the_same_way_every_time) {
    blow(fixture, (Vec2){ 9, 3 }, 5 * STEPS_PER_S);
    CHECK_GOLDEN("grove_after_5_s", bamboo_hash(&fixture->bamboo));
}

TEST_F(Grove, every_step_is_in_the_hash) {
    const uint32_t before = bamboo_hash(&fixture->bamboo);
    fixture->bamboo.rate_y[fixture->bamboo.count - 1] += 1e-3f;
    CHECK(bamboo_hash(&fixture->bamboo) != before);
}

TEST_F(Grove, shoots_come_in_spring_and_those_she_cannot_step_over_are_solid) {
    Bamboo *bamboo = &fixture->bamboo;
    Colliders *colliders = &fixture->colliders;
    const int32_t culms = colliders->count;
    int32_t solid = 0;
    bamboo_set_day(bamboo, colliders, 120);
    CHECK(bamboo->shoots_stand);
    for (int32_t i = 0; i < bamboo->count; i++) {
        const BambooCulm *culm = &bamboo->culms[i];
        if (!bamboo_is_shoot(culm) || culm->height_m < 0.4f) {
            continue;
        }
        solid++;
        REQUIRE(culm->collider != COLLIDER_NONE);
        const Shape shape = colliders_get(colliders, culm->collider)->shape;
        CHECK_NEAR(shape.at.x, culm->x_m, 1e-6);
        CHECK_NEAR(shape.radius_m, culm->radius_m, 1e-6);
        CHECK(shape.z1 > culm->ground_m + 0.3f);
    }
    CHECK(solid > 10);
    CHECK_INT(colliders->count, culms + solid);
    bamboo_set_day(bamboo, colliders, 121);
    CHECK_INT(colliders->count, culms + solid);
    static const int32_t WITHOUT[] = { 182, 300, 1, 90 };
    for (size_t i = 0; i < sizeof WITHOUT / sizeof WITHOUT[0]; i++) {
        bamboo_set_day(bamboo, colliders, WITHOUT[i]);
        CHECK(!bamboo->shoots_stand);
        CHECK_INT(colliders->count, culms);
    }
}

TEST(nothing_grows_without_a_map) {
    Terrain terrain;
    Colliders colliders;
    Bamboo bamboo;
    static WindField wind;
    const Biomes none = { 0 };
    REQUIRE(terrain_init(&terrain, SIDE, SIDE));
    REQUIRE(colliders_init(&colliders, COLLIDERS));
    REQUIRE(bamboo_plant(&bamboo, (MappedLand){ &terrain, &none }, &colliders, SEED));
    CHECK_INT(bamboo.count, 0);
    wind_init(&wind, SEED, MIDDLE, (Vec2){ 5, 0 });
    bamboo_step(&bamboo, &wind, MIDDLE, SIM_DT_S);
    CHECK_INT(bamboo_run(&bamboo, 0, 0, 5).to, 0);
    bamboo_shutdown(&bamboo);
    bamboo_shutdown(&bamboo);
    colliders_shutdown(&colliders);
    terrain_shutdown(&terrain);
}

static bool grove_setup(Grove *fixture) {
    if (!terrain_init(&fixture->terrain, SIDE, SIDE)) {
        return false;
    }
    fixture->biomes.posts_x = fixture->biomes.posts_y = SIDE;
    fixture->biomes.biome = malloc(SIDE * SIDE);
    if (!fixture->biomes.biome) {
        return false;
    }
    memset(fixture->biomes.biome, BIOME_BAMBOO, SIDE * SIDE);
    memset(fixture->biomes.biome + PATH_ROW * SIDE, BIOME_PATH, SIDE);
    wind_init(&fixture->wind, SEED, MIDDLE, (Vec2){ 0, 0 });
    return plant_with(fixture, SEED);
}

static void grove_teardown(Grove *fixture) {
    bamboo_shutdown(&fixture->bamboo);
    colliders_shutdown(&fixture->colliders);
    free(fixture->biomes.biome);
    terrain_shutdown(&fixture->terrain);
}

static bool plant_with(Grove *grove, uint32_t seed) {
    bamboo_shutdown(&grove->bamboo);
    colliders_shutdown(&grove->colliders);
    const MappedLand land = { &grove->terrain, &grove->biomes };
    return colliders_init(&grove->colliders, COLLIDERS) &&
           bamboo_plant(&grove->bamboo, land, &grove->colliders, seed);
}

static void blow(Grove *grove, Vec2 mean_mps, int32_t steps) {
    wind_set_mean(&grove->wind, mean_mps);
    for (int32_t step = 0; step < steps; step++) {
        wind_step(&grove->wind, MIDDLE, mean_mps, SIM_DT_S);
        bamboo_step(&grove->bamboo, &grove->wind, MIDDLE, SIM_DT_S);
    }
}

static void take_wind_away(WindField *wind) {
    memset(wind->spline_u, 0, sizeof wind->spline_u);
    memset(wind->spline_v, 0, sizeof wind->spline_v);
}

/* one that hardly hangs, and near which nobody stands who could touch it */
static int32_t lonely_culm(const Bamboo *bamboo) {
    for (int32_t i = 0; i < bamboo->count; i++) {
        bool is_alone = bamboo->mobility[i] > 0;
        for (int32_t k = 0; k < bamboo->count && is_alone; k++) {
            const float dx = bamboo->culms[k].x_m - bamboo->culms[i].x_m;
            const float dy = bamboo->culms[k].y_m - bamboo->culms[i].y_m;
            const bool stands = k != i && bamboo->mobility[k] > 0;
            is_alone = !stands || dx * dx + dy * dy > 1.3f * 1.3f;
        }
        if (is_alone) {
            return i;
        }
    }
    return -1;
}

/* `from` and `to` stand upright half a metre apart in still air, and nobody else knows anybody */
static BambooRun leave_only_two(Grove *grove) {
    Bamboo *bamboo = &grove->bamboo;
    take_wind_away(&grove->wind);
    int32_t a = 0;
    while (a < bamboo->count - 1 && bamboo->near_first[a + 1] == bamboo->near_first[a]) {
        a++;
    }
    const int32_t pair = bamboo->near_first[a], b = bamboo->near[pair];
    for (int32_t i = 0; i < bamboo->count; i++) {
        bamboo->mobility[i] = i == a || i == b ? bamboo->mobility[a] : 0;
        bamboo->lean_x[i] = bamboo->lean_y[i] = bamboo->rest_x[i] = bamboo->rest_y[i] = 0;
    }
    for (int32_t i = 0; i <= bamboo->count; i++) {
        bamboo->near_first[i] = i <= a ? pair : pair + 1;
    }
    BambooCulm *one = &bamboo->culms[a], *other = &bamboo->culms[b];
    one->x_m = one->y_m = other->y_m = 32;
    other->x_m = 32.5f;
    one->height_m = other->height_m = 12;
    one->radius_m = other->radius_m = 0.045f;
    return (BambooRun){ a, b };
}

/* looked for along the whole height, not where the module says it is */
static float deepest_overlap_m(const Bamboo *bamboo) {
    float deepest_m = 0;
    for (int32_t a = 0; a < bamboo->count; a++) {
        for (int32_t k = bamboo->near_first[a]; k < bamboo->near_first[a + 1]; k++) {
            const int32_t b = bamboo->near[k];
            const BambooCulm *one = &bamboo->culms[a], *other = &bamboo->culms[b];
            for (float up_m = 0.5f; up_m < fminf(one->height_m, other->height_m); up_m += 0.1f) {
                const float arm_a = up_m * up_m * up_m / (3 * one->height_m * one->height_m);
                const float arm_b = up_m * up_m * up_m / (3 * other->height_m * other->height_m);
                const float dx =
                    other->x_m + arm_b * bamboo->lean_x[b] - one->x_m - arm_a * bamboo->lean_x[a];
                const float dy =
                    other->y_m + arm_b * bamboo->lean_y[b] - one->y_m - arm_a * bamboo->lean_y[a];
                const float touch_m = bamboo_radius_m(one, up_m) + bamboo_radius_m(other, up_m);
                deepest_m = fmaxf(deepest_m, touch_m - sqrtf(dx * dx + dy * dy));
            }
        }
    }
    return deepest_m;
}

static float speed_up_to(const Bamboo *bamboo) {
    float most = 0;
    for (int32_t i = 0; i < bamboo->count; i++) {
        most = fmaxf(most, hypotf(bamboo->rate_x[i], bamboo->rate_y[i]));
    }
    return most;
}
