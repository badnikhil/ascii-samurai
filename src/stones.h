/* stones: rigid bodies the hero throws, and how they look in both views. The
 * newest stone replaces the oldest once STONES_MAX lie around. */
#ifndef STONES_H
#define STONES_H
#include <stdbool.h>
#include <stdint.h>

#include "bodies.h"
#include "must_check.h"
#include "view.h"
#include "world.h"

#define STONES_MAX 32

typedef struct {
    Bodies bodies;
    int32_t thrown; /* since the start */
} Stones;

MUST_CHECK bool stones_init(Stones *s);
void stones_shutdown(Stones *s); /* safe on a zeroed or already shut down Stones */
/* From the thrower's hand at 45 degrees upwards along `aim` (unit), at a speed that grows with
 * the time the throw was charged, plus the thrower's own velocity. */
void stones_throw(Stones *s, const Entity *thrower, Vec2 aim, float charge_s);
void stones_step(Stones *s, const Terrain *terrain, float dt_s);
uint32_t stones_hash(const Stones *s);

void stones_draw_topdown(const Stones *s, const ViewFrame *frame, ViewOut *out);
void stones_draw_side(const Stones *s, const ViewFrame *frame, ViewOut *out);
#endif
