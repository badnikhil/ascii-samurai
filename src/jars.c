#include "jars.h"

#include <math.h>

#include "fnv.h"
#include "hash.h"
#include "physics_constants.h"
#include "village_jars.h"

#define FULL_SHARE 0.92f /* of the height of a jar that is as full as it gets */
#define SPEED_LEFT 0.97f
#define BY_THE_WELL_M 5.5f
#define RICE_LIES 0.65f  /* tangent of the slope of a heap: 33 degrees; from memory */
#define TRODDEN_LIES 0.16f
#define COLUMN_SINKS_S 0.22f

/* those at the well are full of water; by the houses some are empty */
static Jar jar_of(const Village *village, int32_t prop, uint32_t seed) {
    const PlacedProp *placed = &village->props[prop];
    const float any = hash_unit(prop, 1, seed), much = lerpf(0.7f, 1, hash_unit(prop, 2, seed));
    Jar jar = { .prop = prop };
    if (placed->what == &VILLAGE_WATER_JAR) {
        const bool at_well =
            vec2_len(vec2_sub(placed->plot.at_m, village->well.at_m)) < BY_THE_WELL_M;
        jar.fill = at_well || any < 0.75f ? JAR_WATER : JAR_DRY;
        jar.litres = WATER_JAR_L * (at_well ? 1 : much);
    } else if (placed->what == &VILLAGE_RICE_JAR) {
        jar.fill = any < 0.75f ? JAR_RICE : JAR_DRY;
        jar.litres = RICE_JAR_L * much;
    } else {
        jar.fill = any < 0.7f ? JAR_SAKE : JAR_DRY;
        jar.litres = SAKE_JAR_L * much;
    }
    jar.litres *= jar.fill != JAR_DRY;
    return jar;
}

void jars_find(Jars *jars, const Village *village, uint32_t seed) {
    jars->is_known = true;
    for (int32_t i = 0; i < village->prop_count && jars->count < JARS_MAX; i++) {
        if (prop_is_jar(village->props[i].what)) {
            jars->all[jars->count++] = jar_of(village, i, seed);
        }
    }
}

Jar *jars_of_prop(Jars *jars, int32_t prop) {
    for (int32_t i = 0; i < jars->count; i++) {
        if (jars->all[i].prop == prop && !jars->all[i].is_broken) {
            return &jars->all[i];
        }
    }
    return NULL;
}

/* ponytail: as if the jar were as broad at every height; the shape's own integral if anyone
 * measures how a level falls */
float jar_level_m(const VillageProp *what, const Jar *jar) {
    const float full_l = what == &VILLAGE_WATER_JAR  ? WATER_JAR_L
                         : what == &VILLAGE_RICE_JAR ? RICE_JAR_L
                                                     : SAKE_JAR_L;
    return FULL_SHARE * what->tall_m * jar->litres / full_l;
}

float jar_jet_mps(const VillageProp *what, const Jar *jar, const JarHole *hole) {
    const bool is_wet = jar->fill == JAR_WATER || jar->fill == JAR_SAKE;
    const float head_m = is_wet ? jar_level_m(what, jar) - hole->up_m : 0;
    return head_m > 0 ? SPEED_LEFT * sqrtf(2 * GRAVITY_MPS2 * head_m) : 0;
}

Vec2 grain_heap_size_m(const GrainHeap *heap) {
    const float m3 = 0.001f * heap->litres;
    const float lies = lerpf(RICE_LIES, TRODDEN_LIES, heap->trodden);
    const float cone_m = cbrtf(3 * m3 / (PI_F * lies));
    const float sinks = 1 - expf(-heap->age_s / COLUMN_SINKS_S);
    const float foot_m = cone_m * lerpf(0.55f, 1, sinks);
    return (Vec2){ foot_m, 3 * m3 / (PI_F * foot_m * foot_m) };
}

void jars_tell(Jars *jars, JarKnock knock) {
    jars->knocks[jars->knocked++ % JAR_KNOCKS] = knock;
}

uint32_t jars_hash(uint32_t hash, const Jars *jars) {
    if (jars->knocked > 0) {
        for (int32_t i = 0; i < jars->count; i++) {
            hash = fnv1a_bytes(hash, &jars->all[i].litres, sizeof jars->all[i].litres);
        }
        hash = shards_hash(spill_hash(hash, &jars->spill), &jars->shards);
    }
    return hash;
}
