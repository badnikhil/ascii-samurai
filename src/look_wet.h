/* look_wet: the water that lies on the cells round her, and the level in which it shows what stands
 * round it; and what fire has left on them. */
#ifndef LOOK_WET_H
#define LOOK_WET_H
#include <stdint.h>

#include "grass.h"
#include "grass_fire.h"
#include "look_trees.h"
#include "puddles.h"

struct LookScene;

#define LOOK_WATER_MM 20    /* deeper puddles look the same */
typedef struct {            /* one awake cell, as the shader reads it */
    uint8_t wetness, depth; /* the water on it; 255: as wet as ground gets; LOOK_WATER_MM */
    uint8_t burnt, glows;   /* 255: black; all of it embers */
} LookWet;

/* One picture is drawn from below the water, so all of it lies at one height: that of the pond, of
 * fresh water beside her, or of the ground where she is. ponytail: on a slope the puddles far from
 * her show things out of place; a second plane when somebody sees it. */
void look_wet_collect(struct LookScene *look, const Puddles *puddles, const Grass *grass);
/* after it; new grass hides what is black */
void look_wet_add_burnt(struct LookScene *look, const GrassFire *fire, const Grass *grass);
/* a pond so long that one looks along it: what stands by it is drawn mirrored; else none */
Canal look_canal(const struct LookScene *look);
#endif
