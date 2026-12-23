/* grass_bodies: what bodies do to grass. Whatever is solid pushes the tufts it meets aside or
 * under it, for as long as it is there; let go, they swing back by their own stiffness and
 * damping. What treads on them also lays a part of their shoots flat for hours, and wears the
 * cover thin where it is trodden again and again. */
#ifndef GRASS_BODIES_H
#define GRASS_BODIES_H
#include "bodies.h"
#include "clock.h"
#include "grass.h"
#include "terrain.h"

/* A share 1 - exp(-pressure / this) of the shoots under a tread is laid flat. An order of
 * magnitude from traffic on turf: a person standing on both feet, 12 kPa, lays a third, a runner,
 * 60 kPa, nearly all. */
#define GRASS_LAY_FLAT_PA 30e3f
/* what a tread takes from the cover, of 255: 40 of them make bare ground */
#define GRASS_WEAR_PER_TREAD (255.0f / 40)

typedef struct { /* something that stands on the grass in this step: a foot */
    Vec2 at_m;
    Vec2 way_mps; /* how what treads there goes over the ground; 0 when it stands */
    float
        half_width_m; /* of the strip that it covers itself; it catches more where grass is tall */
    float pressure_pa;
} GrassTread;

/* All that touches the grass in a step. A ball that lies or rolls on it treads by itself; of what
 * walks, `bodies` are the parts that push grass aside (a body, or two legs) and `treads` the feet
 * that are down. */
typedef struct {
    const Terrain *terrain;
    const BodyProxy *bodies;
    int32_t body_count;
    const GrassTread *treads;
    int32_t tread_count;
} GrassTouch;

/* After grass_step: moves the tufts out of the bodies, then treads on them. */
void grass_step_bodies(Grass *grass, const GrassTouch *touch, float dt_s);
/* Trodden grass rises and worn grass grows again, by the calendar: the awake ground every step,
 * after ground_step. */
void grass_step_trail(Grass *grass, const SimClock *clock);
/* the same for a tile that slept; the ground calls it (GroundLayer) */
void grass_trail_catch_up(void *grass, GroundRect tile, float elapsed_calendar_s);
#endif
