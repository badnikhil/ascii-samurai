/* What is heard of her fight: feet that run, blades, men that come down, her power on the ears, and
 * the silence before the great ring. */
#include <math.h>
#include <stdio.h>

#include "check.h"
#include "hearing.h"
#include "sim.h"

#define PRESSES_BELOW_HZ 60.0f /* nothing else in the fight is so deep and so long */
#define PRESSES_FROM_S 0.35f
#define LONGEST_S 40
#define STEP_FRAMES (SOUND_HZ / SIM_HZ)
#define BENT_FROM 0.5f /* from here on the mixer bends what is too loud */
#define BLOW_NS 1.0f
#define ONE_BLOW_STEPS 4
#define THROUGH_AIR_S 0.03f /* 10 m */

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

/* what comes out of the speakers in that step, at full volume; rms */
static float played(Sound *sound, SoundStep *heard, float *bent) {
    static float stereo[2 * STEP_FRAMES];
    float sum = 0;
    heard->loudness = 1;
    CHECK(sound_post(sound, heard));
    sound_mix(sound, stereo, STEP_FRAMES);
    for (int32_t i = 0; i < 2 * STEP_FRAMES; i++) {
        sum += stereo[i] * stereo[i];
        *bent += fabsf(stereo[i]) > BENT_FROM ? 1.0f / (2 * STEP_FRAMES) : 0;
        CHECK(fabsf(stereo[i]) < 0.999f);
    }
    return sqrtf(sum / (2 * STEP_FRAMES));
}

/* in the step in which they met; then only the way through the air */
static bool all_blows_heard(const FightSounds *sounds, const Fight *fight, const SoundStep *heard) {
    for (int32_t i = 0; i < fight->event_count; i++) {
        const FightEvent *event = &fight->event[i];
        const int32_t since = sounds->since[event->with][event->who][event->whom];
        const bool trembles = since > 0 && since < ONE_BLOW_STEPS; /* that pair has just sounded */
        bool is_heard = !event->is_new || event->impulse_ns < BLOW_NS || trembles;
        for (int32_t k = 0; k < heard->strike_count && !is_heard; k++) {
            is_heard = heard->strikes[k].delay_s < THROUGH_AIR_S;
        }
        if (!is_heard) {
            return false;
        }
    }
    return true;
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
    static Sound sound;
    sound_init(&sound, 1);
    float before = 0, hushed = 0, bent = 0, steps = 0;
    for (int32_t i = 0; i < LONGEST_S * SIM_HZ && tale->beat != BEAT_THEY_LIE; i++) {
        sim_step(&fixture->sim, &none);
        SoundStep heard;
        hearing_step(&fixture->hearing, &(HearingFrom){ sim, { 1, 0 }, NULL, NULL }, &heard);
        CHECK(all_blows_heard(&fixture->hearing.fight, &sim->duel.fight, &heard));
        const float loud = played(&sound, &heard, &bent);
        steps++;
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
            before = left_s > 0.30f ? fmaxf(before, loud) : before;
            hushed = left_s < 0.15f && left_s > 0.02f ? fmaxf(hushed, loud) : hushed;
        }
    }
    CHECK_INT(tale->beat, BEAT_THEY_LIE);
    CHECK(signs >= 3);
    CHECK_INT(pressed, signs);
    /* he runs with some four to five steps a second, each at least one sound */
    CHECK((float)run_sounds > 3.0f * (float)run_steps / SIM_HZ);
    printf("played: %.3f as they press, %.4f in the hush; bent %.1f %% of the time\n",
           (double)before, (double)hushed, (double)(100 * bent / steps));
    CHECK(hushed > 0 && hushed < 0.15f * before);
    CHECK(bent < 0.10f * steps); /* or all of it is one roar */
    /* and now they come down */
    const int32_t knocks = sim->bandits.knocks;
    int32_t thuds = 0;
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        const int32_t was = sim->bandits.knocks;
        sim_step(&fixture->sim, &none);
        SoundStep heard;
        hearing_step(&fixture->hearing, &(HearingFrom){ sim, { 1, 0 }, NULL, NULL }, &heard);
        thuds += sim->bandits.knocks > was && heard.strike_count > 0;
    }
    CHECK(sim->bandits.knocks - knocks >= 3 && thuds >= 3);
}
