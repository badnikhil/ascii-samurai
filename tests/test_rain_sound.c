/* rain_sound: rain on what lies around her, and what drips after it. */
#include "check.h"

#include "nature_fixture.h"
#include "rain_sound.h"

typedef struct {
    SoundStep last;
    int32_t strikes;
    float strike_hz; /* mean upper corner of their noise */
} RainHeard;

FIXTURE(Outdoors, outdoors_setup, outdoors_teardown)

static bool all_stone(Vec2 at_m, FootingKind *out_kind) {
    (void)at_m;
    *out_kind = FOOTING_STONE;
    return true;
}

static bool all_pond(Vec2 at_m, FootingKind *out_kind) {
    (void)at_m;
    *out_kind = FOOTING_WATER;
    return true;
}

static bool stone_in_the_east(Vec2 at_m, FootingKind *out_kind) {
    *out_kind = FOOTING_STONE;
    return at_m.x > OUTDOORS_MIDDLE_M;
}

static RainHeard listen(RainSound *rain, const Outdoors *o, PavedAt paved_at, int32_t steps) {
    Surroundings around = { 0 };
    RainHeard heard = { 0 };
    for (int32_t i = 0; i < steps; i++) {
        heard.last = (SoundStep){ 0 };
        surroundings_follow(&around, &o->sim, paved_at, (Vec2){ o->ears.at.x, o->ears.at.y });
        rain_sound_hear(rain, &o->sim, &around, &o->ears, &heard.last);
        for (int32_t k = 0; k < heard.last.strike_count; k++) {
            heard.strikes++;
            heard.strike_hz += heard.last.strikes[k].noise.high_hz;
        }
    }
    heard.strike_hz /= fmaxf((float)heard.strikes, 1);
    return heard;
}

static RainHeard rain_of(Outdoors *o, float mm_h, PavedAt paved_at) {
    RainSound rain;
    rain_sound_init(&rain, 5);
    o->sim.atmosphere.rain_rate_mm_h = mm_h;
    return listen(&rain, o, paved_at, SECONDS(30));
}

TEST_F(Outdoors, dry_air_is_silent) {
    const RainHeard heard = rain_of(fixture, 0, NULL);
    CHECK_INT(heard.strikes, 0);
    CHECK_NEAR(power_of(&heard.last.bed[SOUND_BED_RAIN_SOFT]), 0, 0.0);
}

/* the energy of rain by Brown and Foster: 0.77 at 1 mm/h, 0.45 at 10 of what is left out */
TEST_F(Outdoors, rain_is_louder_and_denser_the_harder_it_falls) {
    const RainHeard light = rain_of(fixture, 1, NULL), heavy = rain_of(fixture, 10, NULL);
    const SoundBed *few = &light.last.bed[SOUND_BED_RAIN_SOFT];
    const SoundBed *many = &heavy.last.bed[SOUND_BED_RAIN_SOFT];
    const float energy_1 = 1 - 0.72f * expf(-0.05f), energy_10 = 1 - 0.72f * expf(-0.5f);
    CHECK_REL(power_of(many) / power_of(few), powf(10 * energy_10 / energy_1, 0.45f), 0.01);
    CHECK(few->noise.grains_per_s < 1000); /* single knocks */
    CHECK(many->noise.grains_per_s > 10000);
    CHECK_NEAR(light.strikes, 48, 20); /* 1.6 a second */
    CHECK(heavy.strikes > 4 * light.strikes);
}

TEST_F(Outdoors, each_ground_has_its_own_rain) {
    const RainHeard grass = rain_of(fixture, 5, NULL), stone = rain_of(fixture, 5, all_stone),
                    pond = rain_of(fixture, 5, all_pond);
    CHECK_NEAR(power_of(&grass.last.bed[SOUND_BED_RAIN_HARD]), 0, 0.0);
    CHECK_NEAR(power_of(&stone.last.bed[SOUND_BED_RAIN_SOFT]), 0, 0.0);
    CHECK(stone.last.bed[SOUND_BED_RAIN_HARD].noise.high_hz >
          1.2f * grass.last.bed[SOUND_BED_RAIN_SOFT].noise.high_hz);
    CHECK(pond.last.bed[SOUND_BED_RAIN_HARD].noise.low_hz >
          1.2f * stone.last.bed[SOUND_BED_RAIN_HARD].noise.low_hz);
    CHECK(stone.strike_hz > 1.3f * grass.strike_hz);
}

TEST_F(Outdoors, roof_beside_her_is_heard_from_its_side) {
    const float before = power_of(&rain_of(fixture, 5, NULL).last.bed[SOUND_BED_RAIN_HARD]);
    const Shape house = shape_wall((Vec3){ 70, 64, 0 }, (Vec2){ 3, 3 }, 2.7f);
    colliders_add(&fixture->sim.colliders, &house, &SURFACE_HARD_SOIL);
    const SoundBed roof = rain_of(fixture, 5, NULL).last.bed[SOUND_BED_RAIN_HARD];
    CHECK_NEAR(before, 0, 0.0);
    CHECK(roof.pa.right > 1.4f * roof.pa.left);
    const SoundBed stone = rain_of(fixture, 5, stone_in_the_east).last.bed[SOUND_BED_RAIN_HARD];
    CHECK(stone.pa.right > 1.4f * stone.pa.left);
}

TEST_F(Outdoors, snow_makes_no_sound) {
    fixture->sim.atmosphere.temp_c = -2;
    const RainHeard heard = rain_of(fixture, 5, NULL);
    CHECK_INT(heard.strikes, 0);
    CHECK_NEAR(power_of(&heard.last.bed[SOUND_BED_RAIN_SOFT]), 0, 0.0);
}

TEST_F(Outdoors, it_drips_from_a_roof_after_the_rain_and_then_no_more) {
    const Shape house = shape_wall((Vec3){ 64, 70, 0 }, (Vec2){ 6, 4 }, 2.7f);
    colliders_add(&fixture->sim.colliders, &house, &SURFACE_HARD_SOIL);
    RainSound rain;
    rain_sound_init(&rain, 5);
    fixture->sim.atmosphere.rain_rate_mm_h = 5;
    listen(&rain, fixture, NULL, SECONDS(60));
    fixture->sim.atmosphere.rain_rate_mm_h = 0;
    const int32_t first = listen(&rain, fixture, NULL, SECONDS(60)).strikes;
    CHECK(first > 10);
    listen(&rain, fixture, NULL, SECONDS(240));
    CHECK(listen(&rain, fixture, NULL, SECONDS(60)).strikes < first / 5);
}

TEST_F(Outdoors, nothing_drips_in_an_open_meadow) {
    RainSound rain;
    rain_sound_init(&rain, 5);
    fixture->sim.atmosphere.rain_rate_mm_h = 5;
    listen(&rain, fixture, NULL, SECONDS(60));
    fixture->sim.atmosphere.rain_rate_mm_h = 0;
    CHECK_INT(listen(&rain, fixture, NULL, SECONDS(60)).strikes, 0);
}
