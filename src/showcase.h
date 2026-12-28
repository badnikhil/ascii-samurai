/* showcase: one key goes through the graphics of the world view while the game is played. The first
 * press leaves all of them out, each further one brings the next one back and shows its name; after
 * the last one the picture is as always. What comes back when is the table in showcase.c. */
#ifndef SHOWCASE_H
#define SHOWCASE_H
#include <stdbool.h>
#include <stdint.h>

#include "grid.h"
#include "input.h"
#include "look_scene.h"

typedef struct {
    int32_t step;      /* 0: it does not run; 1: the plain picture; the last: all is back */
    float name_left_s; /* so long the big name still stands there */
} Showcase;

bool showcase_begin(Showcase *show, int32_t step); /* its name stays; false: there is no such step */
/* once per display frame. `look`: the picture before, for steps that show nothing here are skipped */
void showcase_frame(Showcase *show, const InputState *input, const LookScene *look,
                    float elapsed_s);
uint64_t showcase_left_out(const Showcase *show); /* LOOK_ bits */
void showcase_draw(const Showcase *show, const LookScene *look, Grid *text);
#endif
