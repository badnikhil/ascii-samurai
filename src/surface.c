#include "surface.h"

/* dry loam: friction and restitution as in the ground-material table planned
 * for the soil module, rolling resistance of hard soil */
const SurfaceProps SURFACE_HARD_SOIL = { .friction = 0.65f,
                                         .restitution = 0.3f,
                                         .rolling_resistance = 0.02f };

/* a smooth stone would roll 45 m on hard soil; short grass stops it in about 10 */
const SurfaceProps SURFACE_SHORT_GRASS = { .friction = 0.65f,
                                           .restitution = 0.3f,
                                           .rolling_resistance = 0.08f };

/* friction of dry wood on stone, 0.4 when it slides. No measurement of a stone against a trunk
 * found: 0.5 lies between a cricket ball (0.35) and stone on stone */
const SurfaceProps SURFACE_WOOD = { .friction = 0.4f,
                                    .restitution = 0.5f,
                                    .rolling_resistance = 0.02f };

/* granite, as the thrown stones are (stones.c) */
const SurfaceProps SURFACE_STONE = { .friction = 0.65f,
                                     .restitution = 0.83f,
                                     .rolling_resistance = 0.02f };

static const uint8_t UNIFORM_MATERIAL_ID = 0;

SurfaceQuery surface_uniform(const SurfaceProps *props) {
    return (SurfaceQuery){ props, &UNIFORM_MATERIAL_ID, 1, 1, 0.0f };
}
