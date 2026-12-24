/* villagers: the people of the island. An old man with a stick, a woman with a basket on her back
 * and a farmer with a carrying pole stand, look about, work a little and walk along the paths. They
 * walk as she does (hero_gait) on bodies of their own, make room, turn their heads to her, bow when
 * she bows and step back when the sword is out.
 *
 * In the pool of bodies each is a capsule that is carried, as she is: whoever runs into one gives
 * and gets the push that their masses ask for, and he stumbles until his feet have caught it.
 * Nobody can be hurt: the blade passes by whatever is carried.
 *
 * Far from her they sleep; when she comes back the time is made up for in one go. */
#ifndef VILLAGERS_H
#define VILLAGERS_H
#include <stdbool.h>
#include <stdint.h>

#include "bodies.h"
#include "hero_bow.h"
#include "hero_gait.h"
#include "rng.h"
#include "world.h"

#define VILLAGERS_MAX 12
#define VILLAGER_BASKETS 2 /* at the ends of the farmer's pole */

typedef enum { VILLAGER_ELDER, VILLAGER_WOMAN, VILLAGER_FARMER, VILLAGER_KINDS } VillagerKind;

typedef enum {
    VILLAGER_STANDS, /* and looks about */
    VILLAGER_WORKS,
    VILLAGER_WALKS,
    VILLAGER_BACKS_OFF, /* from the drawn sword */
    VILLAGER_STUMBLES
} VillagerDoes;

typedef struct {
    const Vec2 *points; /* borrowed for as long as he lives: of Biomes, or a scene's own */
    int32_t count;      /* 0: he stays where he is */
} VillagerPath;

typedef struct {
    VillagerKind kind;
    Vec2 at_m;
    float heading_rad;
    VillagerPath path;
} VillagerSpawn;

typedef struct {                           /* what he has in his hands; see villager_load.c */
    Vec3 grip, foot, prev_grip, prev_foot; /* of the stick, or the ends of the pole, front first */
    Vec3 lifted;                           /* where the stick left the ground */
    float swing;                           /* 0 it stands .. 1 it comes down */
    Vec3 basket[VILLAGER_BASKETS], prev_basket[VILLAGER_BASKETS]; /* the knot over each */
} VillagerLoad;

typedef struct { /* never copy one: the gait points to the build */
    VillagerKind kind;
    BodyBuild build;
    Entity body, set_out; /* as he began the step */
    BodyId id;
    HeroGait gait;
    VillagerLoad load;
    VillagerPath path;
    int32_t next, along; /* the point he walks to, and +1 or -1 */
    VillagerDoes does;
    float left_s;      /* until he does something else */
    float look_left_s; /* until he looks elsewhere */
    float look_rad;    /* from straight ahead */
    Vec2 vel_mps, accel_mps2;
    float heading_rad, facing_rad, turn_radps;
    HeroBow bow;
    float answer_s; /* until he bows back; below 0 he does not */
    float stoop;    /* 0 .. 1 of the way down to his work */
    bool sleeps;
    float slept_s;
} Villager;

typedef struct {
    Villager all[VILLAGERS_MAX];
    int32_t count;
    Rng rng;
} Villagers;

typedef struct { /* what they see of her */
    Vec3 pos;
    bool is_there, armed;
    bool bows; /* is on her way down */
} HerSigns;

typedef struct { /* borrowed for a step */
    EntitySurroundings ground;
    Bodies *bodies;
    HerSigns her;
    float dt_s;
} VillagersAround;

void villagers_init(Villagers *v, uint32_t seed);
/* false when there are VILLAGERS_MAX already or the pool is full */
bool villagers_add(Villagers *v, const VillagerSpawn *spawn, const VillagersAround *around);
/* the three parts of a step: they decide and go, before bodies_step; what they met pushed them,
 * after it; then their limbs follow */
void villagers_walk(Villagers *v, const VillagersAround *around);
void villagers_feel(Villagers *v, const VillagersAround *around);
void villagers_pose(Villagers *v, const VillagersAround *around);
uint32_t villagers_hash(const Villagers *v);

float villager_mass_kg(VillagerKind kind); /* with what he carries */
#endif
