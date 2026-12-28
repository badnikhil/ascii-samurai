/* look_horse: the horse as the 3D picture shows it: where its pipes run in this picture; the marks
 * of its hooves in soft ground, each a letter pressed into it, its dust and its waves. */
#ifndef LOOK_HORSE_H
#define LOOK_HORSE_H
#include "horse_mesh.h"

struct LookFrom;
struct LookScene;
struct Sim;

typedef struct {
    SolidMesh form; /* owned; the card has it once */
    PipeWay pipes[HORSE_PIPES];
    bool is_seen, carries_her;
    Vec3 at; /* its place, from the picture's origin */
    float shows_legs; /* 0..1: running, so that the grass before its legs is drawn low */
    Vec3 nostrils, blows, mps; /* from the picture's origin; the way of its breath, unit; its speed */
    uint32_t step; /* of the last picture */
} LookHorse;

void look_horse_collect(struct LookScene *look, const struct LookFrom *from);
/* with the other letters that lie and fly about: part of look_blow_collect */
void look_horse_letters(struct LookScene *look, const struct Sim *sim);
#endif
