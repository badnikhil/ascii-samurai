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
 * found: 0.5 lies between a cricket ball (0.35) and stone on stone. Cutting across the grain with a
 * blow: 17 to 29 kJ/m^2 for rice stems, 83 to 121 for the hard ones of miscanthus; for a trunk none
 * found, and a saw, which takes thin chips, needs 1 to 3. With 25 a post of 16 cm needs 500 J. */
const SurfaceProps SURFACE_WOOD = {
    .friction = 0.4f, .restitution = 0.5f, .rolling_resistance = 0.02f, .cut_j_per_m2 = 25e3f
};

/* A tube whose wall is a tenth of its thickness is 0.36 of a full round. No measurement of a sword
 * in a living culm was found. Tearing wood apart takes 1 to 3 kJ/m^2, and the blunt knives of
 * machines need 17 to 121 for stems; a razor lies between. 8 kJ/m^2 of wall is CHOSEN there, so
 * that a good blow goes through three or four culms of 10 cm (23 J each when cut level). The
 * smooth skin is more slippery than wood. */
const SurfaceProps SURFACE_BAMBOO = {
    .friction = 0.3f, .restitution = 0.5f, .rolling_resistance = 0.02f, .cut_j_per_m2 = 0.36f * 8e3f
};

/* granite, as the thrown stones are (stones.c) */
const SurfaceProps SURFACE_STONE = { .friction = 0.65f,
                                     .restitution = 0.83f,
                                     .rolling_resistance = 0.02f };

/* Tearing pine apart takes 1.1 kJ/m^2. A blade that goes in as a wedge and splits a thin board of
 * cedar needs little more: CHOSEN, so that one good blow parts a signboard. */
#define BOARDS_CUT_J_PER_M2 1.5e3f

SurfaceProps surface_of_boards(float wood) {
    SurfaceProps boards = SURFACE_WOOD;
    boards.cut_j_per_m2 = wood * BOARDS_CUT_J_PER_M2;
    return boards;
}

static const uint8_t UNIFORM_MATERIAL_ID = 0;

SurfaceQuery surface_uniform(const SurfaceProps *props) {
    return (SurfaceQuery){ props, &UNIFORM_MATERIAL_ID, 1, 1, 0.0f };
}
