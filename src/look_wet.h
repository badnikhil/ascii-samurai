/* look_wet: the water that lies on the cells round her, and the level in which it shows what stands
 * round it. */
#ifndef LOOK_WET_H
#define LOOK_WET_H
#include <stdint.h>

#include "grass.h"
#include "puddles.h"

struct LookScene;

#define LOOK_WATER_MM 20    /* deeper puddles look the same */
typedef struct {            /* the water on one awake cell, as the shader reads it */
    uint8_t wetness, depth; /* 255: as wet as ground gets; LOOK_WATER_MM */
} LookWet;

/* One picture is drawn from below the water, so all of it lies at one height: that of the pond, of
 * fresh water beside her, or of the ground where she is. ponytail: on a slope the puddles far from
 * her show things out of place; a second plane when somebody sees it. */
void look_wet_collect(struct LookScene *look, const Puddles *puddles, const Grass *grass);
/* a pond so long that one looks along it: what stands by it is drawn mirrored */
bool look_has_canal(const struct LookScene *look);
float look_pond_level_m(const struct LookScene *look); /* only with a pond */
#endif
