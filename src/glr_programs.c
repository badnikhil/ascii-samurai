#include "glr_programs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "glr_bounce.h"
#include "glr_fire.h"
#include "glr_frame.h"
#include "glr_lamps.h"
#include "glr_rings.h"
#include "glr_sky_shade.h"
#include "glr_textures.h"
#include "hero_mesh.h"
#include "leaves.h"
#include "screens.h"
#include "look_grain.h"
#include "look_scene.h"
#include "look_squares.h"

#define SHADER_CHARS 40000
#define PATH_CHARS 64

/* numbers of the headers that the shaders use too, by the same names */
#define SHARED(name) "#define " #name " " GLSL_INT(name) "\n"
/* clang-format off */
#define SHARED_NUMBERS                                                                             \
    SHARED(CLOUD_ROUND_M) SHARED(CLOUD_SHADE) SHARED(CLOUD_SOFT) SHARED(CLOUD_BASE_M)              \
    SHARED(CLOUD_LOWEST_THROW)                                                                     \
    SHARED(LOOK_SPHERES) SHARED(LOOK_GUST_BINS) SHARED(LOOK_LAMPS) SHARED(LOOK_FRONT_M)            \
    SHARED(LOOK_SEED_BOX_M) SHARED(LOOK_LEAN_MAX_RAD) SHARED(ORBIT_NEAR_M)                         \
    SHARED(LAMPS_SHINING) SHARED(LAMPS_WITH_SHADOW) SHARED(LAMP_REACH_M)                           \
    SHARED(LAMP_REACHES_ON) SHARED(LAMP_FARTHEST_M)                                                    \
    SHARED(FACE_SQUARE_M) SHARED(PLEAT_STEEP) SHARED(FORMS_MAX)                                    \
    SHARED(LOOK_DEEP_M) SHARED(LOOK_FAST_MPS) SHARED(GRAIN_TEXELS) SHARED(LOOK_YARDS_CART_M)       \
    SHARED(TREE_BLOOM_CASTS_FROM) SHARED(LEAF_HALF) SHARED(LEAF_FREE) SHARED(LEAF_STIRRED)         \
    SHARED(LEAF_AFLOAT) SHARED(LEAF_TO_LENS)                                                       \
    SHARED(STREWN_TEXELS) SHARED(STREWN_CELLS) SHARED(COMBED_LAYER) SHARED(LOOK_WATER_MM)          \
    SHARED(KOI_ROCKS) SHARED(LAND_PLAIN) SHARED(LAND_BANK) SHARED(LAND_WILD)                    \
    SHARED(LAND_CRACKED) SHARED(LAND_OPEN) SHARED(LOOK_SQUARE_M) SHARED(QUALITY_BLUR) SHARED(QUALITY_TRACED)         \
    SHARED(QUALITY_FAR) SHARED(QUALITY_SMALL) SHARED(ORBIT_HALF_VIEW) SHARED(ORBIT_FAR_M)          \
    SHARED(SKY_SHADE_DEEP_M) SHARED(SHADOW_DEEP_M) SHARED(RINGS_TEXELS)          \
    SHARED(ROOF_SLABS) SHARED(RINGS_TEXEL_M) SHARED(RINGS_M) SHARED(TILE_PX) SHARED(FIRES_SHOWN) SHARED(FIRE_BURSTS) \
    SHARED(FIRE_SMOKE) SHARED(FIRE_FLAME) SHARED(FIRE_EMBER) SHARED(FIRE_SPARK)                    \
    SHARED(FIRE_PARTICLES) SHARED(GRASS_SPOTS) SHARED(GRASS_SMOKE) SHARED(GRASS_FLAME) SHARED(GRASS_EMBER) \
    SHARED(GRASS_FAR_M) SHARED(GRASS_FAR_SAVES) SHARED(GRASS_FADES)                                \
    SHARED(SCREENS_MAX) SHARED(SCREEN_TEARS) SHARED(SCREEN_PANES_X) SHARED(SCREEN_PANES_Y)      \
    "#define SCREEN_BAR_WIDE_M 0.036\n"                                                          \
    SHARED(FIREWORKS_KEPT) SHARED(FIREWORK_FLOWN_STEPS) SHARED(FIREWORK_SMOKE_S) SHARED(FIREWORK_LAST_STAR) \
    SHARED(BOUNCE_CELLS) SHARED(BOUNCE_LAYERS) SHARED(BOUNCE_CELL_M)                             \
    "#define STREWN_TALL 1.375\n#define COMBED_M 8.0\n"
/* clang-format on */

/* clang-format off */
static const char *const SAMPLERS[UNIT_COUNT] = {
    [UNIT_CLOUDS] = "uClouds",
    [UNIT_GLYPHS] = "uGlyphs",
    [UNIT_HEIGHT] = "uHeight",
    [UNIT_TUFT_MAP] = "uTuftMap",
    [UNIT_TUFT_NEAR] = "uTuftNear",
    [UNIT_LEAN] = "uLean",
    [UNIT_WIND] = "uWind",
    [UNIT_SHADOW_NEAR] = "uShadowNear",
    [UNIT_SHADOW_FAR] = "uShadowFar",
    [UNIT_NEAR_DEEP] = "uNearDeep",
    [UNIT_FAR_DEEP] = "uFarDeep",
    [UNIT_PICTURE] = "uPicture",
    [UNIT_GLOW] = "uGlow",
    [UNIT_CELLS] = "uCells",
    [UNIT_HER_LIGHT] = "uHerLight",
    [UNIT_HER_FORM] = "uHerForm",
    [UNIT_GROUND] = "uGround",
    [UNIT_WATER] = "uWater",
    [UNIT_GRAIN] = "uGrain",
    [UNIT_ROUGH] = "uRough",
    [UNIT_STREWN] = "uStrewn",
    [UNIT_TOPS] = "uTops",
    [UNIT_RAIN_ON_LAND] = "uRainOnLand",
    [UNIT_FLY_LIGHT] = "uFlyLight",
    [UNIT_FALLEN] = "uFallen",
    [UNIT_DEPTH] = "uDepth",
    [UNIT_SQUARES] = "uSquares",
    [UNIT_SHELTER] = "uShelter",
    [UNIT_SKY_SHADE] = "uSkyShade",
    [UNIT_SKY] = "uSky",
    [UNIT_RINGS] = "uWaves",
    [UNIT_YARDS] = "uYards",
    [UNIT_BOUNCE] = "uBounce",
    [UNIT_LIGHT_GRID] = "uLightGrid",
};
/* clang-format on */
/* clang-format off */
static const char *const PROGRAMS[PROGRAM_COUNT] = {
    [PROGRAM_MESH] = "mesh",
    [PROGRAM_MESH_SHADOW] = "mesh",
    [PROGRAM_HER_UNDER] = "her_under",
    [PROGRAM_HER_UNDER_WHOLE] = "her_under",
    [PROGRAM_HER] = "her",
    [PROGRAM_HER_WHOLE] = "her",
    [PROGRAM_HER_THROUGH] = "her",
    [PROGRAM_HER_COVER] = "her_cover",
    [PROGRAM_THINGS] = "things",
    [PROGRAM_LAND] = "land",
    [PROGRAM_LAND_SHADOW] = "land",
    [PROGRAM_WILD_LAND] = "wild_land",
    [PROGRAM_PLAIN_LAND] = "wild_land",
    [PROGRAM_BANK_LAND] = "wild_land",
    [PROGRAM_CRACKED_LAND] = "wild_land",
    [PROGRAM_OPEN_WATER] = "wild_land",
    [PROGRAM_PLAIN_LAND_IN_RAIN] = "wild_land",
    [PROGRAM_BANK_LAND_IN_RAIN] = "wild_land",
    [PROGRAM_LAND_IN_RAIN] = "wild_land",
    [PROGRAM_LAND_IN_SNOW] = "wild_land",
    [PROGRAM_SNOWFALL] = "snowfall",
    [PROGRAM_SNOW_LUMP] = "snow_lump",
    [PROGRAM_FOOTPRINTS] = "footprints",
    [PROGRAM_SEA] = "sea",
    [PROGRAM_SKY] = "sky",
    [PROGRAM_POND] = "pond",
    [PROGRAM_GRASS] = "grass",
    [PROGRAM_SEEDS] = "seeds",
    [PROGRAM_RAIN] = "rain",
    [PROGRAM_KOI] = "koi",
    [PROGRAM_FIREFLIES] = "fireflies",
    [PROGRAM_BLOW] = "blow",
    [PROGRAM_BLOW_STILL] = "blow",
    [PROGRAM_BAMBOO] = "bamboo",
    [PROGRAM_TREE_BODY] = "tree_body",
    [PROGRAM_TREE_FAR] = "tree_body",
    [PROGRAM_TREE_SHADOW] = "tree_body",
    [PROGRAM_TREE_SIGNS] = "tree_signs",
    [PROGRAM_REEDS] = "reeds",
    [PROGRAM_BAMBOO_CUT] = "bamboo",
    [PROGRAM_RINGS] = "rings",
    [PROGRAM_RINGS_DROP] = "rings",
    [PROGRAM_SKY_SHADE] = "sky_shade",
    [PROGRAM_CORNERS_COPY] = "corners",
    [PROGRAM_CORNERS_FIND] = "corners",
    [PROGRAM_CORNERS] = "corners",
    [PROGRAM_RAYS_TRACE] = "rays",
    [PROGRAM_RAYS] = "rays",
    [PROGRAM_BOUNCE_GRID] = "bounce",
    [PROGRAM_BOUNCE_GATHER] = "bounce",
    [PROGRAM_BOUNCE_SMOOTH] = "bounce",
    [PROGRAM_MIST_MARCH] = "mist",
    [PROGRAM_MIST_SMOOTH] = "mist",
    [PROGRAM_MIST] = "mist",
    [PROGRAM_GLOW] = "glow",
    [PROGRAM_DEVELOP] = "develop",
    [PROGRAM_HER_SPEED] = "her_speed",
    [PROGRAM_MOTION_SPEED] = "motion",
    [PROGRAM_MOTION_FASTEST] = "motion",
    [PROGRAM_MOTION] = "motion",
    [PROGRAM_LENS_MEASURE] = "lens",
    [PROGRAM_LENS_NEAREST] = "lens",
    [PROGRAM_LENS_SPREAD] = "lens",
    [PROGRAM_LENS] = "lens",
    [PROGRAM_OVERLAY] = "overlay",
    [PROGRAM_CLIPPINGS] = "clippings",
    [PROGRAM_LEAVES] = "leaves",
    [PROGRAM_STREWN] = "strewn",
    [PROGRAM_VILLAGE] = "village",
    [PROGRAM_VILLAGE_SHADOW] = "village",
    [PROGRAM_SMOKE] = "smoke",
    [PROGRAM_LAMP_SHADOW] = "lamp_shadow",
    [PROGRAM_LAMP_SHADOW_VILLAGE] = "lamp_shadow",
    [PROGRAM_LAMP_GROUND] = "lamp_ground",
    [PROGRAM_LETTER_LAMPS] = "letter_lamps",
    [PROGRAM_FALL_ROCK] = "fall_rock",
    [PROGRAM_FALL_LEAF] = "fall_leaf",
    [PROGRAM_FALL_BASIN] = "fall_basin",
    [PROGRAM_FALL_STREAM] = "fall_stream",
    [PROGRAM_FALL_SHEET] = "fall_sheet",
    [PROGRAM_FALL_WATER] = "fall_water",
    [PROGRAM_FALL_POOL] = "fall_pool",
    [PROGRAM_FALL_MIST] = "fall_mist",
    [PROGRAM_DEER] = "deer",
    [PROGRAM_DEER_SHADOW] = "deer",
    [PROGRAM_FOWL] = "fowl",
    [PROGRAM_FOWL_SHADOW] = "fowl",
    [PROGRAM_SKIM] = "skim",
    [PROGRAM_FIRE_STEP] = "fire_step",
    [PROGRAM_FIRE] = "fire",
    [PROGRAM_FIREWORKS] = "fireworks",
    [PROGRAM_HANGING] = "hanging",
    [PROGRAM_HORSE] = "deer",
    [PROGRAM_HORSE_SHADOW] = "deer",
    [PROGRAM_HORSE_STILL] = "deer",
};
/* clang-format on */

#define IN_RAIN "#define RAIN\n"
/* PERF: what most pictures have not is a program of its own. A branch that no pixel takes still
 * costs all of them, for the card keeps room for what is in it. */
static const char *const DEFINED[PROGRAM_COUNT] = {
    [PROGRAM_MESH_SHADOW] = "#define DEPTH_ONLY\n",
    [PROGRAM_LAMP_SHADOW_VILLAGE] = "#define VILLAGE\n",
    [PROGRAM_VILLAGE_SHADOW] = "#define DEPTH_ONLY\n",
    [PROGRAM_LAND_SHADOW] = "#define DEPTH_ONLY\n",
    [PROGRAM_TREE_BODY] = "#define RAGGED\n",
    [PROGRAM_TREE_SHADOW] = "#define DEPTH_ONLY\n",
    [PROGRAM_DEER_SHADOW] = "#define DEPTH_ONLY\n",
    [PROGRAM_FOWL_SHADOW] = "#define DEPTH_ONLY\n",
    [PROGRAM_HORSE] = "#define HORSE\n",
    [PROGRAM_HORSE_SHADOW] = "#define HORSE\n#define DEPTH_ONLY\n",
    [PROGRAM_HORSE_STILL] = "#define HORSE\n#define STILL\n",
    [PROGRAM_BLOW_STILL] = "#define STILL\n",
    [PROGRAM_HER_UNDER_WHOLE] = "#define WHOLE\n",
    [PROGRAM_HER_WHOLE] = "#define WHOLE\n",
    [PROGRAM_HER_THROUGH] = "#define THROUGH\n",
    [PROGRAM_BAMBOO_CUT] = "#define CUT\n",
    [PROGRAM_CORNERS_COPY] = "#define COPY\n",
    [PROGRAM_CORNERS_FIND] = "#define FIND\n",
    [PROGRAM_RAYS_TRACE] = "#define TRACE\n",
    [PROGRAM_BOUNCE_GRID] = "#define GRID\n",
    [PROGRAM_BOUNCE_GATHER] = "#define GATHER\n",
    [PROGRAM_BOUNCE_SMOOTH] = "#define SMOOTHED\n",
    [PROGRAM_MOTION_SPEED] = "#define SPEED\n",
    [PROGRAM_MOTION_FASTEST] = "#define FASTEST\n",
    [PROGRAM_LENS_MEASURE] = "#define MEASURE\n",
    [PROGRAM_LENS_NEAREST] = "#define NEAREST\n",
    [PROGRAM_LENS_SPREAD] = "#define SPREAD\n",
    [PROGRAM_MIST_MARCH] = "#define MARCH\n#undef LAMP_TAPS_PER_PIXEL\n"
                           "#define LAMP_TAPS_PER_PIXEL 1\n",
    [PROGRAM_MIST_SMOOTH] = "#define EVEN_OUT\n",
    [PROGRAM_RINGS_DROP] = "#define DROP\n",
    [PROGRAM_PLAIN_LAND] = "#define LAND LAND_PLAIN\n",
    [PROGRAM_BANK_LAND] = "#define LAND LAND_BANK\n",
    [PROGRAM_WILD_LAND] = "#define LAND LAND_WILD\n",
    [PROGRAM_OPEN_WATER] = "#define LAND LAND_OPEN\n",
    [PROGRAM_CRACKED_LAND] = "#define LAND LAND_CRACKED\n" IN_RAIN,
    [PROGRAM_PLAIN_LAND_IN_RAIN] = "#define LAND LAND_PLAIN\n" IN_RAIN,
    [PROGRAM_BANK_LAND_IN_RAIN] = "#define LAND LAND_BANK\n" IN_RAIN,
    [PROGRAM_LAND_IN_RAIN] = "#define LAND LAND_WILD\n" IN_RAIN,
    [PROGRAM_LAND_IN_SNOW] = "#define LAND LAND_WILD\n#define IN_SNOW true\n",
};

/* what every program begins with, in this order */
static const char *const SHARED_PARTS[] = {
    "common",      "sun_shadow", "waves",       "snow",    "meadow", "falling_water",
    "still_water", "yards",      "seen",        "lamps",   "letter_ramp", "letters",
    "stuff",       "cutaway",    "wet",         "backlight",
    "screens"
};
#define SHARED_CHARS (sizeof SHARED_PARTS / sizeof SHARED_PARTS[0] * SHADER_CHARS)

static GLuint program[PROGRAM_COUNT];

static bool is_program_ready(ProgramId id, size_t frame_bytes);
static bool bind_block(GLuint id, size_t frame_bytes);
static bool read_shader(const char *name, char *out, size_t size);
static bool read_shared(char *out, size_t size);
static GLuint program_from(const char *shared, const char *body, const char *defined,
                           const char *own);

bool glr_programs_init(const char *defined, size_t frame_bytes) {
    char *shared = malloc(SHARED_CHARS + SHADER_CHARS);
    if (!shared) {
        return false;
    }
    char *body = shared + SHARED_CHARS;
    bool ok = read_shared(shared, SHARED_CHARS);
    for (int32_t i = 0; i < PROGRAM_COUNT && ok; i++) {
        ok = read_shader(PROGRAMS[i], body, SHADER_CHARS);
        program[i] = ok ? program_from(shared, body, defined, DEFINED[i]) : 0;
        ok = ok && is_program_ready((ProgramId)i, frame_bytes);
    }
    free(shared);
    return ok;
}

static bool is_program_ready(ProgramId id, size_t frame_bytes) {
    if (!program[id] || (id == PROGRAM_LETTER_LAMPS && !glr_lamps_keep_letters(program[id])) ||
        (id == PROGRAM_FIRE_STEP && !glr_fire_keeps(program[id]))) {
        fprintf(stderr, "look: the shader %s does not work\n", PROGRAMS[id]);
        return false;
    }
    glUseProgram(program[id]);
    for (int32_t unit = 0; unit < UNIT_COUNT; unit++) {
        glUniform1i(glGetUniformLocation(program[id], SAMPLERS[unit]), FIRST_UNIT + unit);
    }
    return bind_block(program[id], frame_bytes) && glr_lamps_bind_block(program[id]);
}

void glr_programs_shutdown(void) {
    for (int32_t i = 0; i < PROGRAM_COUNT; i++) {
        glDeleteProgram(program[i]);
    }
    memset(program, 0, sizeof program);
}

GLuint glr_program(ProgramId id) {
    return program[id];
}

void glr_program_use(ProgramId id, LookPass pass) {
    glUseProgram(program[id]);
    glUniform1i(glr_program_place(id, "uPass"), pass);
}

GLint glr_program_place(ProgramId id, const char *name) {
    return glGetUniformLocation(program[id], name);
}

static bool bind_block(GLuint id, size_t frame_bytes) {
    const GLuint bones = glGetUniformBlockIndex(id, "Bones");
    if (bones != GL_INVALID_INDEX) {
        glUniformBlockBinding(id, bones, BONES_BINDING);
    }
    const GLuint bones_before = glGetUniformBlockIndex(id, "BonesBefore");
    if (bones_before != GL_INVALID_INDEX) {
        glUniformBlockBinding(id, bones_before, BONES_BEFORE_BINDING);
    }
    const GLuint screens = glGetUniformBlockIndex(id, "Screens");
    if (screens != GL_INVALID_INDEX) {
        glUniformBlockBinding(id, screens, SCREENS_BINDING);
    }
    const GLuint block = glGetUniformBlockIndex(id, "Frame");
    if (block == GL_INVALID_INDEX) { /* a program that reads nothing of it */
        return true;
    }
    glUniformBlockBinding(id, block, 0);
    GLint size = 0;
    glGetActiveUniformBlockiv(id, block, GL_UNIFORM_BLOCK_DATA_SIZE, &size);
    if (size != (GLint)frame_bytes) { /* or it would read all that follows wrongly */
        fprintf(stderr, "look: Frame has %d bytes in common.glsl and %d in glr_frame.c\n", size,
                (int)frame_bytes);
        return false;
    }
    return true;
}

static bool read_shader(const char *name, char *out, size_t size) {
    char path[PATH_CHARS];
    snprintf(path, sizeof path, "assets/look/%s.glsl", name);
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "look: missing %s\n", path);
        return false;
    }
    const size_t n = fread(out, 1, size - 1, f);
    out[n] = '\0';
    const bool ok = !ferror(f) && n < size - 1;
    fclose(f);
    return ok;
}

static bool read_shared(char *out, size_t size) {
    size_t used = 0;
    for (size_t i = 0; i < sizeof SHARED_PARTS / sizeof SHARED_PARTS[0]; i++) {
        if (!read_shader(SHARED_PARTS[i], out + used, size - used)) {
            return false;
        }
        used += strlen(out + used);
    }
    return true;
}

static GLuint program_from(const char *shared, const char *body, const char *defined,
                           const char *own) {
    static const char *const STAGES[2] = {
        "#version 330 core\n#define VERTEX\n#define fwidth(x) 0.1\n" SHARED_NUMBERS,
        "#version 330 core\n" SHARED_NUMBERS
    };
    char *source[2];
    const size_t size = SHARED_CHARS + SHADER_CHARS;
    for (int32_t i = 0; i < 2; i++) {
        source[i] = malloc(size);
        if (source[i]) {
            snprintf(source[i], size, "%s%s%s%s\n%s", STAGES[i], defined, own ? own : "", shared,
                     body);
        }
    }
    const GLuint linked = source[0] && source[1] ? glr_program_link(source[0], source[1]) : 0;
    free(source[0]);
    free(source[1]);
    return linked;
}

void glr_programs_mirror(bool is_on) {
    static const ProgramId MIRRORED[] = { PROGRAM_MESH, PROGRAM_THINGS, PROGRAM_FIREFLIES,
                                          PROGRAM_FALL_ROCK, PROGRAM_DEER,   PROGRAM_TREE_FAR,
                                          PROGRAM_HORSE, PROGRAM_FIREWORKS };
    for (size_t i = 0; i < sizeof MIRRORED / sizeof MIRRORED[0]; i++) {
        glr_program_use(MIRRORED[i], PASS_PICTURE);
        glUniform1f(glr_program_place(MIRRORED[i], "uMirror"), is_on);
    }
}
