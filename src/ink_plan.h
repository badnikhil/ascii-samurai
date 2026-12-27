/* ink_plan: what is taken of a picture in which letters must not cross: how near to the eye the
 * nearest thing at each place is. The middle of the picture is (0, 0), metres right and up. */
#ifndef INK_PLAN_H
#define INK_PLAN_H
#include <stdbool.h>
#include <stdint.h>

#include "must_check.h"
#include "vec.h"

/* as fine as a stroke, or two cross unseen */
#define INK_PLAN_CELL_M 0.005f
#define INK_PLAN_CELLS 1000
#define INK_TAKEN INT16_MAX /* by a letter, or by a cloud before the ones to come */

typedef struct {
    int16_t (*nearest)[INK_PLAN_CELLS]; /* owned; millimetres, or INK_TAKEN */
} InkPlan;

typedef struct { /* a stroke of ink in the picture: its middle, half its length, its half breadth */
    Vec2 at, half_way;
    float thick;
} Ink;

MUST_CHECK bool ink_plan_init(InkPlan *plan); /* nothing is taken; false: no memory */
void ink_plan_shutdown(InkPlan *plan);
/* nothing there is nearer than near_m */
bool ink_plan_is_free(const InkPlan *plan, const Ink *ink, float near_m);
/* what is nearer keeps its place */
void ink_plan_take(InkPlan *plan, const Ink *ink, float near_m, int16_t mark);
#endif
