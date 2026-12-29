/* horse: one horse of the small sturdy kind of old Japan, saddled. By itself it grazes, looks up at
 * what it hears, drinks and shifts its weight; lightning and a sword swung beside it send it off. It
 * gets used to whoever is quiet near it, and then comes when she whistles and lets her mount.
 * Ridden, it takes a way and a pace from her (HorseRein) and goes there as a horse can: a turn is an
 * arc, the wider the faster; a stop takes strides; before a cliff, a trunk or deep water it goes
 * aside or stands, and what is low it leaps over (horse_jump.h). */
#ifndef HORSE_H
#define HORSE_H
#include <stdbool.h>
#include <stdint.h>

#include "biomes.h"
#include "bodies.h"
#include "flames.h"
#include "grass_bodies.h"
#include "hero_motion.h"
#include "horse_gait.h"
#include "horse_jump.h"
#include "horse_way.h"
#include "rng.h"
#include "steering.h"
#include "world.h"

#define HORSE_BALLS 3 /* chest, belly and haunches, for what flies against it */
#define HORSE_TRUSTS 0.35f /* from here on it comes, and she may mount */

typedef enum {
    HORSE_GRAZES,
    HORSE_LISTENS, /* head up, ears to whatever there is */
    HORSE_WANDERS, /* to its next place */
    HORSE_DRINKS,
    HORSE_SHIES, /* away from what frightened it, then it looks back */
    HORSE_COMES, /* she has whistled */
    HORSE_WAITS, /* beside her, or while she mounts */
    HORSE_PARADES, /* a scene shows its paces */
    HORSE_RIDDEN
} HorseMood;

typedef struct { /* what she asks of it from the saddle */
    int32_t pace; /* 0 stand, 1 + HorsePace */
    float way_rad;
} HorseRein;

typedef struct {
    bool is_there; /* false until a scene settles it */
    Rng rng;
    Entity body;
    Stepper walker;
    HorsePace pace;
    bool leads_left;
    HorseMood mood;
    float mood_s, until_s;
    float trust; /* 0..1 */
    float alarm; /* 0 .. 1: it is off */
    Vec2 feared_m; /* what it looks at: the danger, or she */
    Vec2 home_m, goal_m;
    HorseWay way; /* to her who whistled */
    float barred_s; /* so long it has stood on that way */
    bool has_water;
    Vec2 drink_m;
    float drink_rad, water_m;
    float look_rad;
    HorseRein rein;
    HorseJump jump;
    int32_t calls; /* so many times it has neighed */
    int32_t snorts;
    HorseGait gait;
    Vec3 reins[2], reins_prev[2]; /* the ends of the left and the right one: in her hands, or over the saddle */
    bool was_down[HOOF_COUNT]; /* its hooves, in the step before */
    BodyId balls[HORSE_BALLS];
} Horse;

typedef struct { /* what a step reads of the rest of the world; borrowed */
    MappedLand land;
    const Colliders *colliders;
    Flames flames; /* with no grass: there are none */
    const Entity *her; /* NULL: nobody is there */
    bool she_cuts;
    Vec2 wind_mps;
    float dt_s;
} HorseSurroundings;

void horse_init(Horse *horse, uint32_t seed); /* none */
void horse_settle(Horse *horse, Bodies *bodies, MappedLand land, Vec2 home_m, float heading_rad);
/* It notices, decides and moves. Before bodies_step. */
void horse_step(Horse *horse, Bodies *bodies, const HorseSurroundings *around);
/* it goes from here to there at that pace, and is free again */
void horse_show(Horse *horse, MappedLand land, Vec2 from_m, Vec2 to_m, HorsePace pace);
void horse_change_to(Horse *horse, HorseMood mood);
void horse_whistled(Horse *horse, Vec2 from_m);
void horse_frighten(Horse *horse, Vec2 from_m);
void horse_keep_out(const Horse *horse, Entity *walker); /* whoever walks into it */
uint32_t horse_hash(uint32_t hash, const Horse *horse); /* unchanged without one */

/* its legs and the hooves that are down, for grass_step_bodies; how many of each */
int32_t horse_legs_in_grass(const Horse *horse, BodyProxy out_legs[HOOF_COUNT]);
int32_t horse_treads(const Horse *horse, GrassTread out_treads[HOOF_COUNT]);

/* between the files of the horse */
void horse_mind_step(Horse *horse, const HorseSurroundings *around);
HorseBearing horse_bearing_of(const Horse *horse);
void horse_go(Horse *horse, const HorseSurroundings *around);
/* could it go there in a straight line? */
bool horse_can_go(const Horse *horse, const HorseSurroundings *around, Vec2 to_m);
#define HORSE_WADES_FAST_M 0.20f /* in deeper water it falls back to a walk */
float horse_water_over(const HorseSurroundings *around, Vec2 at); /* how deep; 0 or less: dry */
/* The first low or high thing, or stream, across that way (a unit vector); false: none. */
bool horse_find_hurdle(const Horse *horse, const HorseSurroundings *around, Vec2 along,
                       float within_m, HorseHurdle *out);
/* what it makes of that, once in each step; and then a step of its flight */
void horse_jump_look(Horse *horse, const HorseSurroundings *around, float within_m);
void horse_jump_fly(Horse *horse, const HorseSurroundings *around);

static inline Vec2 horse_at(const Horse *horse) {
    return (Vec2){ horse->body.pos.x, horse->body.pos.y };
}
#endif
