/* jars: the jars of clay of a village, and what is in them. A blow with enough energy breaks one
 * into shards (shards.h), and what it held comes out: water runs over the ground (spill.h), rice
 * falls into a heap, an empty one rings. An arrow goes into a full one and leaves a hole, out of
 * which it runs in a jet as fast as Torricelli says, until its level is down at the hole.
 * Where the blows come from is sim_jars.c. */
#ifndef JARS_H
#define JARS_H
#include "bodies.h"
#include "shards.h"
#include "spill.h"
#include "stones.h"
#include "village.h"

#define JARS_MAX 48
#define JAR_HOLES 4
#define JAR_HEAPS 6
#define JAR_KNOCKS 16
#define JAR_POURS 8
#define JAR_HOLE_M 0.011f /* TASTE: the arrow breaks out so much, half across; its shaft fills 4 mm */
#define JAR_BREAKS_J 5.0f /* less only knocks on it; estimated */

typedef enum { JAR_DRY, JAR_WATER, JAR_SAKE, JAR_RICE } JarFill;

typedef struct {
    Vec3 at, out; /* in the world; out: unit, level */
    float up_m;   /* over the bottom of the jar */
} JarHole;

typedef struct {
    int32_t prop; /* of Village.props */
    JarFill fill;
    float litres;
    JarHole holes[JAR_HOLES];
    int32_t hole_count;
    int32_t falls_in; /* steps until it breaks, for what it stood on is gone; 0: it stands */
    bool is_broken;
} Jar;

typedef struct { /* rice on the ground */
    Vec3 at;
    float litres, age_s;
    float trodden; /* 0 as it fell .. 1 flat */
} GrainHeap;

typedef struct { /* water on its way out of a jar that broke */
    Vec2 at;
    float litres;
} JarPour;

typedef enum {
    JAR_BREAKS,  /* hard: joules; litres: what comes out */
    JAR_KNOCKED, /* it held */
    JAR_PIERCED  /* by an arrow */
} JarKnockKind;

typedef struct { /* for the sound and the picture */
    JarKnockKind kind;
    JarFill fill;
    int32_t prop;
    Vec3 at, way; /* in the world; way: unit, of the blow */
    float hard, litres;
    int32_t steps; /* since then */
} JarKnock;

typedef struct Jars { /* zeroed: the first step looks for them in the village */
    Jar all[JARS_MAX];
    int32_t count;
    bool is_known;
    uint32_t knocked; /* so many so far: the last is knocks[(knocked - 1) % JAR_KNOCKS] */
    JarKnock knocks[JAR_KNOCKS];
    JarPour pours[JAR_POURS];
    uint32_t poured;
    GrainHeap heaps[JAR_HEAPS];
    uint32_t heaped;
    Vec3 stones_mps[STONES_MAX]; /* of the thrown stones, a step ago, */
    Vec2 her_mps;                /* and of her: what stopped her took that */
    Shards shards;
    Spill spill;
} Jars;

void jars_find(Jars *jars, const Village *village, uint32_t seed);
/* the jar that is this prop, whole; NULL: it is none, or broken */
Jar *jars_of_prop(Jars *jars, int32_t prop);
/* how high it stands in the jar, over its bottom */
float jar_level_m(const VillageProp *what, const Jar *jar);
/* how fast it leaves a hole now, m/s; 0: the level is under it. Torricelli: sqrt(2 g h), less 3 %
 * for the friction in the hole */
float jar_jet_mps(const VillageProp *what, const Jar *jar, const JarHole *hole);
/* how far from the middle of a heap its foot is, and how high it is there: a column that sinks to
 * a cone as steep as rice lies, and flatter where feet have been in it */
Vec2 grain_heap_size_m(const GrainHeap *heap);
void jars_tell(Jars *jars, JarKnock knock);
uint32_t jars_hash(uint32_t hash, const Jars *jars); /* `hash` itself while nothing happened */

static inline int32_t jars_heaps(const Jars *jars) {
    return jars->heaped < JAR_HEAPS ? (int32_t)jars->heaped : JAR_HEAPS;
}
#endif
