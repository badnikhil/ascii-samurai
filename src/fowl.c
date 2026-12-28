#include "fowl.h"

#include <math.h>
#include <string.h>

#include "fnv.h"

#define SPARROWS 22
#define CROW_PAIRS 2
#define ASLEEP_M 130.0f /* from her: a flock so far off stands still */

/* From memory of field guides and of books on flight, not looked up: tree sparrow 22 g and 0.21 m
 * across, large-billed crow 0.65 kg and 1.0 m, grey heron 1.5 kg and 1.75 m. Beats a second 17, 4.6
 * and 2.6; metres on for one down 5, 9 and 11. How shy they are of somebody who walks: a village
 * bird lets one come within some metres, a heron hardly within a stone's throw. */
/* clang-format off */
const FowlBuild FOWL_BUILD[FOWL_KINDS] = {
    /*                body   cruise climbs glides pulls answers beats shy    apart  leaps */
    [FOWL_SPARROW] = { 0.043f, 8.0f, 2.8f,  5,    26,   0.16f,  17,   3.4f,  0.17f, 2.3f },
    [FOWL_CROW]    = { 0.170f, 9.5f, 1.7f,  9,    13,   0.38f,  4.6f, 5.0f,  0.95f, 2.1f },
    [FOWL_HERON]   = { 0.620f, 8.5f, 1.1f,  11,   7,    0.65f,  2.6f, 12.0f, 1.50f, 2.4f },
};
/* clang-format on */

static void add_flock(Fowls *fowls, FowlKind kind, int32_t count) {
    if (fowls->flock_count == FOWL_FLOCKS_MAX || fowls->count + count > FOWL_MAX) {
        return;
    }
    fowls->flocks[fowls->flock_count++] = (FowlFlock){ .kind = kind,
                                                       .first = fowls->count,
                                                       .count = count,
                                                       .ground = FOWL_NOWHERE,
                                                       .roost = FOWL_NOWHERE };
    rng_seed(&fowls->flocks[fowls->flock_count - 1].rng, rng_u32(&fowls->rng));
    for (int32_t i = 0; i < count; i++) {
        Fowl *bird = &fowls->all[fowls->count++];
        *bird = (Fowl){ .kind = kind, .flock = fowls->flock_count - 1, .place = i };
        bird->own = rng_u32(&fowls->rng);
        bird->now.heading_rad = TAU_F * rng_unit(&fowls->rng);
    }
}

/* there at once, on their feet */
static void put_down(Fowls *fowls, FowlFlock *flock, const FowlSurroundings *around) {
    const bool is_heron = flock->kind == FOWL_HERON;
    flock->mood = flock->to_ground ? FLOCK_FEEDS : FLOCK_ROOSTS;
    const float soon = flock->kind == FOWL_CROW ? rng_unit(&flock->rng) : 1; /* not all at once */
    flock->until_s = lerpf(8, 40, soon);
    for (int32_t i = 0; i < flock->count; i++) {
        Fowl *bird = &fowls->all[flock->first + i];
        if (!flock->to_ground) {
            bird->seat = fowl_seat_on(&fowls->roosts[flock->roost], bird, flock->count, around);
        } else {
            const float far_m = is_heron ? 0 : 1.9f * sqrtf(rng_unit(&fowls->rng));
            const float turn = TAU_F * rng_unit(&fowls->rng);
            Vec3 at = is_heron ? fowls->shallows[flock->ground] : fowls->grounds[flock->ground];
            at.x += far_m * cosf(turn);
            at.y += far_m * sinf(turn);
            at.z = terrain_height(around->land.terrain, at.x, at.y);
            bird->seat = at;
        }
        bird->sits = true;
        bird->now.at = bird->seat;
        bird->was = bird->now;
    }
}

/* the roost of such a kind that is highest and not taken */
static int32_t highest(const Fowls *fowls, RoostKind kind) {
    int32_t best = FOWL_NOWHERE;
    for (int32_t i = 0; i < fowls->roost_count; i++) {
        bool is_free = fowls->roosts[i].kind == kind;
        for (int32_t k = 0; k < fowls->flock_count; k++) {
            is_free = is_free && fowls->flocks[k].roost != i;
        }
        if (is_free &&
            (best == FOWL_NOWHERE || fowls->roosts[i].from.z > fowls->roosts[best].from.z)) {
            best = i;
        }
    }
    return best;
}

/* the ground that is farthest from whoever is about */
static int32_t quietest(const Fowls *fowls, const FowlSurroundings *around) {
    int32_t best = 0;
    float best_m = -1;
    for (int32_t i = 0; i < fowls->ground_count; i++) {
        float near_m = INFINITY;
        for (int32_t k = 0; k < around->threat_count; k++) {
            const Vec3 off = vec3_sub(around->threats[k].at, fowls->grounds[i]);
            near_m = fminf(near_m, vec3_len(off));
        }
        if (near_m > best_m) {
            best_m = near_m;
            best = i;
        }
    }
    return best;
}

void fowls_settle(Fowls *fowls, const FowlSurroundings *around, uint32_t seed) {
    memset(fowls, 0, sizeof *fowls);
    rng_seed(&fowls->rng, seed);
    if (!around->village->is_there) {
        return;
    }
    fowl_find_places(fowls, around);
    if (fowls->ground_count > 0) {
        add_flock(fowls, FOWL_SPARROW, SPARROWS);
        fowls->flocks[0].to_ground = true;
        fowls->flocks[0].ground = quietest(fowls, around);
        put_down(fowls, &fowls->flocks[0], around);
    }
    for (int32_t i = 0; i < CROW_PAIRS; i++) {
        const int32_t roost = highest(fowls, i == 0 ? ROOST_CROWN : ROOST_RIDGE);
        if (roost != FOWL_NOWHERE) {
            add_flock(fowls, FOWL_CROW, 2);
            FowlFlock *pair = &fowls->flocks[fowls->flock_count - 1];
            pair->roost = roost;
            put_down(fowls, pair, around);
        }
    }
    if (fowls->shallow_count > 0) {
        add_flock(fowls, FOWL_HERON, 1);
        FowlFlock *heron = &fowls->flocks[fowls->flock_count - 1];
        heron->to_ground = true;
        heron->ground = 0;
        put_down(fowls, heron, around);
    }
}

void fowls_step(Fowls *fowls, const FowlSurroundings *around) {
    for (int32_t f = 0; f < fowls->flock_count; f++) {
        FowlFlock *flock = &fowls->flocks[f];
        for (int32_t i = 0; i < flock->count; i++) {
            fowls->all[flock->first + i].was = fowls->all[flock->first + i].now;
        }
        const Vec3 first = fowls->all[flock->first].now.at;
        if (hypotf(first.x - around->her.x, first.y - around->her.y) > ASLEEP_M) {
            continue;
        }
        fowl_think(fowls, flock, around);
        for (int32_t i = 0; i < flock->count; i++) {
            Fowl *bird = &fowls->all[flock->first + i];
            bird->waits_s -= around->dt_s;
            if (bird->goes && bird->waits_s <= 0) {
                fowl_take_off(bird, flock);
            }
            if (bird->sits) {
                fowl_on_feet(fowls, flock, bird, around);
            } else {
                fowl_fly(fowls, flock, bird, around);
            }
        }
    }
}

uint32_t fowls_hash(uint32_t hash, const Fowls *fowls) {
    for (int32_t i = 0; i < fowls->count; i++) {
        const Fowl *bird = &fowls->all[i];
        hash = fnv1a_bytes(hash, &bird->now.at, sizeof bird->now.at);
        hash = fnv1a_bytes(hash, &bird->does_s, sizeof bird->does_s);
        hash = fnv1a_bytes(hash, &bird->now.beat_rad, sizeof bird->now.beat_rad);
    }
    return hash;
}
