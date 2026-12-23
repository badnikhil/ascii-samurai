#include "surface.h"

/* dry loam: friction and restitution as in the ground-material table planned
 * for the soil module, rolling resistance of hard soil */
const SurfaceProps SURFACE_HARD_SOIL = { .friction = 0.65f,
                                         .restitution = 0.3f,
                                         .rolling_resistance = 0.02f };

static const uint8_t UNIFORM_MATERIAL_ID = 0;

SurfaceQuery surface_uniform(const SurfaceProps *props) {
    return (SurfaceQuery){ props, &UNIFORM_MATERIAL_ID, 1, 1, 0.0f };
}
