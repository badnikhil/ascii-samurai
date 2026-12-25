/* sword_sounds: what her katana sounds like, played through the sim and with a sword put in place
 * by hand. */
#include "check.h"

#include <math.h>
#include <string.h>

#include "hearing.h"
#include "sword_sounds.h"

#define POSTS 65
#define START_M 30.0f
#define RING_HZ 1366.0f /* one of the blade's own tones */
#define STONE_M 0.2f
#define SLIDE_GRAINS_PER_S 20000.0f

static const Ears EARS = { { START_M, START_M, 1.5f }, { 1, 0 } };

typedef struct {
    Sim sim; /* level bare ground, she faces east */
    SwordSounds sounds;
    SoundStep heard; /* in the last step */
} Fencer;

typedef struct {
    float tone_pa, tone_hz, noise_pa, high_hz; /* of the loudest */
    int32_t count;
} Loudest;

static bool fencer_setup(Fencer *fixture);
static void fencer_teardown(Fencer *fixture);
static void step(Fencer *f, Action pressed);
static void step_with(Fencer *f, const Input *in);
static Loudest play(Fencer *f, Action pressed, int32_t steps);
static bool strike_with(Fencer *f, float half_m, const SurfaceProps *surface);
static float ring_pa(const SoundStep *heard, float *out_fade_s);
static bool has_tone(const SoundStep *heard, float hz);
static Loudest loudest(const SoundStep *heard);
static Loudest swung(Fencer *f, float tip_mps, bool flat);

FIXTURE(Fencer, fencer_setup, fencer_teardown)

TEST_F(Fencer, sheathed_sword_is_silent) {
    CHECK_INT(play(fixture, ACT_COUNT, SIM_HZ).count, 0);
    fixture->sim.sword.sweep.tip_mps = 20; /* however fast she goes */
    sword_sounds_hear(&fixture->sounds, &fixture->sim, &EARS, &fixture->heard);
    CHECK_INT(fixture->heard.strike_count, 0);
}

TEST_F(Fencer, cut_is_heard_and_a_guard_is_not) {
    const Loudest cut = play(fixture, ACT_ATTACK, SIM_HZ);
    CHECK(cut.noise_pa > 0.02f); /* 60 dB */
    play(fixture, ACT_COUNT, SIM_HZ);
    CHECK_INT(play(fixture, ACT_COUNT, SIM_HZ).count, 0);
}

/* three times as fast: the tone three times as high, the pressure 27 times */
TEST_F(Fencer, faster_blade_whistles_higher_and_louder) {
    const Loudest slow = swung(fixture, 8, false), fast = swung(fixture, 24, false);
    CHECK_REL(fast.tone_hz / slow.tone_hz, 3, 1e-3);
    CHECK_REL(fast.noise_pa / slow.noise_pa, 27, 0.25);              /* 10 % each way */
    CHECK_REL(fast.tone_hz, 0.2f * 24 / 0.007f, 1e-3);               /* 686 Hz */
    CHECK_REL(fixture->heard.strikes[0].gain.left, 1 / 0.41f, 1e-3); /* it is the tip */
    CHECK_INT(swung(fixture, 5, false).count, 0);
}

TEST_F(Fencer, flat_of_the_blade_drones_low) {
    const Loudest edge = swung(fixture, 20, false), flat = swung(fixture, 20, true);
    CHECK_REL(edge.tone_hz / flat.tone_hz, 30.0f / 7, 0.01);
    CHECK(flat.noise_pa > 1.5f * edge.noise_pa);
}

/* drawing slides fast, putting away slides slowly and ends in one click of the guard */
TEST_F(Fencer, guard_clicks_once_as_the_blade_is_home) {
    play(fixture, ACT_ATTACK, 2 * SIM_HZ);
    int32_t clicks = 0, slides = 0;
    float slide_pa = 0, click_pa = 0;
    for (int32_t i = 0; i < 3 * SIM_HZ; i++) {
        const float was_m = fixture->sounds.out_m;
        step(fixture, i == 0 ? ACT_SHEATHE : ACT_COUNT);
        bool click = false;
        for (int32_t k = 0; k < fixture->heard.strike_count; k++) {
            const SoundStrike *strike = &fixture->heard.strikes[k];
            click = click || strike->tone_hz > 1900;
            if (strike->noise.grains_per_s == SLIDE_GRAINS_PER_S) {
                slide_pa = fmaxf(slide_pa, strike->noise_pa);
                CHECK(strike->tone_pa == 0); /* steel along wood hisses, it does not ring */
            } else if (strike->tone_hz > 1900) {
                click_pa = strike->noise_pa + strike->tone_pa;
            }
        }
        slides += fixture->sounds.out_m < was_m && fixture->heard.strike_count > 0;
        CHECK(!click || fixture->sounds.out_m < 0.01f);
        CHECK(!click || has_tone(&fixture->heard, 430)); /* the knock */
        clicks += click;
    }
    CHECK_INT(clicks, 1);
    CHECK(slides > SIM_HZ / 4);
    CHECK(slide_pa > 0 && click_pa > slide_pa);
}

/* the blade works in its sheath then */
TEST_F(Fencer, guard_clicks_once_on_the_run_too) {
    static const Vec2 WAYS[4] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
    const int32_t rounds = 20, round_steps = 5 * SIM_HZ + 7;
    int32_t clicks = 0;
    for (int32_t i = 0; i < rounds * round_steps; i++) {
        Input in = input_neutral();
        in.move = WAYS[i / SIM_HZ % 4];
        in.held[ACT_RUN] = true;
        in.pressed[ACT_ATTACK] = i % round_steps == 0;
        in.pressed[ACT_SHEATHE] = i % round_steps == 2 * SIM_HZ;
        step_with(fixture, &in);
        clicks += has_tone(&fixture->heard, 2300);
    }
    CHECK_INT(clicks, rounds);
}

TEST_F(Fencer, drawing_slides) {
    int32_t slides = 0;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture, i == 0 ? ACT_ATTACK : ACT_COUNT);
        for (int32_t k = 0; k < fixture->heard.strike_count; k++) {
            slides += fixture->heard.strikes[k].noise.grains_per_s == SLIDE_GRAINS_PER_S;
        }
    }
    CHECK(slides >= 2);
}

TEST_F(Fencer, being_put_elsewhere_with_the_sword_drawn_is_silent) {
    play(fixture, ACT_ATTACK, SIM_HZ);
    CHECK(fixture->sounds.out_m == BLADE_M);
    sim_place_hero(&fixture->sim, (Vec2){ START_M + 5, START_M });
    CHECK_INT(play(fixture, ACT_COUNT, SIM_HZ).count, 0);
}

TEST_F(Fencer, soft_thing_thuds_and_a_loose_stone_rings) {
    REQUIRE(strike_with(fixture, STONE_M, &SURFACE_HARD_SOIL));
    CHECK(has_tone(&fixture->heard, 120));
    CHECK_NEAR(ring_pa(&fixture->heard, NULL), 0, 0.0);
    fixture->sim.sword.last_strike.collider = COLLIDER_NONE;
    fixture->heard = (SoundStep){ 0 };
    sword_sounds_hear(&fixture->sounds, &fixture->sim, &EARS, &fixture->heard);
    CHECK(has_tone(&fixture->heard, 1800));
    CHECK(ring_pa(&fixture->heard, NULL) > 0);
}

TEST_F(Fencer, stone_makes_the_blade_ring_and_wood_does_not) {
    float stone_s = 0, wood_s = 0;
    REQUIRE(strike_with(fixture, STONE_M, &SURFACE_STONE));
    CHECK(ring_pa(&fixture->heard, &stone_s) > 0.01f); /* 54 dB */
    fencer_teardown(fixture);
    REQUIRE(fencer_setup(fixture));
    REQUIRE(strike_with(fixture, 0.08f, &SURFACE_WOOD));
    CHECK(ring_pa(&fixture->heard, &wood_s) > 0);
    CHECK(stone_s > 5 * wood_s);
}

TEST_F(Fencer, thick_post_knocks_lower_than_a_thin_one) {
    float hz[2];
    for (int32_t i = 0; i < 2; i++) {
        fencer_teardown(fixture);
        REQUIRE(fencer_setup(fixture));
        REQUIRE(strike_with(fixture, i == 0 ? 0.06f : 0.15f, &SURFACE_WOOD));
        hz[i] = fixture->heard.strikes[0].tone_hz;
        CHECK(fixture->heard.strikes[0].noise_pa < 0.2f); /* 70 dB, and up to 5 more */
    }
    CHECK_REL(hz[0] / hz[1], 2.5f, 0.25); /* 12 % each way */
}

TEST_F(Fencer, harder_blow_is_louder) {
    REQUIRE(strike_with(fixture, STONE_M, &SURFACE_STONE));
    const float hard = ring_pa(&fixture->heard, NULL);
    fixture->sim.sword.last_strike.energy_j /= 100;
    fixture->heard = (SoundStep){ 0 };
    sword_sounds_hear(&fixture->sounds, &fixture->sim, &EARS, &fixture->heard);
    /* a tenth of the momentum, in 6 parts of 10 of the dB: a quarter */
    CHECK_REL(hard / ring_pa(&fixture->heard, NULL), 3.98f, 0.55);
}

TEST_F(Fencer, blade_creaks_as_she_pulls_it_out_of_wood) {
    REQUIRE(strike_with(fixture, 0.08f, &SURFACE_WOOD));
    int32_t creaks = 0;
    while (fixture->sim.sword.stuck_s > 0) {
        step(fixture, ACT_COUNT);
        creaks += loudest(&fixture->heard).noise_pa > 0 && fixture->sim.sword.stuck_s > 0;
    }
    CHECK(creaks >= 4 && creaks <= 10); /* of 24 steps, the last ones */
}

TEST_F(Fencer, more_stems_are_a_louder_cut) {
    SoundStep few = { 0 }, many = { 0 }, none = { 0 };
    const Vec3 at = { START_M + 1, START_M, 0.3f };
    sword_sounds_mow(&fixture->sounds, at, 0, &EARS, &none);
    sword_sounds_mow(&fixture->sounds, at, 10, &EARS, &few);
    sword_sounds_mow(&fixture->sounds, at, 300, &EARS, &many);
    CHECK_INT(none.strike_count, 0);
    CHECK(loudest(&many).noise_pa > 3 * loudest(&few).noise_pa);
    CHECK(loudest(&few).noise_pa > 0);
}

TEST_F(Fencer, clothes_rustle_when_she_whirls_round) {
    Skeleton *body = &fixture->sim.gait.body;
    int32_t rustles[2] = { 0, 0 };
    for (int32_t fast = 0; fast < 2; fast++) {
        for (int32_t i = 0; i < SIM_HZ; i++) {
            const float at_rad = (fast ? 9.0f : 3.0f) * (float)i / SIM_HZ;
            body->chest.fwd = (Vec3){ cosf(at_rad), sinf(at_rad), 0 };
            fixture->heard = (SoundStep){ 0 };
            sword_sounds_hear(&fixture->sounds, &fixture->sim, &EARS, &fixture->heard);
            rustles[fast] += i > 0 && fixture->heard.strike_count > 0;
        }
    }
    CHECK_INT(rustles[0], 0);
    CHECK_NEAR(rustles[1], SIM_HZ / 3, 1);
}

static bool fencer_setup(Fencer *fixture) {
    Sim *sim = &fixture->sim;
    if (!sim_init_with_terrain(sim, &(SimConfig){ .seed = 7 }, POSTS, POSTS)) {
        return false;
    }
    sim_set_hero(sim, world_add_entity(&sim->world, (Vec3){ 0 }, HERO_RADIUS_M, HERO_HEIGHT_M));
    sim_place_hero(sim, (Vec2){ START_M, START_M });
    sword_sounds_init(&fixture->sounds, sim);
    return true;
}

static void fencer_teardown(Fencer *fixture) {
    sim_shutdown(&fixture->sim);
}

static void step(Fencer *f, Action pressed) {
    Input in = input_neutral();
    if (pressed != ACT_COUNT) {
        in.pressed[pressed] = in.held[pressed] = true;
    }
    step_with(f, &in);
}

static void step_with(Fencer *f, const Input *in) {
    sim_step(&f->sim, in);
    f->heard = (SoundStep){ 0 };
    sword_sounds_hear(&f->sounds, &f->sim, &EARS, &f->heard);
}

static Loudest play(Fencer *f, Action pressed, int32_t steps) {
    Loudest all = { 0 };
    for (int32_t i = 0; i < steps; i++) {
        step(f, i == 0 ? pressed : ACT_COUNT);
        const Loudest now = loudest(&f->heard);
        const int32_t count = all.count + now.count;
        all = now.noise_pa > all.noise_pa ? now : all;
        all.count = count;
    }
    return all;
}

/* draws and cuts at a post of that radius before her */
static bool strike_with(Fencer *f, float half_m, const SurfaceProps *surface) {
    const Shape post = shape_post((Vec3){ START_M + 1, START_M, 0 }, half_m, 2);
    colliders_add(&f->sim.colliders, &post, surface);
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(f, i == 0 ? ACT_ATTACK : ACT_COUNT);
        if (f->sim.sword.steps_since_strike == 0) {
            return true;
        }
    }
    return false;
}

static float ring_pa(const SoundStep *heard, float *out_fade_s) {
    for (int32_t i = 0; i < heard->strike_count; i++) {
        if (heard->strikes[i].tone_hz == RING_HZ) {
            if (out_fade_s) {
                *out_fade_s = heard->strikes[i].tone_fade_s;
            }
            return heard->strikes[i].tone_pa;
        }
    }
    return 0;
}

/* a row of the table, its pitch up to 12 % off; not the blade's own tones, which are exact */
static bool has_tone(const SoundStep *heard, float hz) {
    for (int32_t i = 0; i < heard->strike_count; i++) {
        const SoundStrike *strike = &heard->strikes[i];
        if (strike->tone_pa > 0 && fabsf(strike->tone_hz / hz - 1) < 0.121f) {
            return true;
        }
    }
    return false;
}

static Loudest loudest(const SoundStep *heard) {
    Loudest all = { .count = heard->strike_count };
    for (int32_t i = 0; i < heard->strike_count; i++) {
        const SoundStrike *strike = &heard->strikes[i];
        if (strike->noise_pa > all.noise_pa) {
            all = (Loudest){ strike->tone_pa, strike->tone_hz, strike->noise_pa,
                             strike->noise.high_hz, all.count };
        }
    }
    return all;
}

/* the free sword, its tip going east with the edge or the flat first */
static Loudest swung(Fencer *f, float tip_mps, bool flat) {
    HeroSword *sword = &f->sim.sword;
    const Vec3 base = { START_M, START_M, 1.2f };
    const Vec3 tip = { START_M, START_M, 1.2f + BLADE_M };
    sword->axes = (BodyAxes){ .fwd = { 0, 0, 1 } };
    sword->sweep = (SwordSweep){ .base = base,
                                 .tip = tip,
                                 .prev_base = base,
                                 .prev_tip = { tip.x - tip_mps / SIM_HZ, tip.y, tip.z },
                                 .edge = flat ? (Vec3){ 0, 1, 0 } : (Vec3){ 1, 0, 0 },
                                 .tip_mps = tip_mps };
    f->sounds.out_m = BLADE_M;
    f->heard = (SoundStep){ 0 };
    sword_sounds_hear(&f->sounds, &f->sim, &EARS, &f->heard);
    return loudest(&f->heard);
}
