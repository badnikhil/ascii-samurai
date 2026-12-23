/* eye: how the light of the world looks to someone standing in it, so that a hundred million to
 * one in lux fits on a screen. Eyes adapt to a bright place in about a second and to a dark one in
 * about 20 (real eyes need many minutes); half of any change is made up at once. Even adapted,
 * less light looks darker, a day under clouds also duller, and below 3 lux colours fade until the
 * night is blue-grey. State of the picture, not of the sim: the scene steps it beside the camera.
 */
#ifndef EYE_H
#define EYE_H
#include "glr.h"
#include "night_mode.h"
#include "sky_light.h"
#include "view_kind.h"

typedef struct {
    float adapted_ln_lux; /* natural logarithm of the light the eye is used to */
} Eye;

Eye eye_used_to(const SkyLight *light); /* fully adapted: a start, not a change of light */
void eye_step(Eye *eye, const SkyLight *light, float dt_s);
/* Behind cells that are not CELL_SOLID is the sky in the side view, the ground in the top-down. */
GlrGrade eye_grade(const Eye *eye, const SkyLight *light, NightMode night, ViewKind view);
#endif
