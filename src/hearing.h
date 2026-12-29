/* hearing: what she hears of the simulation, worked out after each of its steps as one SoundStep.
 * It only reads: a run is the same to the last bit with and without it.
 *
 * To add a sound that is over by itself: find out from the Sim, after the step, that it happened
 * (keep here what you must remember of the step before), then
 *     SoundStrike *strike = sound_step_add(out);
 *     if (strike) {
 *         *strike = struck(&rng, &A_ROW_OF_A_TABLE, hardness); (struck.h)
 *         ears_place(&ears, where_it_is, strike);
 *     }
 * stone_sounds.c is the example. A thing that rings in several tones is several strikes. To add one
 * that goes on: a value of SoundBedKind and a function like hear_wind. Sea, rivers, weather and
 * animals are in nature.h. */
#ifndef HEARING_H
#define HEARING_H
#include "arrow_sounds.h"
#include "bamboo_sounds.h"
#include "bandit_sounds.h"
#include "bell_sounds.h"
#include "deer_sounds.h"
#include "fowl_sounds.h"
#include "horse_sounds.h"
#include "fight_sounds.h"
#include "firework_sounds.h"
#include "footsteps.h"
#include "koi_sounds.h"
#include "lamp_sounds.h"
#include "rope_sounds.h"
#include "sim.h"
#include "skim_sounds.h"
#include "sound.h"
#include "stone_sounds.h"
#include "sword_sounds.h"
#include "thunder.h"
#include "whet_sounds.h"
#include "jar_sounds.h"
#include "snow_sounds.h"
#include "wood_sounds.h"

typedef struct {
    Footsteps steps;
    SwordSounds sword;
    StoneSounds stones;
    BambooSounds bamboo;
    WoodSounds wood;
    JarSounds jars;
    BellSounds bell;
    SnowSounds snow;
    ArrowSounds arrows;
    SkimSounds skim;
    BanditSounds bandits;
    DeerSounds deer;
    FowlSounds fowl;
    HorseSounds horse;
    FightSounds fight;
    KoiSounds koi;
    WhetSounds whet;
    LampSounds lamps;
    RopeSounds ropes;
    Thunder thunder;
    FireworkSounds fireworks;
} Hearing;

typedef struct { /* borrowed for a call */
    const Sim *sim;
    Vec2 screen_right; /* as Ears.right */
    PavedAt paved_at;  /* or NULL */
    const Vec3 *ears_at; /* NULL: her head; else a microphone that goes its own way */
} HearingFrom;

/* without a hero: a head's height over the middle of the ground */
Ears hearing_ears(const HearingFrom *from);
void hearing_init(Hearing *hearing, const Sim *sim);
/* after each step of the simulation; loudness is left 0 */
void hearing_step(Hearing *hearing, const HearingFrom *from, SoundStep *out);
#endif
