/* hero_bow: a bow of greeting, for her and for whoever answers it: down, a moment below, up again.
 * What it does to the body is HeroStance.bow_rad. */
#ifndef HERO_BOW_H
#define HERO_BOW_H
#include <stdbool.h>

#include "skeleton.h"

typedef struct {
    float depth;  /* 0 upright .. 1 all the way down */
    float hold_s; /* so much longer she wants to be down */
} HeroBow;

void hero_bow_begin(HeroBow *bow); /* again while one is under way: it lasts longer */
/* `may`: she stands and has her hands free; else she comes up at once */
void hero_bow_step(HeroBow *bow, bool may, float dt_s);
float hero_bow_rad(const HeroBow *bow, float deepest_rad);
/* 0..1: so far her hands are on her thighs; they slide down towards the knees as she bends */
float hero_bow_hands(const HeroBow *bow, Skeleton *body);
#endif
