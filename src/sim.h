/* sim: the composition root of the simulation. One Sim owns the state of every
 * system, and sim_step calls the systems in one fixed, explicit order: that
 * list is the record of which system reads which. A system never sees the Sim;
 * sim.c hands each one only what it reads, as const. The sim knows no view and
 * no camera, so sim_hash is the same in both views and at every zoom.
 *
 * A new system adds one line to each list in sim.c (init, shutdown, step, hash)
 * and one field here. */
#ifndef SIM_H
#define SIM_H
#include <stdbool.h>
#include <stdint.h>

#include "clock.h"
#include "must_check.h"
#include "platform.h"
#include "terrain.h"
#include "world.h"

#define SIM_NO_HERO (-1)
/* the stand-in ground: 127 m square, flat until a scene shapes it */
#define SIM_TERRAIN_POSTS_X 128
#define SIM_TERRAIN_POSTS_Y 128

/* What the sim is started with. A setting a system needs is one more field here. */
typedef struct {
    uint32_t seed; /* the one seed all randomness in the sim derives from */
} SimConfig;

/* Systems hold pointers to their collaborators inside the Sim (the world borrows the terrain), so
 * a Sim stays where sim_init found it: never copy or move one. */
typedef struct {
    uint32_t seed;
    Terrain terrain; /* owned: allocated by sim_init, freed by sim_shutdown */
    SimClock clock;
    int32_t hero_entity; /* index in world.ents of the body the input drives, or SIM_NO_HERO */
    World world;
} Sim;

/* Flat ground and no bodies at step 0. All memory the sim ever uses is obtained here; after a
 * false return the Sim is zeroed and nothing is held. */
MUST_CHECK bool sim_init(Sim *sim, const SimConfig *config);
/* sim_init on ground of another size (a small one keeps a test fast); false for a size that
 * terrain_init refuses */
MUST_CHECK bool sim_init_with_terrain(Sim *sim, const SimConfig *config, int32_t posts_x,
                                      int32_t posts_y);
void sim_shutdown(Sim *sim); /* safe after a failed sim_init and when called twice */
void sim_set_hero(Sim *sim, int32_t entity); /* an index that is no entity means no hero */
void sim_step(Sim *sim, const Input *in);    /* one fixed step of SIM_DT_S */

uint32_t sim_hash(const Sim *sim); /* over all sim state; never depends on the view or the camera */
uint32_t sim_seed(const Sim *sim);
uint32_t sim_step_count(const Sim *sim);
double sim_time_s(const Sim *sim);         /* simulated real seconds since sim_init */
const SimClock *sim_clock(const Sim *sim); /* for the calendar: time of day, day, season, year */
#endif
