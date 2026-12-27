/* footing: what is under a foot, for whoever wants to know how a step sounds. The ground follows
 * ground_material_at, the same rule that the views draw by. */
#ifndef FOOTING_H
#define FOOTING_H
#include <stdbool.h>

#include "sim.h"
#include "vec.h"

typedef enum {
    FOOTING_SOIL,
    FOOTING_SAND,
    FOOTING_WET_SAND,
    FOOTING_STONE,
    FOOTING_PEBBLES,
    FOOTING_WOOD,
    FOOTING_WATER, /* over a bed of whatever */
    FOOTING_SNOW,
    FOOTING_KINDS
} FootingKind;

typedef struct {
    FootingKind kind;
    float grass_m; /* the grass on it: how long times how dense, 0 on bare ground */
} Footing;

/* for ground that only the picture knows, like the flat stones of a garden: false where it is as
 * the simulation says */
typedef bool (*PavedAt)(Vec2 at_m, FootingKind *out_kind);

/* what the ground is made of there; what stands on it does not count. paved_at: NULL for none */
Footing footing_of_ground(const Sim *sim, PavedAt paved_at, Vec3 at);
/* what a solid thing with that surface is made of */
FootingKind footing_of_surface(const SurfaceProps *surface);
/* The solid thing she stands on, else the ground, paved or not. `sole`: the point on the ground
 * under the hero's ankle */
Footing footing_of_hero(const Sim *sim, PavedAt paved_at, Vec3 sole);
/* in the water of a river or the pond of the island, not of the sea */
bool footing_is_wet(const Sim *sim, Vec2 at_m);
#endif
