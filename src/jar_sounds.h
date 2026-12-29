/* jar_sounds: clay that cracks, rings and lands in shards, and the water that runs out of it. */
#ifndef JAR_SOUNDS_H
#define JAR_SOUNDS_H
#include "ears.h"
#include "rng.h"
#include "sim.h"
#include "sound.h"

typedef struct {
    Rng rng;
    uint32_t heard; /* of Jars.knocked */
} JarSounds;

void jar_sounds_init(JarSounds *sounds, const Sim *sim);
void jar_sounds_hear(JarSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out);
#endif
