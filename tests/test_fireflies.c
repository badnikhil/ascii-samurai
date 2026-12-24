#include "check.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fireflies.h"
#include "scene.h"

#define SEED 7
#define JUNE_DAY 164 /* near the new moon */
#define QUARTER_TO_NINE_S (20.75 * 3600)
#define WARM_C 21.0f
#define DAMP_DEW_C 17.0f
#define DRY_DEW_C -2.0f
#define HERE ((Vec2){ 42, 71 }) /* in the tall grass of the scene */
#define GROUP_M 6.0f

typedef struct { /* the ground, the grass and the wind of the scene; the evening is the test's own
                  */
    Scene scene;
    Fireflies flies;
    SimClock clock;
    SkyLight sky;
    Atmosphere air;
    KoiPond no_pond;
    FirefliesAround around;
} Evening;

static bool evening_setup(Evening *fixture);
static void evening_teardown(Evening *fixture);
FIXTURE(Evening, evening_setup, evening_teardown)

static void set_time(Evening *evening, int32_t day, double hour);
static void live_for(Evening *evening, float seconds);
static float share_at(Evening *evening, int32_t day, double hour);
static float order_near(const Fireflies *flies, Vec2 at_m);
static int32_t flying(const Fireflies *flies);

TEST_F(Evening, they_come_in_june_after_dusk_and_at_no_other_time) {
    const float best = share_at(fixture, JUNE_DAY, 20.75);
    printf("    share at 20:45 %.2f, at 23:45 %.2f, on 1 June %.2f\n", (double)best,
           (double)share_at(fixture, JUNE_DAY, 23.75), (double)share_at(fixture, 152, 20.75));
    CHECK(best > 0.9f);
    CHECK_NEAR(share_at(fixture, JUNE_DAY, 12), 0, 0);
    CHECK_NEAR(share_at(fixture, JUNE_DAY, 18.5), 0, 0);
    CHECK(share_at(fixture, JUNE_DAY, 23.75) < 0.4f * best);
    CHECK_NEAR(share_at(fixture, JUNE_DAY, 3.5), 0, 0);
    CHECK_NEAR(share_at(fixture, 120, 20.75), 0, 0);
    CHECK_NEAR(share_at(fixture, 200, 20.75), 0, 0);
    CHECK_NEAR(share_at(fixture, 20, 20.75), 0, 0);
}

TEST_F(Evening, cold_rain_dry_air_and_a_full_moon_keep_them_in) {
    const float best = share_at(fixture, JUNE_DAY, 20.75);
    fixture->air.temp_c = 12;
    CHECK_NEAR(share_at(fixture, JUNE_DAY, 20.75), 0, 0);
    fixture->air.temp_c = WARM_C;
    fixture->air.rain_rate_mm_h = 0.05f;
    CHECK_NEAR(share_at(fixture, JUNE_DAY, 20.75), 0, 0);
    fixture->air.rain_rate_mm_h = 0;
    CHECK_NEAR(fireflies_calm((Vec2){ 0, 0 }), 1, 0);
    CHECK_NEAR(fireflies_calm((Vec2){ 9, 0 }), 0, 0);
    fixture->air.dew_point_c = DRY_DEW_C;
    CHECK(share_at(fixture, JUNE_DAY, 20.75) < 0.6f * best);
    fixture->air.dew_point_c = DAMP_DEW_C;
    fixture->sky.moon_lux = 0.3f;
    fixture->sky.moon_dir = (Vec3){ 0, 0, 1 };
    CHECK(fireflies_share(&fixture->clock, &fixture->sky, &fixture->air) < 0.6f * best);
}

/* one that sees no other: every two seconds, and slower when it is cool */
TEST_F(Evening, one_alone_flashes_every_two_seconds) {
    Fireflies *flies = &fixture->flies;
    live_for(fixture, 1);
    int32_t one = 0;
    while (flies->fly[one].is_female || flies->fly[one].out <= 0) {
        one++;
    }
    for (int32_t i = 0; i < FIREFLIES_MAX; i++) {
        flies->fly[i].luck = i == one ? 0 : 2; /* no other comes out */
        flies->fly[i].out = i == one ? 1 : 0;
    }
    const float temp_c[] = { WARM_C, 15 };
    float period_s[2];
    for (int32_t run = 0; run < 2; run++) {
        fixture->air.temp_c = temp_c[run];
        live_for(fixture, 5);
        int32_t flashes = 0;
        float last = 0;
        for (int32_t i = 0; i < 40 * SIM_HZ; i++) {
            fireflies_step(flies, &fixture->around, SIM_DT_S);
            flashes += flies->fly[one].phase < last;
            last = flies->fly[one].phase;
        }
        period_s[run] = 40.0f / (float)flashes;
        CHECK_INT(flies->out_count, 1);
    }
    printf("    %.2f s at 21 C, %.2f s at 15 C\n", (double)period_s[0], (double)period_s[1]);
    CHECK_NEAR(period_s[0], 2.0, 0.11);
    CHECK(period_s[1] > 1.08f * period_s[0]);
}

/* random at the start; after some minutes those that see each other flash as one */
TEST_F(Evening, a_group_falls_into_step) {
    live_for(fixture, 2);
    const float first = order_near(&fixture->flies, HERE);
    float after = first;
    int32_t minutes = 0;
    for (; minutes < 5 && after < 0.9f; minutes++) {
        live_for(fixture, 60);
        after = 0;
        for (int32_t i = 0; i < SIM_HZ; i++) {
            live_for(fixture, SIM_DT_S);
            after += order_near(&fixture->flies, HERE) / SIM_HZ;
        }
    }
    printf("    %d out, order %.2f, after %d min %.2f, of all %.2f\n", fixture->flies.out_count,
           (double)first, minutes, (double)after, (double)fireflies_order(&fixture->flies));
    CHECK(first < 0.5f);
    CHECK(after > 0.8f);
}

TEST_F(Evening, wind_carries_them_and_a_strong_one_sets_them_down) {
    live_for(fixture, 60);
    const int32_t in_still_air = flying(&fixture->flies);
    CHECK(in_still_air > 30);
    wind_set_mean(&fixture->scene.sim.wind, (Vec2){ 9, 0 });
    for (int32_t i = 0; i < 60 * SIM_HZ; i++) {
        wind_step(&fixture->scene.sim.wind, HERE, (Vec2){ 9, 0 }, SIM_DT_S);
        fireflies_step(&fixture->flies, &fixture->around, SIM_DT_S);
    }
    printf("    %d fly, in a strong wind %d\n", in_still_air, flying(&fixture->flies));
    CHECK(flying(&fixture->flies) < in_still_air / 5);
}

/* all that fly at the start of a breeze are a little to the east after it */
TEST_F(Evening, a_breeze_carries_them) {
    float east_m[2];
    for (int32_t run = 0; run < 2; run++) {
        const Vec2 mean = { run == 0 ? 0 : 2.5f, 0 };
        wind_set_mean(&fixture->scene.sim.wind, mean);
        fireflies_init(&fixture->flies, SEED);
        float sum = 0, count = 0;
        for (int32_t i = 0; i < 40 * SIM_HZ; i++) {
            wind_step(&fixture->scene.sim.wind, HERE, mean, SIM_DT_S);
            fireflies_step(&fixture->flies, &fixture->around, SIM_DT_S);
        }
        for (int32_t i = 0; i < FIREFLIES_MAX; i++) {
            const Firefly *fly = &fixture->flies.fly[i];
            sum += fly->flies ? fly->now.x - fly->home_m.x : 0;
            count += fly->flies;
        }
        east_m[run] = sum / fmaxf(count, 1);
    }
    printf("    %.2f m east of home in still air, %.2f in a breeze\n", (double)east_m[0],
           (double)east_m[1]);
    CHECK(east_m[1] > east_m[0] + 0.3f);
}

/* never quicker than they fly, down to the grass and not to water; the light fades, too */
TEST_F(Evening, they_land_and_go_dark_softly) {
    static bool flew[FIREFLIES_MAX];
    float quickest_mps = 0, darkens = 0;
    int32_t landings = 0;
    const int32_t steps = 30 * SIM_HZ; /* the first ones land after some seconds */
    for (int32_t step = 0; step < steps; step++) {
        fixture->around.has_her = step % 600 > 500; /* she runs through now and then */
        fixture->around.her_mps = (Vec2){ 4, 0 };
        live_for(fixture, SIM_DT_S);
        for (int32_t i = 0; i < FIREFLIES_MAX && step > 0; i++) {
            const Firefly *fly = &fixture->flies.fly[i];
            const bool lands = flew[i] && !fly->flies && fly->out > 0;
            landings += lands;
            flew[i] = fly->flies;
            quickest_mps = fmaxf(quickest_mps, lands ? (fly->prev.z - fly->now.z) / SIM_DT_S : 0);
            darkens = fmaxf(darkens, fly->out > 0 ? fly->prev_glow - fly->glow : 0);
        }
    }
    printf("    %d landings, at %.2f m/s at most; darker by %.2f a step\n", landings,
           (double)quickest_mps, (double)darkens);
    CHECK(landings > 10);
    CHECK(quickest_mps < 0.45f);
    CHECK(darkens < 0.15f);
}

TEST_F(Evening, they_stay_near_home_and_over_the_ground) {
    float highest = 0, farthest = 0;
    const int32_t seconds = test_part(120);
    for (int32_t s = 0; s < seconds; s++) {
        live_for(fixture, 1);
        for (int32_t i = 0; i < FIREFLIES_MAX; i++) {
            const Firefly *fly = &fixture->flies.fly[i];
            if (fly->out <= 0) {
                continue;
            }
            const Vec2 at = { fly->now.x, fly->now.y };
            const float up = fly->now.z - terrain_height(&fixture->scene.sim.terrain, at.x, at.y);
            CHECK(up > 0);
            highest = fmaxf(highest, up);
            farthest = fmaxf(farthest, vec2_len(vec2_sub(at, fly->home_m)));
        }
    }
    printf("    up to %.1f m high, %.1f m from home\n", (double)highest, (double)farthest);
    CHECK(highest > 1 && highest < 3.5f);
    CHECK(farthest < 9);
}

TEST_F(Evening, running_through_scatters_them_in_the_dark) {
    live_for(fixture, 60);
    fixture->around.has_her = true;
    Firefly *fly = &fixture->flies.fly[0];
    while (fly->out <= 0 || !fly->flies) {
        fly++;
    }
    fixture->around.centre_m = (Vec2){ fly->now.x - 0.5f, fly->now.y };
    fixture->around.her_mps = (Vec2){ 1.35f, 0 };
    live_for(fixture, SIM_DT_S);
    CHECK_NEAR(fly->startled_s, 0, 0); /* she walks by */
    fixture->around.her_mps = (Vec2){ 4, 0 };
    live_for(fixture, SIM_DT_S);
    CHECK(fly->startled_s > 1);
    live_for(fixture, 1);
    const Vec2 at = { fly->now.x, fly->now.y };
    CHECK(vec2_len(vec2_sub(at, fixture->around.centre_m)) > 1.2f);
    CHECK(fly->glow < 0.2f);
}

/* she walks a whole square on: the ones left behind are ahead of her, at homes the seed fixes */
TEST_F(Evening, homes_are_the_same_when_she_comes_back) {
    live_for(fixture, SIM_DT_S);
    const Vec2 first = fixture->flies.fly[5].home_m;
    fixture->around.centre_m.x += 30;
    live_for(fixture, SIM_DT_S);
    for (int32_t i = 0; i < FIREFLIES_MAX; i++) {
        const Vec2 off = vec2_sub(fixture->flies.fly[i].home_m, fixture->around.centre_m);
        CHECK(fabsf(off.x) <= FIREFLIES_BOX_M / 2 + 0.01f);
        CHECK(fabsf(off.y) <= FIREFLIES_BOX_M / 2 + 0.01f);
    }
    fixture->around.centre_m.x -= 30;
    live_for(fixture, SIM_DT_S);
    CHECK_NEAR(fixture->flies.fly[5].home_m.x, first.x, 0);
}

TEST_F(Evening, same_seed_lives_the_same_and_by_day_nothing_moves) {
    static Fireflies again;
    fireflies_init(&again, SEED);
    for (int32_t i = 0; i < 10 * SIM_HZ; i++) {
        fireflies_step(&again, &fixture->around, SIM_DT_S);
    }
    live_for(fixture, 10);
    CHECK_INT(fireflies_hash(&again), fireflies_hash(&fixture->flies));
    CHECK_GOLDEN("ten_seconds", fireflies_hash(&again));
    fireflies_init(&again, SEED);
    const uint32_t asleep = fireflies_hash(&again);
    set_time(fixture, JUNE_DAY, 12);
    fireflies_step(&again, &fixture->around, SIM_DT_S);
    CHECK_INT(fireflies_hash(&again), asleep); /* not even a random number is drawn */
    CHECK_INT(again.out_count, 0);
}

static bool evening_setup(Evening *fixture) {
    const SceneConfig config = { .def = scene_find("fireflies"),
                                 .sim = { .seed = SEED },
                                 .cells_per_metre = 16 };
    if (!config.def || !scene_init(&fixture->scene, &config)) {
        return false;
    }
    const Sim *sim = &fixture->scene.sim;
    fireflies_init(&fixture->flies, SEED);
    set_time(fixture, JUNE_DAY, QUARTER_TO_NINE_S / 3600);
    fixture->air = sim->atmosphere;
    fixture->air.temp_c = WARM_C;
    fixture->air.dew_point_c = DAMP_DEW_C;
    fixture->air.rain_rate_mm_h = 0;
    fixture->around = (FirefliesAround){ .centre_m = HERE,
                                         .clock = &fixture->clock,
                                         .sky = &fixture->sky,
                                         .air = &fixture->air,
                                         .wind = &sim->wind,
                                         .land = sim_land(sim),
                                         .grass = &sim->grass,
                                         .pond = &fixture->no_pond };
    wind_step(&fixture->scene.sim.wind, HERE, sim->wind.mean_mps, SIM_DT_S); /* that of the scene */
    return true;
}

static void evening_teardown(Evening *fixture) {
    scene_shutdown(&fixture->scene);
}

static void set_time(Evening *evening, int32_t day, double hour) {
    clock_init(&evening->clock);
    clock_set_calendar(&evening->clock, day, hour * 3600);
    evening->sky = sky_light_at(&evening->clock);
}

static void live_for(Evening *evening, float seconds) {
    for (int32_t i = 0; i < (int32_t)lroundf(seconds * SIM_HZ); i++) {
        fireflies_step(&evening->flies, &evening->around, SIM_DT_S);
    }
}

static float share_at(Evening *evening, int32_t day, double hour) {
    set_time(evening, day, hour);
    return fireflies_share(&evening->clock, &evening->sky, &evening->air);
}

static float order_near(const Fireflies *flies, Vec2 at_m) {
    Vec2 sum = { 0, 0 };
    float count = 0;
    for (int32_t i = 0; i < FIREFLIES_MAX; i++) {
        const Firefly *fly = &flies->fly[i];
        const Vec2 off = vec2_sub((Vec2){ fly->now.x, fly->now.y }, at_m);
        if (fly->out > 0 && !fly->is_female && vec2_len(off) < GROUP_M) {
            const float turn = 2 * PI_F * fly->phase;
            sum = vec2_add(sum, (Vec2){ cosf(turn), sinf(turn) });
            count += 1;
        }
    }
    return count > 0 ? vec2_len(sum) / count : 0;
}

static int32_t flying(const Fireflies *flies) {
    int32_t count = 0;
    for (int32_t i = 0; i < FIREFLIES_MAX; i++) {
        count += flies->fly[i].out > 0 && flies->fly[i].flies;
    }
    return count;
}
