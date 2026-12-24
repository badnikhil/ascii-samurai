#include "check.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "clock.h"
#include "koi.h"

#define DT_S (1.0f / 60)
#define SEED 7
#define POND ((KoiPond){ { 20, 30 }, { 3.4f, 1.95f }, -0.05f, 0.7f })
#define WARM 20.0f
#define JUNE_DAY 172
#define TEN_H 10.0

typedef struct {
    Koi koi;
    Bodies bodies; /* only its impacts are read */
    SkyLight sky;
    KoiAround around;
} Water;

static bool water_setup(Water *fixture);
static void water_teardown(Water *fixture);
FIXTURE(Water, water_setup, water_teardown)

static void swim_for(Water *water, float seconds);
static void drop_stone(Water *water, Vec2 at_m);
static Vec2 nose(const KoiFish *fish);
static float mean_far_from(const Koi *koi, Vec2 at_m);
static float mean_under(const Koi *koi);
static float mean_speed_lps(const Koi *koi);

TEST(pond_gets_five_to_nine_of_40_to_70_cm) {
    int32_t fewest = KOI_MAX, most = 0;
    for (uint32_t seed = 0; seed < 200; seed++) {
        Koi koi;
        koi_init(&koi, seed);
        CHECK_INT(koi.count, 0); /* none without a pond */
        koi_live_in(&koi, POND);
        fewest = koi.count < fewest ? koi.count : fewest;
        most = koi.count > most ? koi.count : most;
        for (int32_t i = 0; i < koi.count; i++) {
            CHECK(koi.fish[i].length_m >= 0.4f && koi.fish[i].length_m <= 0.7f);
        }
    }
    CHECK_INT(fewest, 5);
    CHECK_INT(most, KOI_MAX);
}

/* also with stones falling and somebody running round the edge */
TEST_F(Water, no_nose_leaves_the_water_and_no_body_jumps) {
    Water *w = fixture;
    float farthest = 0, longest_way_m = 0;
    const int32_t steps = test_part(5 * 60 * 60);
    for (int32_t i = 0; i < steps; i++) {
        const float turn = 0.6f * (float)i * DT_S;
        w->around.has_her = i % 3600 > 1800;
        w->around.her_m = (Vec2){ 20 + 3.6f * cosf(turn), 30 + 2.2f * sinf(turn) };
        w->around.her_mps = (Vec2){ 3, 0 };
        w->bodies.impact_count = 0;
        if (i % 700 == 0) {
            drop_stone(w, (Vec2){ 20 + cosf(turn), 30 + sinf(turn) });
        }
        koi_step(&w->koi, &w->around, DT_S);
        for (int32_t k = 0; k < w->koi.count; k++) {
            const KoiFish *fish = &w->koi.fish[k];
            farthest = fmaxf(farthest, koi_shore(&w->koi.pond, nose(fish)));
            const Vec2 way = vec2_sub(fish->now.at_m, fish->prev.at_m);
            longest_way_m = fmaxf(longest_way_m, vec2_len(way));
            CHECK(fish->now.under_m > 0 && fish->now.under_m <= POND.deep_m);
        }
    }
    printf("    nose at %.2f of the shore, %.3f m a step at most\n", (double)farthest,
           (double)longest_way_m);
    CHECK(farthest < 0.96f);
    CHECK(longest_way_m < 0.12f);
}

/* an hour of their day: they go about, beat and glide, and use the whole pond */
TEST_F(Water, they_cruise_with_beats_and_glides) {
    Water *w = fixture;
    float beats = 0, all = 0, east = -99, west = 99;
    const int32_t steps = test_part(3 * 60 * 60);
    for (int32_t i = 0; i < steps; i++) {
        koi_step(&w->koi, &w->around, DT_S);
        beats += w->koi.fish[0].now.beat_share > 0.5f;
        all += 1;
        east = fmaxf(east, w->koi.fish[0].now.at_m.x);
        west = fminf(west, w->koi.fish[0].now.at_m.x);
    }
    printf("    beats %.2f of the time, %.2f lengths a second, over %.1f m\n",
           (double)(beats / all), (double)mean_speed_lps(&w->koi), (double)(east - west));
    CHECK(beats / all > 0.2f && beats / all < 0.8f);
    CHECK(mean_speed_lps(&w->koi) > 0.2f && mean_speed_lps(&w->koi) < 1.2f);
    CHECK(east - west > 2.0f);
}

TEST_F(Water, stone_sends_the_near_ones_away_and_down_and_leaves_a_ring) {
    Water *w = fixture;
    swim_for(w, 20);
    const Vec2 at = vec2_add(w->koi.fish[0].now.at_m, (Vec2){ 0.2f, 0.1f });
    float before_m[KOI_MAX];
    for (int32_t i = 0; i < w->koi.count; i++) {
        before_m[i] = vec2_len(vec2_sub(w->koi.fish[i].now.at_m, at));
    }
    const uint32_t rung = w->koi.rung;
    drop_stone(w, at);
    koi_step(&w->koi, &w->around, DT_S);
    w->bodies.impact_count = 0;
    CHECK_INT(w->koi.rung, rung + 1);
    CHECK_NEAR(w->koi.rings[rung % KOI_RINGS].at_m.x, at.x, 0);
    float quickest_lps = 0;
    for (int32_t i = 0; i < 40; i++) {
        koi_step(&w->koi, &w->around, DT_S);
        const KoiFish *first = &w->koi.fish[0];
        quickest_lps = fmaxf(quickest_lps, first->speed_mps / first->length_m);
    }
    CHECK(quickest_lps > 2.5f);
    CHECK(vec2_len(vec2_sub(w->koi.fish[0].now.at_m, at)) > before_m[0] + 0.5f);
    swim_for(w, 4);
    CHECK(w->koi.fish[0].now.under_m > 0.3f);
    CHECK(mean_speed_lps(&w->koi) < 1.5f); /* the fright is over */
}

TEST_F(Water, stone_on_the_grass_is_nothing_to_them) {
    Water *w = fixture;
    drop_stone(w, (Vec2){ 24, 30 });
    koi_step(&w->koi, &w->around, DT_S);
    CHECK_INT(w->koi.rung, 0);
    CHECK_NEAR(w->koi.fish[0].fright_s, 0, 0);
}

TEST(pond_covers_what_lies_in_it_and_nothing_else) {
    const KoiPond pond = POND, none = { 0 };
    CHECK(koi_covers(&pond, (Vec3){ 20, 30, 0.05f }));
    CHECK(!koi_covers(&pond, (Vec3){ 20, 30, 1 })); /* still in the air */
    CHECK(!koi_covers(&pond, (Vec3){ 25, 30, 0.05f }));
    CHECK(!koi_covers(&none, (Vec3){ 0, 0, 0 }));
}

TEST_F(Water, they_gather_at_the_surface_where_she_stands_and_flee_when_she_runs) {
    Water *w = fixture;
    swim_for(w, 60);
    w->around.has_her = true;
    w->around.her_m = (Vec2){ 20, 27.6f }; /* half a metre from the edge */
    const float before_m = mean_far_from(&w->koi, w->around.her_m);
    swim_for(w, 40);
    const float after_m = mean_far_from(&w->koi, w->around.her_m);
    printf("    from her %.2f m, then %.2f m, %.2f m deep\n", (double)before_m,
           (double)after_m, (double)mean_under(&w->koi));
    CHECK(after_m < 1.5f);
    CHECK(mean_under(&w->koi) < 0.15f);
    CHECK(w->koi.rung > 0); /* a mouth at the surface */
    w->around.her_mps = (Vec2){ 4, 0 };
    swim_for(w, 1);
    CHECK(mean_far_from(&w->koi, w->around.her_m) > after_m + 0.5f);
    CHECK(w->koi.fish[0].shy_s > 0);
}

TEST_F(Water, rain_sends_them_a_little_deeper) {
    Water *w = fixture;
    swim_for(w, 30);
    const float dry = mean_under(&w->koi);
    w->around.rain_mm_h = 5;
    swim_for(w, 30);
    CHECK(mean_under(&w->koi) > dry + 0.05f);
    CHECK(mean_under(&w->koi) < dry + 0.2f);
}

/* one who walks past at her pace neither draws them nor frightens them */
TEST_F(Water, walking_past_leaves_them_as_they_are) {
    Water *w = fixture;
    w->around.has_her = true;
    w->around.her_m = (Vec2){ 20, 27.6f };
    w->around.her_mps = (Vec2){ 1.35f, 0 };
    swim_for(w, 5);
    CHECK_NEAR(w->koi.watched_s, 0, 0);
    for (int32_t i = 0; i < w->koi.count; i++) {
        CHECK_NEAR(w->koi.fish[i].shy_s, 0, 0);
    }
}

TEST_F(Water, cold_and_night_send_them_to_the_ground_and_still_them) {
    Water *w = fixture;
    swim_for(w, 60);
    const float warm_lps = mean_speed_lps(&w->koi), warm_under = mean_under(&w->koi);
    w->around.water_c = 3;
    swim_for(w, 60);
    CHECK(mean_speed_lps(&w->koi) < 0.2f * warm_lps);
    CHECK(mean_under(&w->koi) > 1.4f * warm_under);
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, JUNE_DAY, 1 * 3600);
    const SkyLight night = sky_light_at(&clock);
    CHECK(koi_liveliness(WARM, &night) < 0.15f);
    CHECK_NEAR(koi_liveliness(WARM, &w->sky), 1, 0);
    CHECK_NEAR(koi_liveliness(3, &w->sky), 0, 0);
}

/* the picture between two steps turns the short way, also from pi to -pi */
TEST(pose_between_two_steps_turns_the_short_way) {
    const KoiFish fish = { .prev = { .heading_rad = 3.1f }, .now = { .heading_rad = -3.1f } };
    CHECK_NEAR(cosf(koi_pose_at(&fish, 0.5f).heading_rad), -1, 1e-4);
}

TEST_F(Water, same_seed_swims_the_same_and_another_does_not) {
    Water *w = fixture;
    static Water again;
    REQUIRE(water_setup(&again));
    swim_for(w, 10);
    swim_for(&again, 10);
    CHECK_INT(koi_hash(&again.koi), koi_hash(&w->koi));
    CHECK_GOLDEN("ten_seconds", koi_hash(&w->koi));
    koi_init(&again.koi, SEED + 1);
    koi_live_in(&again.koi, POND);
    CHECK(koi_hash(&again.koi) != koi_hash(&w->koi));
}

static bool water_setup(Water *fixture) {
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, JUNE_DAY, TEN_H * 3600);
    koi_init(&fixture->koi, SEED);
    koi_live_in(&fixture->koi, POND);
    fixture->sky = sky_light_at(&clock);
    fixture->around = (KoiAround){ .sky = &fixture->sky, .bodies = &fixture->bodies,
                                   .water_c = WARM };
    return true;
}

static void water_teardown(Water *fixture) {
    (void)fixture;
}

static void swim_for(Water *water, float seconds) {
    for (int32_t i = 0; i < (int32_t)lroundf(seconds / DT_S); i++) {
        koi_step(&water->koi, &water->around, DT_S);
    }
}

static void drop_stone(Water *water, Vec2 at_m) {
    water->bodies.impacts[0].pos = (Vec3){ at_m.x, at_m.y, 0 };
    water->bodies.impact_count = 1;
}

static Vec2 nose(const KoiFish *fish) {
    const Vec2 ahead = vec2_rot((Vec2){ 1, 0 }, fish->now.heading_rad);
    return vec2_add(fish->now.at_m, vec2_scale(ahead, fish->length_m / 2));
}

static float mean_far_from(const Koi *koi, Vec2 at_m) {
    float sum = 0;
    for (int32_t i = 0; i < koi->count; i++) {
        sum += vec2_len(vec2_sub(koi->fish[i].now.at_m, at_m));
    }
    return sum / (float)koi->count;
}

static float mean_under(const Koi *koi) {
    float sum = 0;
    for (int32_t i = 0; i < koi->count; i++) {
        sum += koi->fish[i].now.under_m;
    }
    return sum / (float)koi->count;
}

static float mean_speed_lps(const Koi *koi) {
    float sum = 0;
    for (int32_t i = 0; i < koi->count; i++) {
        sum += koi->fish[i].speed_mps / koi->fish[i].length_m;
    }
    return sum / (float)koi->count;
}
