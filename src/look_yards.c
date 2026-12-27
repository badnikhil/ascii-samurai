#include "look_yards.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "fnv.h"

#define CELL_COUNT (LOOK_YARDS_CELLS * LOOK_YARDS_CELLS)
#define HALF 128 /* of a part that goes both ways */

/* How often a way is walked, against that of a house to the well. By eye, as are the sizes. */
#define TO_BENCH 0.35f
#define TO_NEIGHBOUR 0.45f
#define TO_PLOT 0.55f
#define FROM_OUTSIDE 1.6f
#define WAY_HALF_M 0.50f /* a trodden way is a good metre wide */
#define WAY_REACH_M 1.4f
#define BEYOND_M 9.0f
#define CART_ROUNDINGS 3 /* each makes two points of one */
#define CART_LINE_MAX 512
#define DRIP_HALF_M 0.24f /* where the water of a roof comes down */
#define UNDER_EAVES 0.30f

/* WORN: by the cart, in short pieces, which must not add up as walks do */
typedef enum { WALKED, CREEPS, DAMP, SWEPT, STRAW, CART, WORN, LAYER_COUNT } Layer;

typedef struct {
    float *layer[LAYER_COUNT];
    Vec2 low_m;
} Survey;

typedef struct { /* all of it up to full_m round a rectangle, none from none_m on */
    Plot plot;
    float full_m, none_m, most;
} Patch;

typedef struct {
    Vec2 from, to;
    float often;
} Stretch;

typedef float (*Amount)(const void *thing, Vec2 at_m);

static void make(LookYards *yards, const Survey *s, const Village *village,
                 const VillageWays *ways);
static void lay(const Survey *s, Layer layer, Vec2 middle_m, float reach_m, Amount amount,
                const void *thing);
static void lay_patch(const Survey *s, Layer layer, const Patch *patch);
static void lay_houses(const Survey *s, const Village *village);
static void lay_things(const Survey *s, const Village *village);
static void lay_yards(const Survey *s, const VillageWays *ways);
static void lay_ways(const Survey *s, const Village *village, const VillageWays *ways);
static void lay_way(const Survey *s, const VillageWays *ways, int32_t from, int32_t to,
                    float often);
static Vec2 beyond_the_gate(const Village *village);
static void lay_carts_way(const Survey *s, const Village *village, const VillageWays *ways,
                          int32_t gate, Vec2 cart_m);
static float patch_amount(const void *thing, Vec2 at_m);
static float drip_amount(const void *thing, Vec2 at_m);
static float stretch_amount(const void *thing, Vec2 at_m);
static float stretch_far_m(const void *thing, Vec2 at_m);
static uint8_t both_ways(float up, float down);

void look_yards_collect(LookYards *yards, const Village *village, const VillageWays *ways) {
    uint32_t of = 0;
    if (village->is_there) {
        of = fnv1a_bytes(FNV1A_OFFSET_BASIS, &village->middle_m, sizeof village->middle_m);
        of = fnv1a_bytes(of, &village->houses[0].seed, sizeof village->houses[0].seed) | 1;
    }
    if (of == yards->of) {
        return;
    }
    const uint32_t made = yards->made + 1;
    look_yards_free(yards);
    yards->made = made;
    yards->of = of;
    if (!of) {
        return;
    }
    const float half_m = 0.5f * LOOK_YARDS_CELLS * LOOK_YARDS_CELL_M;
    yards->low_m = (Vec2){ village->middle_m.x - half_m, village->middle_m.y - half_m };
    yards->cells = malloc(CELL_COUNT * sizeof *yards->cells);
    float *layers = calloc((size_t)CELL_COUNT * LAYER_COUNT, sizeof *layers);
    if (yards->cells && layers) {
        Survey s = { .low_m = yards->low_m };
        for (int32_t i = 0; i < LAYER_COUNT; i++) {
            s.layer[i] = layers + (size_t)i * CELL_COUNT;
        }
        make(yards, &s, village, ways);
    } else {
        fprintf(stderr, "look: out of memory for the yards of the village\n");
        free(yards->cells);
        yards->cells = NULL;
    }
    free(layers);
}

void look_yards_free(LookYards *yards) {
    free(yards->cells);
    *yards = (LookYards){ 0 };
}

LookYard look_yard_at(const LookYards *yards, Vec2 at_m) {
    const int32_t x = (int32_t)floorf((at_m.x - yards->low_m.x) / LOOK_YARDS_CELL_M);
    const int32_t y = (int32_t)floorf((at_m.y - yards->low_m.y) / LOOK_YARDS_CELL_M);
    if (!yards->cells || x < 0 || y < 0 || x >= LOOK_YARDS_CELLS || y >= LOOK_YARDS_CELLS) {
        return (LookYard){ HALF, 0, HALF, UINT8_MAX };
    }
    return yards->cells[x + y * LOOK_YARDS_CELLS];
}

static void make(LookYards *yards, const Survey *s, const Village *village,
                 const VillageWays *ways) {
    for (int32_t i = 0; i < CELL_COUNT; i++) {
        s->layer[CART][i] = LOOK_YARDS_CART_M;
    }
    lay_houses(s, village);
    lay_things(s, village);
    lay_yards(s, ways);
    lay_ways(s, village, ways);
    for (int32_t i = 0; i < CELL_COUNT; i++) {
        const float walked = 1 - expf(-1.1f * (s->layer[WALKED][i] + s->layer[WORN][i]));
        const float swept = s->layer[SWEPT][i];
        const float left = 1 - clampf(2.5f * fmaxf(walked, swept), 0, 1); /* where nobody comes */
        yards->cells[i] =
            (LookYard){ .walked = both_ways(walked, s->layer[CREEPS][i] * left),
                        .damp = (uint8_t)(255 * clampf(s->layer[DAMP][i], 0, 1)),
                        .swept = both_ways(swept, s->layer[STRAW][i] * (1 - swept)),
                        .cart = (uint8_t)(255 * s->layer[CART][i] / LOOK_YARDS_CART_M) };
    }
}

static uint8_t both_ways(float up, float down) {
    return (uint8_t)clampf(HALF + 127 * (up - down), 0, 255);
}

/* The most of all things that lie there, but walks add up, and of the cart's way the nearest. */
static void lay(const Survey *s, Layer layer, Vec2 middle_m, float reach_m, Amount amount,
                const void *thing) {
    const Vec2 off = vec2_sub(middle_m, s->low_m);
    const int32_t x0 = (int32_t)fmaxf((off.x - reach_m) / LOOK_YARDS_CELL_M, 0);
    const int32_t y0 = (int32_t)fmaxf((off.y - reach_m) / LOOK_YARDS_CELL_M, 0);
    const int32_t x1 = (int32_t)fminf((off.x + reach_m) / LOOK_YARDS_CELL_M, LOOK_YARDS_CELLS - 1);
    const int32_t y1 = (int32_t)fminf((off.y + reach_m) / LOOK_YARDS_CELL_M, LOOK_YARDS_CELLS - 1);
    for (int32_t y = y0; y <= y1; y++) {
        for (int32_t x = x0; x <= x1; x++) {
            const Vec2 at_m = { s->low_m.x + ((float)x + 0.5f) * LOOK_YARDS_CELL_M,
                                s->low_m.y + ((float)y + 0.5f) * LOOK_YARDS_CELL_M };
            float *cell = &s->layer[layer][x + y * LOOK_YARDS_CELLS];
            const float here = amount(thing, at_m);
            *cell = layer == WALKED ? *cell + here
                    : layer == CART ? fminf(*cell, here)
                                    : fmaxf(*cell, here);
        }
    }
}

static void lay_patch(const Survey *s, Layer layer, const Patch *patch) {
    const float reach_m = vec2_len(patch->plot.half_m) + patch->none_m;
    lay(s, layer, patch->plot.at_m, reach_m, patch_amount, patch);
}

static void lay_houses(const Survey *s, const Village *village) {
    for (int32_t i = 0; i < village->house_count; i++) {
        const House *house = &village->houses[i];
        const Plot *walls = &house->walls;
        const float roof_m = vec2_len(walls->half_m) + house->eave_out_m + 4 * DRIP_HALF_M;
        lay(s, DAMP, walls->at_m, roof_m, drip_amount, house);
        lay_patch(s, CREEPS, &(Patch){ *walls, house->eave_out_m + 0.2f, 2.2f, 0.75f });
        if (house->kind == HOUSE_STORE) {
            lay_patch(s, STRAW, &(Patch){ *walls, 0.6f, 2.4f, 0.8f });
        }
    }
}

static void lay_things(const Survey *s, const Village *village) {
    if (village->has_well) {
        lay_patch(s, DAMP, &(Patch){ village->well, 0.5f, 1.9f, 1 });
    }
    const Plot *cart = village_prop(village, "cart");
    if (cart) {
        lay_patch(s, STRAW, &(Patch){ *cart, 0.2f, 1.7f, 0.9f });
    }
    if (village->has_torii) {
        lay_patch(s, CREEPS, &(Patch){ village->torii, 0.1f, 0.8f, 0.6f });
    }
    for (int32_t i = 0; i < village->rack_count; i++) {
        lay_patch(s, STRAW, &(Patch){ village->racks[i], 0.3f, 1.4f, 0.45f });
    }
    for (int32_t i = 0; i < village->plot_count; i++) {
        lay_patch(s, STRAW, &(Patch){ village->plots[i], 0.1f, 1.2f, 0.4f });
    }
    for (int32_t i = 0; i < village->fence_count; i++) {
        const Fence *fence = &village->fences[i];
        const Vec2 along = vec2_sub(fence->to_m, fence->from_m);
        const Plot line = { vec2_lerp(fence->from_m, fence->to_m, 0.5f),
                            { 0.5f * vec2_len(along), 0.05f },
                            atan2f(along.y, along.x) };
        lay_patch(s, CREEPS, &(Patch){ line, 0.15f, 0.9f, 0.95f });
    }
}

/* before every door somebody sweeps */
static void lay_yards(const Survey *s, const VillageWays *ways) {
    for (int32_t i = 0; i < ways->spot_count; i++) {
        const VillageSpot *spot = &ways->spot[i];
        if (spot->kind == SPOT_HOME || spot->kind == SPOT_YARD) {
            const Plot round = { spot->at_m, { 0, 0 }, 0 };
            lay_patch(s, SWEPT, &(Patch){ round, 0.9f, 2.0f, 1 });
        }
    }
}

static void lay_ways(const Survey *s, const Village *village, const VillageWays *ways) {
    const int32_t well = village_spot_of(ways, SPOT_WELL, -1, 0);
    const int32_t bench = village_spot_of(ways, SPOT_SEAT, -1, 0);
    int32_t last = -1;
    for (int32_t i = 0; i < village->house_count; i++) {
        const int32_t home = village_spot_of(ways, SPOT_HOME, i, 0);
        if (home < 0) {
            continue;
        }
        const int32_t to[3] = { well, bench, last };
        static const float OFTEN[3] = { 1, TO_BENCH, TO_NEIGHBOUR };
        for (int32_t k = 0; k < 3; k++) {
            if (to[k] >= 0) {
                lay_way(s, ways, ways->spot[home].node, ways->spot[to[k]].node, OFTEN[k]);
            }
        }
        const int32_t plot = village_spot_of(ways, SPOT_PLOT, i % 7, 0);
        if (plot >= 0) {
            lay_way(s, ways, ways->spot[home].node, ways->spot[plot].node, TO_PLOT);
        }
        last = home;
    }
    if (well < 0 || !village->has_torii) {
        return;
    }
    const int32_t middle = ways->spot[well].node;
    const int32_t gate = village_ways_nearest(ways, village->torii.at_m, middle, -1);
    if (gate == WAYS_NOWHERE) {
        return;
    }
    lay_way(s, ways, gate, middle, FROM_OUTSIDE);
    const Vec2 out[3] = { ways->node[gate], village->torii.at_m, beyond_the_gate(village) };
    for (int32_t i = 0; i < 2; i++) {
        const Stretch way = { out[i], out[i + 1], FROM_OUTSIDE };
        const float far_m = vec2_len(vec2_sub(way.to, way.from));
        lay(s, WORN, way.from, far_m + WAY_REACH_M, stretch_amount, &way);
    }
    const Plot *cart = village_prop(village, "cart");
    if (cart) {
        lay_carts_way(s, village, ways, gate, cart->at_m);
    }
}

/* some steps on along the way that leads through it, away from the houses */
static Vec2 beyond_the_gate(const Village *village) {
    const Vec2 there = plot_to_world(&village->torii, (Vec2){ 0, BEYOND_M });
    const Vec2 back = plot_to_world(&village->torii, (Vec2){ 0, -BEYOND_M });
    const float there_m = vec2_len(vec2_sub(there, village->middle_m));
    return there_m > vec2_len(vec2_sub(back, village->middle_m)) ? there : back;
}

/* in through the gate to where it stands now, by the ways of the people, but in wide bends */
static void lay_carts_way(const Survey *s, const Village *village, const VillageWays *ways,
                          int32_t gate, Vec2 cart_m) {
    Vec2 line[2][CART_LINE_MAX] = { { cart_m } };
    int32_t count = 1, at = village_ways_nearest(ways, cart_m, gate, -1);
    while (at != WAYS_NOWHERE && count < (CART_LINE_MAX >> CART_ROUNDINGS) - 2) {
        line[0][count++] = ways->node[at];
        at = at == gate ? WAYS_NOWHERE : ways->next[at][gate];
    }
    line[0][count++] = village->torii.at_m;
    line[0][count++] = beyond_the_gate(village);
    for (int32_t k = 0; k < CART_ROUNDINGS && count > 1; k++) { /* every corner is cut off */
        const Vec2 *from = line[k & 1];
        Vec2 *to = line[~k & 1];
        int32_t made = 0;
        for (int32_t i = 0; i + 1 < count; i++) {
            to[made++] = i ? vec2_lerp(from[i], from[i + 1], 0.25f) : from[0];
            to[made++] = i + 2 < count ? vec2_lerp(from[i], from[i + 1], 0.75f) : from[i + 1];
        }
        count = made;
    }
    for (int32_t i = 0; i + 1 < count; i++) {
        const Stretch way = { line[CART_ROUNDINGS & 1][i], line[CART_ROUNDINGS & 1][i + 1], 0.5f };
        const Vec2 middle_m = vec2_lerp(way.from, way.to, 0.5f);
        const float half_m = 0.5f * vec2_len(vec2_sub(way.to, way.from));
        lay(s, CART, middle_m, half_m + LOOK_YARDS_CART_M, stretch_far_m, &way);
        lay(s, WORN, middle_m, half_m + WAY_REACH_M, stretch_amount, &way);
    }
}

static void lay_way(const Survey *s, const VillageWays *ways, int32_t from, int32_t to,
                    float often) {
    for (int32_t at = from, pieces = 0; at != to && pieces < WAYS_NODES_MAX; pieces++) {
        const int32_t next = ways->next[at][to];
        if (next == WAYS_NOWHERE) {
            return;
        }
        const Stretch way = { ways->node[at], ways->node[next], often };
        const Vec2 middle_m = vec2_lerp(way.from, way.to, 0.5f);
        const float half_m = 0.5f * vec2_len(vec2_sub(way.to, way.from));
        lay(s, WALKED, middle_m, half_m + WAY_REACH_M, stretch_amount, &way);
        at = next;
    }
}

static float patch_amount(const void *thing, Vec2 at_m) {
    const Patch *patch = thing;
    const float gap_m = plot_gap(&patch->plot, at_m);
    const float part =
        clampf((patch->none_m - gap_m) / (patch->none_m - patch->full_m), 0, 1);
    return patch->most * part * part * (3 - 2 * part);
}

/* dry earth in the lee of a wall is dark too, and round it runs the line where the roof drips */
static float drip_amount(const void *thing, Vec2 at_m) {
    const House *house = thing;
    const float out_m = plot_gap(&house->walls, at_m) - house->eave_out_m;
    const float off = out_m / DRIP_HALF_M;
    return fmaxf(0.75f * expf(-off * off), out_m < 0 ? UNDER_EAVES : 0);
}

static float stretch_amount(const void *thing, Vec2 at_m) {
    const Stretch *way = thing;
    const float off = stretch_far_m(way, at_m) / WAY_HALF_M;
    return way->often * expf(-off * off);
}

static float stretch_far_m(const void *thing, Vec2 at_m) {
    const Stretch *way = thing;
    const Vec2 along = vec2_sub(way->to, way->from), off = vec2_sub(at_m, way->from);
    const float part = vec2_dot(off, along) / fmaxf(vec2_dot(along, along), 1e-6f);
    return vec2_len(vec2_sub(off, vec2_scale(along, clampf(part, 0, 1))));
}
