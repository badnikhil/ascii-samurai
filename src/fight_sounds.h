/* fight_sounds: what is heard of a fight, from what truly met in a step (FightEvent) and nothing
 * else: steel on steel rings, steel in cloth and flesh is dull, on straw and wood it knocks, and
 * between two fingers it does not ring at all. */
#ifndef FIGHT_SOUNDS_H
#define FIGHT_SOUNDS_H
#include "ears.h"
#include "fighter.h"
#include "rng.h"

typedef struct {
    Rng rng;
    /* steps since that pair sounded: blades that tremble on each other are one blow, not twenty */
    uint8_t since[MEETS_FINGERS + 1][FIGHTERS_MAX][FIGHTERS_MAX];
} FightSounds;

void fight_sounds_init(FightSounds *sounds, uint32_t seed);
/* after each fight_step */
void fight_sounds_hear(FightSounds *sounds, const Fight *fight, const Ears *ears, SoundStep *out);
/* A blade that skin stops, for whoever catches one outside of a fight. hard: 1 is a thrown sword.
 */
void fight_sounds_fingers(FightSounds *sounds, Vec3 at, float hard, const Ears *ears,
                          SoundStep *out);
/* and one that falls flat on the ground */
void fight_sounds_earth(FightSounds *sounds, Vec3 at, float hard, const Ears *ears, SoundStep *out);
/* the air as she leaps through it */
void fight_sounds_leap(FightSounds *sounds, Vec3 at, const Ears *ears, SoundStep *out);
/* her flash step: the air cracks where she leaves and where she lands, and rushes in between */
void fight_sounds_flash(FightSounds *sounds, Vec3 from, Vec3 to, const Ears *ears, SoundStep *out);
/* Her power goes out from her: no ring, a deep pressure in the air. hard 0 .. 1 */
void fight_sounds_power(FightSounds *sounds, Vec3 at, float hard, const Ears *ears, SoundStep *out);
#endif
