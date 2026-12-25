/* What is heard of her fight: feet that run, blades, men that come down, her power on the ears, and
 * the silence before the great ring. */
#include <math.h>
#include <stdio.h>

#include "check.h"
#include "hearing.h"
#include "sim.h"

#define PRESSES_BELOW_HZ 60.0f /* nothing else in the fight is so deep and so long */
#define PRESSES_FROM_S 0.5f
#define LONGEST_S 40

typedef struct {
    Sim sim;
    Hearing hearing;
} Bank;
static bool bank_setup(Bank *b);
static void bank_teardown(Bank *b);
FIXTURE(Bank, bank_setup, bank_teardown)

static bool bank_setup(Bank *b) {
    Sim *sim = &b->sim;
    if (!sim_init(sim, &(SimConfig){ .seed = 7 })) {
        return false;
    }
    sim_set_hero(sim, world_add_entity(&sim->world, (Vec3){ 0 }, HERO_RADIUS_M, HERO_HEIGHT_M));
    wind_set_mean(&sim->wind, (Vec2){ 3, 1 });
    sim_begin_duel(sim, 1, (Vec2){ 60, 64 }, (Vec2){ 1, 0 });
    hearing_init(&b->hearing, sim);
    return true;
}

static void bank_teardown(Bank *b) {
    sim_shutdown(&b->sim);
}

static float loud_pa(const SoundStep *heard) {
    float pa = 0;
    for (int32_t i = 0; i < SOUND_BEDS; i++) {
        pa += heard->bed[i].pa.left + heard->bed[i].pa.right;
    }
    return pa;
}

static bool presses(const SoundStep *heard) {
    for (int32_t i = 0; i < heard->strike_count; i++) {
        const SoundStrike *strike = &heard->strikes[i];
        if (strike->tone_pa > 0 && strike->tone_hz < PRESSES_BELOW_HZ &&
            strike->tone_fade_s > PRESSES_FROM_S) {
            return true;
        }
    }
    return false;
}

TEST_F(Bank, her_fight_is_heard_as_it_happens) {
    const Input none = input_neutral();
    const Sim *sim = &fixture->sim;
    const FightTale *tale = &sim->duel.tale;
    int32_t signs = 0, pressed = 0, run_sounds = 0, run_steps = 0;
    float before_pa = 0, hushed_pa = 9;
    for (int32_t i = 0; i < LONGEST_S * SIM_HZ && tale->beat != BEAT_THEY_LIE; i++) {
        sim_step(&fixture->sim, &none);
        SoundStep heard;
        hearing_step(&fixture->hearing, &(HearingFrom){ sim, { 1, 0 }, NULL }, &heard);
        const bool is_sign = tale->sign.kind == SIGN_CRACK || tale->sign.kind == SIGN_RING;
        signs += is_sign;
        pressed += is_sign && presses(&heard);
        CHECK(is_sign || !presses(&heard));
        if (tale->beat == BEAT_HE_RUSHES) {
            run_steps++;
            run_sounds += heard.strike_count;
        }
        if (tale->beat == BEAT_ALL_ON_HER) {
            const float left_s = ALL_PRESS_S - tale->beat_s;
            before_pa = left_s > 0.45f ? loud_pa(&heard) : before_pa;
            hushed_pa = left_s < 0.25f && left_s > 0.05f ? loud_pa(&heard) : hushed_pa;
        }
    }
    CHECK_INT(tale->beat, BEAT_THEY_LIE);
    CHECK(signs >= 3);
    CHECK_INT(pressed, signs);
    /* he runs with some four to five steps a second, each at least one sound */
    CHECK((float)run_sounds > 3.0f * (float)run_steps / SIM_HZ);
    CHECK(before_pa > 0 && hushed_pa < 0.15f * before_pa);
    /* and now they come down */
    const int32_t knocks = sim->bandits.knocks;
    int32_t thuds = 0;
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        const int32_t was = sim->bandits.knocks;
        sim_step(&fixture->sim, &none);
        SoundStep heard;
        hearing_step(&fixture->hearing, &(HearingFrom){ sim, { 1, 0 }, NULL }, &heard);
        thuds += sim->bandits.knocks > was && heard.strike_count > 0;
    }
    CHECK(sim->bandits.knocks - knocks >= 3 && thuds >= 3);
}
