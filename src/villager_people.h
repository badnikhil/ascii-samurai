/* villager_people: how each kind of people is built and walks. */
#ifndef VILLAGER_PEOPLE_H
#define VILLAGER_PEOPLE_H
#include "villagers.h"

/* Men of the Edo time were 1.57 m tall, women 1.45 m (Hiramoto 1972, from their bones); an old man
 * has lost some of it. The masses are those of a body mass index of 21 and, for the load, a pole
 * with two full baskets of 13 kg each. A child is one of six or seven. Paces, steps and the lean
 * are taste, guided by how much the old and the laden slow down. */
typedef struct {
    float stature_m, mass_kg, load_kg;
    float radius_m;
    float shoulders, hips, girth; /* times hers */
    float pace_mps, run_mps, step;
    float lean, sink_m; /* tangent, forward; and how far the knees stay bent */
    float bow;          /* of BOW_RAD */
    float work_bow_rad, work_sink_m;
    float kicks; /* BodyBuild.kicks: his robe is long or short */
} VillagerPerson;
extern const VillagerPerson VILLAGER_PEOPLE[VILLAGER_KINDS];
#endif
