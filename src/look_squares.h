/* look_squares: what kinds of ground there can be in each square of the land. The shader of the
 * land is long, so the card has a program for each class, and the shortest that will do draws a
 * square. */
#ifndef LOOK_SQUARES_H
#define LOOK_SQUARES_H
#include <stdint.h>

#include "look_land.h"
#include "must_check.h"

#define LOOK_SQUARE_M 2 /* as in wild_land.glsl */

/* each has all that the ones before it have; numbers that the shader knows by the same names */
#define LAND_PLAIN 0   /* earth, leaves, trodden ground, grass */
#define LAND_BANK 1    /* and the stones of a bank, but no water */
#define LAND_WILD 2    /* and water, sand and rock */
#define LAND_CRACKED 3 /* and cracks from a blow: these squares the shader finds itself */
#define LAND_OPEN 4    /* nothing but still water, so deep that no bed is seen */

typedef struct {
    int32_t side;  /* squares along one, a power of 2: at least as many as the land has */
    uint8_t *land; /* owned: side * side of LAND_PLAIN .. LAND_WILD, or LAND_OPEN */
} LookSquares;

/* False without memory: nothing is held then, and all the land counts as wild. */
MUST_CHECK bool look_squares_make(LookSquares *out, const LookLand *land, float sea_level_m);
/* Four squares become one, with all that is in them. False when there is only one left. */
bool look_squares_halve(LookSquares *squares);
void look_squares_free(LookSquares *squares);
#endif
