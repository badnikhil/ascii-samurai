/* look_flames: where flames stand on things that burn: on wood, on houses, and on cloth that hangs
 * near her. The spots of
 * look_grass_fire.h give each of them its fire. */
#ifndef LOOK_FLAMES_H
#define LOOK_FLAMES_H
#include <stdbool.h>

#include "vec.h"

struct LookScene;
struct Sim;

#define LOOK_FLAMES_MAX 320

typedef struct {
    uint32_t who; /* the same number for the same flame in each picture, never 0 */
    Vec3 foot_m;  /* in the world */
    float long_m; /* when it burns best; below 0: only steam rises there, less towards 0 */
    float burns;  /* and how much it does, 0..1 */
    float wide_m; /* its tongues stand so far from its middle */
    bool of_house; /* of a large fire: its light goes far */
} LookFlame;

/* returns how many */
int32_t look_flames_gather(const struct LookScene *look, const struct Sim *sim,
                           LookFlame out[LOOK_FLAMES_MAX]);
#endif
