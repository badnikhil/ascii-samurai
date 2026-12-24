/* birds: now and then one sings, from a place round her, a few times over, and is gone. Which one:
 * the day of the year and the height of the sun, so the nights have an owl or a nightjar and the
 * dawn has most of all. Rain and storm silence them, and none stays where she runs. The two
 * cicadas that sing in phrases are in the same table. They are heard, never seen: the
 * simulation has no birds. */
#ifndef BIRDS_H
#define BIRDS_H
#include "ears.h"
#include "sim.h"

#define BIRDS_AT_ONCE 4

typedef struct {
    int32_t songs_left; /* 0: nobody is there */
    int32_t kind, note;
    Vec3 at;
    float next_in_s;
    float pitch, haste, loudness; /* its own */
} Bird;

typedef struct {
    Rng rng;
    Bird birds[BIRDS_AT_ONCE];
} Birds;

void birds_init(Birds *birds, uint32_t seed);
void birds_hear(Birds *birds, const Sim *sim, const Ears *ears, SoundStep *out);
int32_t birds_kinds(void);
const char *birds_name(int32_t kind);
/* 0..: how readily that kind sings now, before wind and rain */
float birds_readiness(const Sim *sim, int32_t kind);
#endif
