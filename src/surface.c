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

/* Fired clay slides on earth and on itself at about 0.5, and hardly bounces: it breaks first. The
 * edge is not what goes through it: the first touch breaks the jar, and jars.c takes the energy of
 * that from the blade. The little that is asked here only lets the blade in. */
const SurfaceProps SURFACE_CLAY = {
    .friction = 0.5f, .restitution = 0.2f, .rolling_resistance = 0.02f, .cut_j_per_m2 = 20
};

/* It gives way and hardly throws a stone back (estimated). To a blade it is next to nothing here:
 * the bars and the frame are paid for one by one in sim_screens.c. */
const SurfaceProps SURFACE_PAPER = {
    .friction = 0.5f, .restitution = 0.05f, .rolling_resistance = 0.02f, .cut_j_per_m2 = 1
};

/* Tearing pine of 500 kg/m^3 apart takes 1.1 kJ/m^2, and heavier wood more: taken as in proportion
 * to its density. A blade is a wedge as well: both sides of the cut press on it, all the way in.
 * So much of it that 5 cm of wood double the energy is CHOSEN, so that one good blow (150 J at the
 * most) parts a signboard for 74 J. */
#define PINE_TEARS_J_PER_M2 1.1e3f
#define PINE_KG_PER_M3 500.0f
#define WEDGE_DOUBLES_M 0.05f

SurfaceProps surface_of_timber(const Timber *timber) {
    SurfaceProps wood = SURFACE_WOOD;
    wood.cut_j_per_m2 = timber->share * PINE_TEARS_J_PER_M2 *
                        (timber->kg_per_m3 / PINE_KG_PER_M3) *
                        (1 + timber->thick_m / WEDGE_DOUBLES_M);
    return wood;
}

static const uint8_t UNIFORM_MATERIAL_ID = 0;

SurfaceQuery surface_uniform(const SurfaceProps *props) {
    return (SurfaceQuery){ props, &UNIFORM_MATERIAL_ID, 1, 1, 0.0f };
}
