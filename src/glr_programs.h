/* glr_programs: the shaders of the 3D picture (assets/look) as programs of the card, the units
 * their samplers read, and the numbers of our headers that they know by the same names. */
#ifndef GLR_PROGRAMS_H
#define GLR_PROGRAMS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "glr_gl.h"

#define FRAME_BINDING 0 /* of the uniform blocks */
#define BONES_BINDING 2
#define BONES_BEFORE_BINDING 4 /* 3 belongs to glr_deer.c, 5 to glr_horse.c */
#define SCREENS_BINDING 6 /* glr_village.c */
#define TILE_PX 32 /* a square of the picture: lens.glsl, motion.glsl */
#define FIRST_UNIT 24 /* the flat views keep theirs, below */

typedef enum {
    UNIT_CLOUDS,
    UNIT_GLYPHS,
    UNIT_HEIGHT,
    UNIT_TUFT_MAP,
    UNIT_TUFT_NEAR,
    UNIT_LEAN,
    UNIT_WIND,
    UNIT_SHADOW_NEAR,
    UNIT_SHADOW_FAR,
    UNIT_NEAR_DEEP, /* the same two maps, for whoever asks how far off it is that throws */
    UNIT_FAR_DEEP,
    UNIT_PICTURE,
    UNIT_GLOW,
    UNIT_CELLS,
    UNIT_HER_LIGHT,
    UNIT_HER_FORM,
    UNIT_GROUND,
    UNIT_WATER,
    UNIT_GRAIN,
    UNIT_ROUGH,
    UNIT_STREWN,
    UNIT_TOPS,
    UNIT_RAIN_ON_LAND,
    UNIT_FLY_LIGHT,
    UNIT_FALLEN,
    UNIT_DEPTH,
    UNIT_SQUARES,
    UNIT_SHELTER,
    UNIT_SKY_SHADE,
    UNIT_SKY,
    UNIT_RINGS,
    UNIT_YARDS,
    UNIT_BOUNCE, /* these two: glr_bounce.c */
    UNIT_LIGHT_GRID,
    UNIT_COUNT,
    UNIT_LAMPS = UNIT_COUNT,   /* glr_lamps.c has it and the one after it */
    UNIT_FALL = UNIT_LAMPS + 2 /* glr_fall.c these two */
} LookUnit;

typedef enum {
    PROGRAM_MESH,
    PROGRAM_MESH_SHADOW, /* PERF: a program that only leaves a depth takes half the time */
    PROGRAM_HER_UNDER,
    PROGRAM_HER_UNDER_WHOLE, /* these two are the same without holes: see glr_people.c */
    PROGRAM_HER,
    PROGRAM_HER_WHOLE,
    PROGRAM_HER_THROUGH, /* where something hides her */
    PROGRAM_HER_COVER,   /* how much of her that is */
    PROGRAM_THINGS,
    PROGRAM_LAND,
    PROGRAM_LAND_SHADOW,
    PROGRAM_WILD_LAND,
    PROGRAM_PLAIN_LAND, /* all of these by the same shader: see look_squares.h */
    PROGRAM_BANK_LAND,
    PROGRAM_CRACKED_LAND, /* in any weather */
    PROGRAM_OPEN_WATER,   /* so is this */
    PROGRAM_PLAIN_LAND_IN_RAIN,
    PROGRAM_BANK_LAND_IN_RAIN,
    PROGRAM_LAND_IN_RAIN, /* these three: when the ground is wet */
    PROGRAM_LAND_IN_SNOW, /* all of them, when snow lies */
    PROGRAM_SNOWFALL,
    PROGRAM_SNOW_LUMP,
    PROGRAM_FOOTPRINTS,
    PROGRAM_SEA,
    PROGRAM_SKY,
    PROGRAM_POND,
    PROGRAM_GRASS,
    PROGRAM_SEEDS,
    PROGRAM_RAIN,
    PROGRAM_KOI,
    PROGRAM_FIREFLIES,
    PROGRAM_BLOW,
    PROGRAM_BLOW_STILL, /* for the motion blur: earth and grass that fly draw no streak */
    PROGRAM_BAMBOO,
    PROGRAM_TREE_BODY, /* near ones, with ragged rims */
    PROGRAM_TREE_FAR,
    PROGRAM_TREE_SHADOW,
    PROGRAM_TREE_SIGNS,
    PROGRAM_REEDS,
    PROGRAM_BAMBOO_CUT, /* stumps and what fell from them */
    PROGRAM_RINGS,
    PROGRAM_RINGS_DROP,
    PROGRAM_SKY_SHADE,
    PROGRAM_CORNERS_COPY, /* these three: glr_corners.c */
    PROGRAM_CORNERS_FIND,
    PROGRAM_CORNERS,
    PROGRAM_RAYS_TRACE, /* these two: glr_rays.c */
    PROGRAM_RAYS,
    PROGRAM_BOUNCE_GRID, /* these three: glr_bounce.c */
    PROGRAM_BOUNCE_GATHER,
    PROGRAM_BOUNCE_SMOOTH,
    PROGRAM_MIST_MARCH, /* these three: glr_mist.c */
    PROGRAM_MIST_SMOOTH,
    PROGRAM_MIST,
    PROGRAM_GLOW,
    PROGRAM_DEVELOP,
    PROGRAM_HER_SPEED, /* these four: glr_motion.c */
    PROGRAM_MOTION_SPEED,
    PROGRAM_MOTION_FASTEST,
    PROGRAM_MOTION,
    PROGRAM_LENS_MEASURE, /* these four: glr_lens.c */
    PROGRAM_LENS_NEAREST,
    PROGRAM_LENS_SPREAD,
    PROGRAM_LENS,
    PROGRAM_OVERLAY,
    PROGRAM_CLIPPINGS,
    PROGRAM_LEAVES,
    PROGRAM_STREWN,
    PROGRAM_VILLAGE,
    PROGRAM_VILLAGE_SHADOW,
    PROGRAM_SMOKE,
    PROGRAM_LAMP_SHADOW,
    PROGRAM_LAMP_SHADOW_VILLAGE,
    PROGRAM_LAMP_GROUND,
    PROGRAM_LETTER_LAMPS,
    PROGRAM_FALL_ROCK,
    PROGRAM_FALL_LEAF,
    PROGRAM_FALL_BASIN,
    PROGRAM_FALL_STREAM,
    PROGRAM_FALL_SHEET,
    PROGRAM_FALL_WATER,
    PROGRAM_FALL_POOL,
    PROGRAM_FALL_MIST,
    PROGRAM_DEER,
    PROGRAM_DEER_SHADOW,
    PROGRAM_FOWL,
    PROGRAM_FOWL_SHADOW,
    PROGRAM_SKIM,
    PROGRAM_FIRE_STEP, /* these two: glr_fire.c */
    PROGRAM_FIRE,
    PROGRAM_FIREWORKS,
    PROGRAM_HANGING,
    PROGRAM_HORSE,
    PROGRAM_HORSE_SHADOW,
    PROGRAM_HORSE_STILL, /* for the motion blur: where it is seen */
    PROGRAM_COUNT
} ProgramId;

typedef enum { PASS_PICTURE, PASS_SHADOW_NEAR, PASS_SHADOW_FAR, PASS_OUTLINE } LookPass;

/* defined: what all shaders know besides, lines of GLSL. frame_bytes: the size of the block Frame
 * as C has it. False with a message; what was made then goes with glr_programs_shutdown. */
MUST_CHECK bool glr_programs_init(const char *defined, size_t frame_bytes);
void glr_programs_shutdown(void);
GLuint glr_program(ProgramId id);
void glr_program_use(ProgramId id, LookPass pass);
GLint glr_program_place(ProgramId id, const char *name); /* of a uniform */
void glr_programs_mirror(bool is_on); /* from now on these draw what the water shows */
#endif
