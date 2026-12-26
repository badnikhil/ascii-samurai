/* skim_shore: the loose stones along the water. Each lies where the seed has put it, at the edge of
 * any water of the island, and no two are alike: some flat, most of them not. Which one is good for
 * skipping one has to see. */
#ifndef SKIM_SHORE_H
#define SKIM_SHORE_H
#include <stdbool.h>
#include <stdint.h>

#include "biomes.h"
#include "skim_flight.h"

#define SHORE_REACH_M 8.0f /* so far round her they are known */
#define SHORE_STONES 64
#define SHORE_TAKEN 32

typedef struct {
    Vec3 at; /* its middle */
    StoneShape shape;
    float turn_rad;
    int32_t col, row; /* of the net they are sown on */
} LooseStone;

typedef struct {
    LooseStone near[SHORE_STONES]; /* from the rest, but for `taken` */
    int32_t count;
    bool is_known;
    Vec2 around_m;                 /* where she was when they were looked up */
    int32_t taken[SHORE_TAKEN][2]; /* the last ones she took away, a ring */
    int32_t taken_count;
} LooseStones;

void shore_look_round(LooseStones *shore, MappedLand land, uint32_t seed, Vec2 her_m);
/* the nearest one within reach_m, or -1 */
int32_t shore_nearest(const LooseStones *shore, Vec2 at_m, float reach_m);
void shore_take(LooseStones *shore, int32_t nth);
#endif
