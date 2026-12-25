#include "glr_look.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "glr_bamboo.h"
#include "glr_blow.h"
#include "glr_clippings.h"
#include "glr_fall.h"
#include "glr_gl.h"
#include "glr_glow.h"
#include "glr_lamps.h"
#include "glr_life.h"
#include "glr_rain.h"
#include "glr_village.h"
#include "ground_material.h"
#include "hero_hat.h"
#include "hero_mesh.h"
#include "look_grain.h"

/* Her finer forms have fewer triangles from here on: 14 m on 1080 lines. */
#define HER_FAR_PX_PER_M 240.0f
#define BONES_BINDING 2 /* of the uniform blocks; Frame is 0 */
#define SHADER_CHARS 40000
#define PATH_CHARS 64
#define SHADOW_TEXELS 2048
#define SHADOW_FAR_M 80.0f
#define SHADOW_DEEP_M 160.0f /* half its depth */
#define LETTER_W 24
#define LETTER_H 48
#define VERTICES_PER_LETTER 6
#define CORNERS 4 /* of a blade; grass.glsl counts them by this too */
#define INDICES_PER_BLADE 6
#define BLADES_ON_A_TILE 1300.0f /* at full cover */
#define LYING_ON_A_TILE 1.25f    /* so many times as many where they lie */
#define BLADES_MAX 1625          /* the two multiplied; their corners fit 16 bits */
#define ALL_BLADES_M 8.0f        /* a picture higher than this has fewer and broader ones */
#define SEEDS 420
#define BAMBOO_ALL_LEAVES_M 20.0f  /* seen from farther a culm has fewer and larger ones */
#define BAMBOO_SHADOW_LEAVES 0.35f /* the share that throws a shadow */
#define RING_SQUARES 64            /* as in land.glsl */
#define RINGS 7
#define RING_CELL_M 0.5f /* of the innermost ring */
/* strewn.glsl: pictures of signs, two for each kind of ground */
#define STREWN_TEXELS 1024
#define STREWN_CELLS 64 /* each of the size of one sign */
#define COMBED_LAYER 18 /* the current of rivers, behind those of the signs */
#define STREWN_LAYERS (COMBED_LAYER + 1)
#define FIRST_UNIT 24 /* the flat views keep theirs, below */

typedef char each_ground_has_two_layers[COMBED_LAYER == 2 * GROUND_MATERIALS ? 1 : -1];

/* numbers of the headers that the shaders use too, by the same names */
#define SHARED(name) "#define " #name " " GLSL_INT(name) "\n"
/* clang-format off */
#define SHARED_NUMBERS                                                                             \
    SHARED(CLOUD_ROUND_M) SHARED(CLOUD_SHADE) SHARED(CLOUD_SOFT)                                   \
    SHARED(LOOK_SPHERES) SHARED(LOOK_GUST_BINS) SHARED(LOOK_LAMPS) SHARED(LOOK_FRONT_M)            \
    SHARED(LOOK_SEED_BOX_M) SHARED(LOOK_LEAN_MAX_RAD) SHARED(ORBIT_NEAR_M)                         \
    SHARED(LAMPS_SHINING) SHARED(LAMPS_WITH_SHADOW) SHARED(LAMP_REACH_M)                           \
    SHARED(FACE_SQUARE_M) SHARED(PLEAT_STEEP) SHARED(FORMS_MAX)                                                       \
    SHARED(LOOK_DEEP_M) SHARED(LOOK_FAST_MPS) SHARED(GRAIN_TEXELS)                                 \
    SHARED(STREWN_TEXELS) SHARED(STREWN_CELLS) SHARED(COMBED_LAYER) SHARED(LOOK_WATER_MM)          \
    SHARED(KOI_RING_MPS)                                                                           \
    "#define STREWN_TALL 1.375\n#define COMBED_M 8.0\n"
/* clang-format on */

enum {
    UNIT_CLOUDS,
    UNIT_GLYPHS,
    UNIT_HEIGHT,
    UNIT_TUFT_MAP,
    UNIT_TUFT_NEAR,
    UNIT_LEAN,
    UNIT_WIND,
    UNIT_SHADOW_NEAR,
    UNIT_SHADOW_FAR,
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
    UNIT_COUNT,
    UNIT_LAMPS = UNIT_COUNT, /* glr_lamps.c has it and the one after it */
    UNIT_FALL = UNIT_LAMPS + 2 /* glr_fall.c these two */
};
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
};
/* clang-format on */

typedef enum {
    PROGRAM_MESH,
    PROGRAM_HER_UNDER,
    PROGRAM_HER,
    PROGRAM_THINGS,
    PROGRAM_LAND,
    PROGRAM_WILD_LAND,
    PROGRAM_SEA,
    PROGRAM_SKY,
    PROGRAM_POND,
    PROGRAM_GRASS,
    PROGRAM_SEEDS,
    PROGRAM_RAIN,
    PROGRAM_KOI,
    PROGRAM_FIREFLIES,
    PROGRAM_BLOW,
    PROGRAM_BAMBOO,
    PROGRAM_GLOW,
    PROGRAM_DEVELOP,
    PROGRAM_OVERLAY,
    PROGRAM_CLIPPINGS,
    PROGRAM_STREWN,
    PROGRAM_VILLAGE,
    PROGRAM_SMOKE,
    PROGRAM_LAMP_SHADOW,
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
    PROGRAM_COUNT
} ProgramId;
/* clang-format off */
static const char *const PROGRAMS[PROGRAM_COUNT] = {
    [PROGRAM_MESH] = "mesh",
    [PROGRAM_HER_UNDER] = "her_under",
    [PROGRAM_HER] = "her",
    [PROGRAM_THINGS] = "things",
    [PROGRAM_LAND] = "land",
    [PROGRAM_WILD_LAND] = "wild_land",
    [PROGRAM_SEA] = "sea",
    [PROGRAM_SKY] = "sky",
    [PROGRAM_POND] = "pond",
    [PROGRAM_GRASS] = "grass",
    [PROGRAM_SEEDS] = "seeds",
    [PROGRAM_RAIN] = "rain",
    [PROGRAM_KOI] = "koi",
    [PROGRAM_FIREFLIES] = "fireflies",
    [PROGRAM_BLOW] = "blow",
    [PROGRAM_BAMBOO] = "bamboo",
    [PROGRAM_GLOW] = "glow",
    [PROGRAM_DEVELOP] = "develop",
    [PROGRAM_OVERLAY] = "overlay",
    [PROGRAM_CLIPPINGS] = "clippings",
    [PROGRAM_STREWN] = "strewn",
    [PROGRAM_VILLAGE] = "village",
    [PROGRAM_SMOKE] = "smoke",
    [PROGRAM_LAMP_SHADOW] = "lamp_shadow",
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
};
/* clang-format on */

typedef struct {
    int32_t samples;      /* per pixel */
    float blades, bigger; /* how many of the blades of grass, and how much larger their letters */
    float rain;           /* how many of the signs of the rain */
    int32_t lamp_texels, lamp_taps; /* of the shadows of a lamp */
} LookWork;
static const LookWork FULL = { 4, 1, 1, 1, 512, 4 }, LIGHT = { 2, 0.25f, 1.50f, 0.5f, 256, 1 };

typedef enum { PASS_PICTURE, PASS_SHADOW_NEAR, PASS_SHADOW_FAR, PASS_OUTLINE } LookPass;

typedef struct { /* common.glsl: Frame; vec4s and mat4s only, so C lays it out as std140 does */
    Mat4 to_screen, to_shadow[2];
    Vec4 eye, right, up, fwd, origin, her, to_light, direct, sky, horizon, zenith, glow, to_sun;
    Vec4 awake, map, wind, screen;
    Vec4 spheres[LOOK_SPHERES];
    int32_t counts[4];
    Vec4 gusts;
    float over_mean[LOOK_GUST_BINS];
    Vec4 wave, pond, lit, shade, eyes[SIDE_COUNT], air, fresh, flood, fly_light, clouds, shock, hat,
        hat_up, cracks[CRACKS_MAX];
} FrameBlock;

typedef struct { /* a mesh on the card */
    GLuint vertices, indices, letters, letter_lamps, mesh_vao, letter_vao;
    uint32_t *sent; /* owned: the indices there. Hers never change, and they are a third of her */
    int32_t sent_count, sent_max;
} MeshBuffers;

static struct {
    bool is_on;
    int32_t width, height, text_cols, text_rows;
    const LookWork *work;
    GLuint program[PROGRAM_COUNT];
    GLuint texture[UNIT_COUNT];
    GLuint shadow_fbo[2], samples_fbo, samples_colour, samples_depth, picture_fbo;
    GLuint her_fbo, her_depth;
    GLuint frame_buffer, bones, empty_vao, grass_vao, tiles, corners;
    MeshBuffers hero, folk, things, set;
    void (*set_from)(LookSet *set); /* whose set the card has */
    uint32_t fallen_hash;           /* of the bamboo whose leaves uFallen holds */
    const float *height_from;       /* the terrain that uHeight holds */
    uint32_t land_made;             /* and the LookLand of uGround and uWater */
    uint32_t map_hash;
    bool has_map;
} L;

static bool programs_init(void);
static bool bind_block(GLuint program);
static bool read_shader(const char *name, char *out, size_t size);
static GLuint program_from(const char *const parts[5]);
static bool glyphs_init(void);
static void grain_init(void);
static bool strew_signs(void);
static void textures_init(void);
static bool targets_init(void);
static bool fbo_is_whole(const char *name);
static void buffers_init(void);
static void corners_init(void);
static void mesh_buffers_init(MeshBuffers *buffers);
static void clouds_init(void);
static void flat_texture(int32_t unit, GLint filter);
static void upload(const LookScene *look, const GlrLayer *text);
static void upload_block(const LookScene *look);
static void add_wind(FrameBlock *block, const LookScene *look);
static float contact_reach_m(const LookScene *look);
static void add_set(FrameBlock *block, const LookScene *look);
static Mat4 shadow_matrix(const LookScene *look, float half_m);
static void upload_land(const LookScene *look);
static void upload_mesh(MeshBuffers *buffers, const SolidMesh *mesh);
static bool is_sent(MeshBuffers *buffers, const SolidMesh *mesh);
static void upload_her(const LookScene *look);
static void draw_shadows(const LookScene *look);
static void draw_lamp_shadows(const LookScene *look);
static void draw_picture(const LookScene *look);
static void draw_land(const LookScene *look, LookPass pass);
static void draw_bodies(const LookScene *look, LookPass pass);
static void draw_other_bodies(const LookScene *look, LookPass pass);
static void draw_mesh(const MeshBuffers *buffers, const SolidMesh *mesh, Vec3 from, LookPass pass);
static void draw_all_letters(const LookScene *look);
static void draw_village(const LookScene *look, LookPass pass);
static void draw_things(const MeshBuffers *buffers, const SolidMesh *mesh, Vec3 from);
static void set_mirror(bool is_on);
static void draw_her_under(const LookScene *look);
static void draw_her(const LookScene *look, ProgramId id, LookPass pass);
static void draw_grass(const LookScene *look);
static void draw_bamboo(const LookScene *look, LookPass pass);
static void draw_under_bamboo(const LookScene *look);
static BambooLeafage leafage_of(const LookScene *look, LookPass pass);
static void develop(const LookScene *look, const GlrLayer *text, GlrTarget target);
static void use(ProgramId id, LookPass pass);
static GLint place_of(ProgramId id, const char *name);
static bool is_off(const LookScene *look, uint32_t trick);

bool glr_look_init(const GlrLookConfig *config) {
    memset(&L, 0, sizeof L);
    L.is_on = true;
    L.width = config->width;
    L.height = config->height;
    L.text_cols = config->text_cols;
    L.text_rows = config->text_rows;
    L.work = config->detail == DETAIL_LIGHT ? &LIGHT : &FULL;
    glGenTextures(UNIT_COUNT, L.texture);
    textures_init();
    buffers_init();
    if (!glyphs_init() || !targets_init() ||
        !glr_lamps_init(FIRST_UNIT + UNIT_LAMPS, L.work->lamp_texels) || !programs_init() ||
        !strew_signs() || !glr_gl_ok("the 3D picture")) {
        glr_look_shutdown();
        return false;
    }
    return true;
}

void glr_look_draw(const LookScene *look, const GlrLayer *text, GlrTarget target) {
    for (int32_t i = 0; i < UNIT_COUNT; i++) {
        glActiveTexture(GL_TEXTURE0 + FIRST_UNIT + (GLenum)i);
        const bool is_array = i == UNIT_GLYPHS || i == UNIT_STREWN;
        glBindTexture(is_array ? GL_TEXTURE_2D_ARRAY : GL_TEXTURE_2D, L.texture[i]);
    }
    upload(look, text);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, L.frame_buffer);
    glBindBufferBase(GL_UNIFORM_BUFFER, BONES_BINDING, L.bones);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    draw_shadows(look);
    draw_lamp_shadows(look);
    draw_her_under(look);
    draw_picture(look);
    glDisable(GL_DEPTH_TEST);
    develop(look, text, target);
    glClearColor(0, 0, 0, 1); /* what is beside the flat views */
}

void glr_look_shutdown(void) {
    if (!L.is_on) {
        return;
    }
    glr_lamps_shutdown();
    for (int32_t i = 0; i < PROGRAM_COUNT; i++) {
        glDeleteProgram(L.program[i]);
    }
    glDeleteTextures(UNIT_COUNT, L.texture);
    const GLuint fbos[] = { L.shadow_fbo[0], L.shadow_fbo[1], L.samples_fbo, L.picture_fbo,
                            L.her_fbo };
    glDeleteFramebuffers(sizeof fbos / sizeof fbos[0], fbos);
    const GLuint renderbuffers[] = { L.samples_colour, L.samples_depth, L.her_depth };
    glDeleteRenderbuffers(3, renderbuffers);
    const GLuint buffers[] = { L.frame_buffer,      L.tiles,
                               L.hero.vertices,     L.hero.indices,
                               L.hero.letters,      L.things.vertices,
                               L.things.indices,    L.things.letters,
                               L.set.vertices,      L.set.indices,
                               L.set.letters,       L.corners,
                               L.hero.letter_lamps, L.things.letter_lamps,
                               L.set.letter_lamps,  L.folk.vertices,
                               L.folk.indices,      L.folk.letters,
                               L.folk.letter_lamps, L.bones };
    glDeleteBuffers(sizeof buffers / sizeof buffers[0], buffers);
    const GLuint vaos[] = { L.empty_vao,       L.grass_vao,       L.hero.mesh_vao,
                            L.hero.letter_vao, L.things.mesh_vao, L.things.letter_vao,
                            L.set.mesh_vao,    L.set.letter_vao,  L.folk.mesh_vao,
                            L.folk.letter_vao };
    glDeleteVertexArrays(sizeof vaos / sizeof vaos[0], vaos);
    glr_clippings_shutdown();
    glr_rain_shutdown();
    glr_village_shutdown();
    glr_life_shutdown();
    glr_blow_shutdown();
    glr_bamboo_shutdown();
    glr_glow_shutdown();
    glr_fall_shutdown();
    free(L.hero.sent);
    free(L.folk.sent);
    free(L.things.sent);
    free(L.set.sent);
    memset(&L, 0, sizeof L);
}

static bool programs_init(void) {
    char *text = malloc(5 * SHADER_CHARS);
    if (!text) {
        return false;
    }
    char *common = text, *ramp = text + SHADER_CHARS, *stuff = ramp + SHADER_CHARS;
    char *body = stuff + SHADER_CHARS, *lamps = body + SHADER_CHARS;
    bool ok = read_shader("common", common, SHADER_CHARS) &&
              read_shader("letter_ramp", ramp, SHADER_CHARS) &&
              read_shader("stuff", stuff, SHADER_CHARS) &&
              read_shader("lamps", lamps, SHADER_CHARS);
    for (int32_t i = 0; i < PROGRAM_COUNT && ok; i++) {
        ok = read_shader(PROGRAMS[i], body, SHADER_CHARS);
        L.program[i] = ok ? program_from((const char *[]){ common, lamps, ramp, stuff, body }) : 0;
        if (!L.program[i] || (i == PROGRAM_LETTER_LAMPS && !glr_lamps_keep_letters(L.program[i]))) {
            fprintf(stderr, "look: the shader %s does not work\n", PROGRAMS[i]);
            ok = false;
            break;
        }
        glUseProgram(L.program[i]);
        ok = bind_block(L.program[i]) && glr_lamps_bind_block(L.program[i]);
        for (int32_t unit = 0; unit < UNIT_COUNT; unit++) {
            glUniform1i(glGetUniformLocation(L.program[i], SAMPLERS[unit]), FIRST_UNIT + unit);
        }
    }
    free(text);
    return ok;
}

static bool bind_block(GLuint program) {
    const GLuint bones = glGetUniformBlockIndex(program, "Bones");
    if (bones != GL_INVALID_INDEX) {
        glUniformBlockBinding(program, bones, BONES_BINDING);
    }
    const GLuint block = glGetUniformBlockIndex(program, "Frame");
    if (block == GL_INVALID_INDEX) { /* a program that reads nothing of it */
        return true;
    }
    glUniformBlockBinding(program, block, 0);
    GLint size = 0;
    glGetActiveUniformBlockiv(program, block, GL_UNIFORM_BLOCK_DATA_SIZE, &size);
    if (size != (GLint)sizeof(FrameBlock)) { /* or it would read all that follows wrongly */
        fprintf(stderr, "look: Frame has %d bytes in common.glsl and %d in glr_look.c\n", size,
                (int)sizeof(FrameBlock));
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

static GLuint program_from(const char *const parts[5]) {
    static const char *const STAGES[2] = {
        "#version 330 core\n#define VERTEX\n#define fwidth(x) 0.1\n" SHARED_NUMBERS,
        "#version 330 core\n" SHARED_NUMBERS
    };
    char *source[2];
    const size_t size = 5 * SHADER_CHARS;
    for (int32_t i = 0; i < 2; i++) {
        source[i] = malloc(size);
        if (source[i]) {
            snprintf(source[i], size, "%s#define LAMP_TAPS_PER_PIXEL %d\n%s\n%s\n%s\n%s\n%s",
                     STAGES[i], L.work->lamp_taps, parts[0], parts[1], parts[2], parts[3],
                     parts[4]);
        }
    }
    const GLuint program = source[0] && source[1] ? glr_program_link(source[0], source[1]) : 0;
    free(source[0]);
    free(source[1]);
    return program;
}

/* the glyphs as a stack of pictures with their smaller versions, so that a far letter is grey and
 * not a dance of pixels */
static bool glyphs_init(void) {
    Atlas atlas;
    char path[PATH_CHARS];
    atlas_path(LETTER_W, LETTER_H, path, sizeof path);
    if (!atlas_load(&atlas, path)) {
        return false;
    }
    glActiveTexture(GL_TEXTURE0 + FIRST_UNIT + UNIT_GLYPHS);
    glBindTexture(GL_TEXTURE_2D_ARRAY, L.texture[UNIT_GLYPHS]);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_R8, LETTER_W, LETTER_H, GLYPH_COUNT, 0, GL_RED,
                 GL_UNSIGNED_BYTE, atlas.bits);
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    atlas_free(&atlas);
    return true;
}

static void grain_init(void) {
    uint8_t *texels = look_grain_make();
    if (!texels) { /* smooth ground, no more */
        return;
    }
    static const int32_t UNIT[2] = { UNIT_GRAIN, UNIT_ROUGH };
    static const GLint KEPT[2] = { GL_RGBA8, GL_R8 };
    for (int32_t i = 0; i < 2; i++) {
        flat_texture(UNIT[i], GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, KEPT[i], GRAIN_TEXELS, GRAIN_TEXELS, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, texels);
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
    free(texels);
}

/* The card draws them itself, once. */
static bool strew_signs(void) {
    glActiveTexture(GL_TEXTURE0 + FIRST_UNIT + UNIT_STREWN);
    glBindTexture(GL_TEXTURE_2D_ARRAY, L.texture[UNIT_STREWN]);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RG8, STREWN_TEXELS, STREWN_TEXELS, STREWN_LAYERS, 0,
                 GL_RG, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    GLuint fbo;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, STREWN_TEXELS, STREWN_TEXELS);
    glBindVertexArray(L.empty_vao);
    use(PROGRAM_STREWN, PASS_PICTURE);
    bool ok = true;
    for (int32_t layer = 0; layer < STREWN_LAYERS && ok; layer++) {
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, L.texture[UNIT_STREWN], 0,
                                  layer);
        ok = fbo_is_whole("signs of the ground");
        glUniform1i(place_of(PROGRAM_STREWN, "uLayer"), layer);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    return ok;
}

static void clouds_init(void) {
    uint8_t *map = look_clouds_map();
    flat_texture(UNIT_CLOUDS, GL_LINEAR);
    if (map) { /* without it the land is all in the same light */
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, CLOUD_TEXELS, CLOUD_TEXELS, 0, GL_RED,
                     GL_UNSIGNED_BYTE, map);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    free(map);
}

static void textures_init(void) {
    grain_init();
    clouds_init();
    flat_texture(UNIT_HEIGHT, GL_LINEAR);
    flat_texture(UNIT_TUFT_MAP, GL_NEAREST);
    /* plain earth without water, should there be no memory for the land */
    static const uint8_t EARTH = GROUND_EARTH;
    static const int16_t DRY[4] = { -INT16_MAX, 0, 0, 0 };
    flat_texture(UNIT_GROUND, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, 1, 1, 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, &EARTH);
    flat_texture(UNIT_WATER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16_SNORM, 1, 1, 0, GL_RGBA, GL_SHORT, DRY);
    flat_texture(UNIT_TUFT_NEAR, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, GROUND_ACTIVE_COLS, GROUND_ACTIVE_ROWS, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, NULL);
    flat_texture(UNIT_LEAN, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16_SNORM, GROUND_ACTIVE_COLS, GROUND_ACTIVE_ROWS, 0, GL_RG,
                 GL_SHORT, NULL);
    flat_texture(UNIT_RAIN_ON_LAND, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, GROUND_ACTIVE_COLS, GROUND_ACTIVE_ROWS, 0, GL_RG,
                 GL_UNSIGNED_BYTE, NULL);
    static const uint8_t NOTHING = 0; /* no bamboo: no leaves lie anywhere */
    flat_texture(UNIT_FALLEN, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 1, 1, 0, GL_RED, GL_UNSIGNED_BYTE, &NOTHING);
    flat_texture(UNIT_WIND, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG32F, WIND_NODES, WIND_NODES, 0, GL_RG, GL_FLOAT, NULL);
    flat_texture(UNIT_TOPS, GL_NEAREST);
    flat_texture(UNIT_CELLS, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, L.text_cols, L.text_rows, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 NULL);
    for (int32_t i = 0; i < 2; i++) {
        flat_texture(UNIT_SHADOW_NEAR + i, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, SHADOW_TEXELS, SHADOW_TEXELS, 0,
                     GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
    }
    flat_texture(UNIT_PICTURE, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R11F_G11F_B10F, L.width, L.height, 0, GL_RGB, GL_FLOAT, NULL);
    flat_texture(UNIT_DEPTH, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, L.width, L.height, 0, GL_DEPTH_COMPONENT,
                 GL_FLOAT, NULL);
    flat_texture(UNIT_FLY_LIGHT, GL_LINEAR);
    glr_life_light_init();
    for (int32_t unit = UNIT_HER_LIGHT; unit <= UNIT_HER_FORM; unit++) {
        flat_texture(unit, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, L.width, L.height, 0, GL_RGBA, GL_FLOAT, NULL);
    }
}

static void flat_texture(int32_t unit, GLint filter) {
    glActiveTexture(GL_TEXTURE0 + FIRST_UNIT + (GLenum)unit);
    glBindTexture(GL_TEXTURE_2D, L.texture[unit]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

static bool targets_init(void) {
    glGenFramebuffers(2, L.shadow_fbo);
    for (int32_t i = 0; i < 2; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, L.shadow_fbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                               L.texture[UNIT_SHADOW_NEAR + i], 0);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        if (!fbo_is_whole("shadow")) {
            return false;
        }
    }
    glGenFramebuffers(1, &L.samples_fbo);
    glGenRenderbuffers(1, &L.samples_colour);
    glGenRenderbuffers(1, &L.samples_depth);
    glBindFramebuffer(GL_FRAMEBUFFER, L.samples_fbo);
    glBindRenderbuffer(GL_RENDERBUFFER, L.samples_colour);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, L.work->samples, GL_R11F_G11F_B10F, L.width,
                                     L.height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                              L.samples_colour);
    glBindRenderbuffer(GL_RENDERBUFFER, L.samples_depth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, L.work->samples, GL_DEPTH_COMPONENT32F,
                                     L.width, L.height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                              L.samples_depth);
    if (!fbo_is_whole("samples")) {
        return false;
    }
    glGenFramebuffers(1, &L.picture_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, L.picture_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           L.texture[UNIT_PICTURE], 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                           L.texture[UNIT_DEPTH], 0);
    if (!fbo_is_whole("picture")) {
        return false;
    }
    if (!glr_glow_init(FIRST_UNIT + UNIT_GLOW, L.width, L.height)) {
        return false;
    }
    glGenFramebuffers(1, &L.her_fbo);
    glGenRenderbuffers(1, &L.her_depth);
    glBindFramebuffer(GL_FRAMEBUFFER, L.her_fbo);
    glBindRenderbuffer(GL_RENDERBUFFER, L.her_depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT32F, L.width, L.height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, L.her_depth);
    static const GLenum TARGETS[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
    for (int32_t i = 0; i < 2; i++) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, TARGETS[i], GL_TEXTURE_2D,
                               L.texture[UNIT_HER_LIGHT + i], 0);
    }
    glDrawBuffers(2, TARGETS);
    return fbo_is_whole("her");
}

static bool fbo_is_whole(const char *name) {
    const bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (!ok) {
        fprintf(stderr, "look: this card has no framebuffer for the %s\n", name);
    }
    return ok;
}

static void buffers_init(void) {
    glGenVertexArrays(1, &L.empty_vao);
    glGenBuffers(1, &L.frame_buffer);
    glGenBuffers(1, &L.bones);
    glBindBuffer(GL_UNIFORM_BUFFER, L.bones);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(((FormBones *)0)->of), NULL, GL_STREAM_DRAW);
    glGenVertexArrays(1, &L.grass_vao);
    glGenBuffers(1, &L.tiles);
    glBindVertexArray(L.grass_vao);
    glBindBuffer(GL_ARRAY_BUFFER, L.tiles);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(LookTile), NULL);
    glEnableVertexAttribArray(0);
    glVertexAttribDivisor(0, 1);
    corners_init();
    mesh_buffers_init(&L.hero);
    mesh_buffers_init(&L.folk);
    mesh_buffers_init(&L.things);
    mesh_buffers_init(&L.set);
    glr_clippings_init();
    glr_rain_init();
    glr_village_init();
    glr_life_init();
    glr_blow_init();
    glr_bamboo_init();
    glr_fall_init();
    glBindVertexArray(L.empty_vao);
}

/* The two triangles of a blade share two corners: so each of the four is worked out once. */
static void corners_init(void) {
    static const uint16_t ORDER[INDICES_PER_BLADE] = { 0, 1, 2, 0, 2, 3 };
    static uint16_t corners[BLADES_MAX * INDICES_PER_BLADE];
    for (int32_t i = 0; i < BLADES_MAX * INDICES_PER_BLADE; i++) {
        corners[i] = (uint16_t)(i / INDICES_PER_BLADE * CORNERS + ORDER[i % INDICES_PER_BLADE]);
    }
    glGenBuffers(1, &L.corners);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, L.corners);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof corners, corners, GL_STATIC_DRAW);
}

static void mesh_buffers_init(MeshBuffers *buffers) {
    glGenBuffers(1, &buffers->vertices);
    glGenBuffers(1, &buffers->indices);
    glGenBuffers(1, &buffers->letters);
    glGenBuffers(1, &buffers->letter_lamps);
    glGenVertexArrays(1, &buffers->mesh_vao);
    glBindVertexArray(buffers->mesh_vao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers->indices);
    glBindBuffer(GL_ARRAY_BUFFER, buffers->vertices);
    const GLsizei vertex = sizeof(MeshVertex), letter = sizeof(MeshLetter);
#define FIELD(type, member) (const void *)offsetof(type, member)
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, vertex, FIELD(MeshVertex, pos));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, vertex, FIELD(MeshVertex, normal));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, vertex, FIELD(MeshVertex, place));
    glVertexAttribIPointer(3, 1, GL_UNSIGNED_BYTE, vertex, FIELD(MeshVertex, stuff));
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, vertex, FIELD(MeshVertex, weave));
    glVertexAttribIPointer(5, 1, GL_UNSIGNED_BYTE, vertex, FIELD(MeshVertex, part));
    glVertexAttribPointer(6, 1, GL_UNSIGNED_BYTE, GL_TRUE, vertex, FIELD(MeshVertex, share));
    for (GLuint i = 0; i < 7; i++) {
        glEnableVertexAttribArray(i);
    }
    glGenVertexArrays(1, &buffers->letter_vao);
    glBindVertexArray(buffers->letter_vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffers->letters);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, letter, FIELD(MeshLetter, pos));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, letter, FIELD(MeshLetter, normal));
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, letter, FIELD(MeshLetter, grain));
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, letter, FIELD(MeshLetter, half_m));
    glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, letter, FIELD(MeshLetter, place));
    glVertexAttribIPointer(5, 1, GL_UNSIGNED_INT, letter, FIELD(MeshLetter, seed));
    glVertexAttribIPointer(6, 1, GL_UNSIGNED_BYTE, letter, FIELD(MeshLetter, stuff));
    glVertexAttribIPointer(7, 1, GL_UNSIGNED_BYTE, letter, FIELD(MeshLetter, lamp));
#undef FIELD
    for (GLuint i = 0; i < 8; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
}

static void upload(const LookScene *look, const GlrLayer *text) {
    upload_block(look);
    glr_lamps_upload(look);
    upload_land(look);
    glActiveTexture(GL_TEXTURE0 + FIRST_UNIT + UNIT_TUFT_NEAR);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GROUND_ACTIVE_COLS, GROUND_ACTIVE_ROWS, GL_RGBA,
                    GL_UNSIGNED_BYTE, look->grass.near);
    glActiveTexture(GL_TEXTURE0 + FIRST_UNIT + UNIT_LEAN);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GROUND_ACTIVE_COLS, GROUND_ACTIVE_ROWS, GL_RG, GL_SHORT,
                    look->grass.lean);
    glActiveTexture(GL_TEXTURE0 + FIRST_UNIT + UNIT_RAIN_ON_LAND);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GROUND_ACTIVE_COLS, GROUND_ACTIVE_ROWS, GL_RG,
                    GL_UNSIGNED_BYTE, look->wet);
    glActiveTexture(GL_TEXTURE0 + FIRST_UNIT + UNIT_WIND);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, WIND_NODES, WIND_NODES, GL_RG, GL_FLOAT, look->wind);
    glActiveTexture(GL_TEXTURE0 + FIRST_UNIT + UNIT_CELLS);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, L.text_cols, L.text_rows, GL_RGBA, GL_UNSIGNED_BYTE,
                    text->grid->cells);
    glActiveTexture(GL_TEXTURE0 + FIRST_UNIT + UNIT_FLY_LIGHT);
    glr_life_upload_light(&look->life);
    glr_fall_upload(look, FIRST_UNIT + UNIT_FALL);
    upload_her(look);
    upload_mesh(&L.folk, &look->folk);
    upload_mesh(&L.things, &look->things);
    if (L.set_from != look->dressed_by) {
        upload_mesh(&L.set, &look->set.mesh);
        L.set_from = look->dressed_by;
    }
    glr_bamboo_upload(&look->bamboo);
    glBindBuffer(GL_ARRAY_BUFFER, L.tiles);
    glBufferData(GL_ARRAY_BUFFER, look->tile_count * (GLsizeiptr)sizeof(LookTile), look->tiles,
                 GL_STREAM_DRAW);
}

static Vec4 vec4_of(Vec3 v, float w) {
    return (Vec4){ v.x, v.y, v.z, w };
}

static Vec4 vec4_of_light(Rgbf c, float w) {
    return (Vec4){ c.r, c.g, c.b, w };
}

static void upload_block(const LookScene *look) {
    const Terrain *land = look->terrain;
    const OrbitView *camera = &look->camera;
    const LookLight *light = &look->light;
    const Vec3 o = look->origin;
    FrameBlock block = {
        .to_screen = look->to_screen,
        .to_shadow = { shadow_matrix(look, LOOK_SHADOW_NEAR_M), shadow_matrix(look, SHADOW_FAR_M) },
        .eye = vec4_of(vec3_sub(camera->eye, o), 1),
        .right = vec4_of(camera->right, 0),
        .up = vec4_of(camera->up, 0),
        .fwd = vec4_of(camera->fwd, camera->far_m),
        .origin = vec4_of(o, fmaxf(land->sea_level_m, -1000) - o.z),
        .her = vec4_of(vec3_sub(look->her, o), look->has_her),
        .to_light = vec4_of(light->to_light, light->shaded),
        .direct = vec4_of_light(light->direct, light->day),
        .sky = vec4_of_light(light->sky, light->least),
        .horizon = vec4_of_light(light->horizon, 0),
        .zenith = vec4_of_light(light->zenith, 0),
        .glow = vec4_of_light(light->glow, 0),
        .to_sun = vec4_of(light->to_sun, 0),
        .awake = { (float)look->grass.awake.ix0 * GROUND_CELL_M - o.x,
                   (float)look->grass.awake.iy0 * GROUND_CELL_M - o.y,
                   GROUND_ACTIVE_COLS * GROUND_CELL_M, GROUND_ACTIVE_ROWS * GROUND_CELL_M },
        .map = { -o.x, -o.y, (float)look->grass.cols, (float)look->grass.rows },
        .wind = { look->wind_first_m.x - o.x, look->wind_first_m.y - o.y, look->wind_mean_mps.x,
                  look->wind_mean_mps.y },
        .screen = { (float)L.width, (float)L.height, (float)L.height / (2 * ORBIT_HALF_VIEW),
                    look->time_s },
        .counts = { look->sphere_count, (int32_t)look->tricks_off, 0,
                    look->dressed_by && !look->set.is_in_the_wild },
        .lit = vec4_of_light(light->lit, light->day),
        .shade = vec4_of_light(light->shade, light->lamps),
        .air = { look->air_m.x, look->air_m.y, L.work == &LIGHT,
                 (look->tricks_off & LOOK_BLOW) ? 0 : look->blow.dim },
        .fresh = { look->fresh_m - o.z, look->has_fresh, look->land.pond_level_m - o.z, 0 },
        .flood = { look->mirror_m - o.z, look->has_puddles, look->is_wet, 0 },
        .fly_light = { look->life.light_first_m.x, look->life.light_first_m.y,
                       1 / (LOOK_FLY_LIGHT_COLS * LOOK_FLY_LIGHT_CELL_M),
                       look->life.fly_count > 0 },
        .clouds = { fmodf(look->clouds.corner_m.x + o.x, CLOUD_ROUND_M),
                    fmodf(look->clouds.corner_m.y + o.y, CLOUD_ROUND_M), look->clouds.share, 0 },
        .shock = look->shock,
        .hat = look->hat,
        .hat_up = vec4_of(look->hat_up, HAT_DEEP_M),
    };
    memcpy(block.spheres, look->spheres, sizeof block.spheres);
    memcpy(block.cracks, look->cracks, sizeof block.cracks);
    add_wind(&block, look);
    add_set(&block, look);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        block.eyes[side] = vec4_of(vec3_sub(look->eyes[side], o), look->eyes_open);
    }
    glBindBuffer(GL_UNIFORM_BUFFER, L.frame_buffer);
    glBufferData(GL_UNIFORM_BUFFER, sizeof block, &block, GL_STREAM_DRAW);
}

static void add_wind(FrameBlock *block, const LookScene *look) {
    const LookGusts *gusts = &look->gusts;
    const Vec2 o = { look->origin.x, look->origin.y };
    block->gusts = (Vec4){ gusts->heading.x, gusts->heading.y,
                           gusts->first_m - vec2_dot(o, gusts->heading), 1 / LOOK_GUST_BIN_M };
    memcpy(block->over_mean, gusts->over_mean, sizeof block->over_mean);
    const float ahead_m = vec2_dot((Vec2){ look->her.x - o.x, look->her.y - o.y }, gusts->heading);
    block->wave =
        (Vec4){ look->wave.at_her_m - ahead_m, contact_reach_m(look), look->wave.lean_rad, 0 };
}

/* How far from her any of the spheres still darkens the ground: farther than that the picture does
 * not ask them. At 20 radii one takes 1/400 of the light. */
static float contact_reach_m(const LookScene *look) {
    float reach_m = 0;
    for (int32_t i = 0; i < look->sphere_count; i++) {
        const Vec4 ball = look->spheres[i]; /* from the origin */
        const Vec2 from_her = { ball.x + look->origin.x - look->her.x,
                                ball.y + look->origin.y - look->her.y };
        reach_m = fmaxf(reach_m, vec2_len(from_her) + 20 * ball.w);
    }
    return reach_m;
}

static void add_set(FrameBlock *block, const LookScene *look) {
    const Vec3 at = vec3_sub(look->set.at, look->origin);
    const Vec4 pond = look->set.pond;
    block->pond = (Vec4){ at.x + pond.x, at.y + pond.y, pond.z, pond.w };
}

/* A box round her as the sun sees it. It moves in whole texels, or the edges of the shadows would
 * crawl as she walks. */
static Mat4 shadow_matrix(const LookScene *look, float half_m) {
    const Vec3 to_light = look->light.to_light;
    const Vec3 hint = fabsf(to_light.z) > 0.95f ? (Vec3){ 0, 1, 0 } : (Vec3){ 0, 0, 1 };
    const Vec3 fwd = vec3_scale(to_light, -1), right = vec3_norm(vec3_cross(fwd, hint));
    const Vec3 up = vec3_cross(right, fwd);
    Vec3 middle = vec3_add(look->her, (Vec3){ 0, 0, 0.8f });
    const float texel_m = 2 * half_m / SHADOW_TEXELS;
    const float x = remainderf(vec3_dot(middle, right), texel_m);
    const float y = remainderf(vec3_dot(middle, up), texel_m);
    middle = vec3_sub(middle, vec3_add(vec3_scale(right, x), vec3_scale(up, y)));
    const Mat4 view = mat4_look(vec3_sub(middle, look->origin), fwd, hint);
    const Mat4 box = mat4_box(half_m, SHADOW_DEEP_M);
    return mat4_mul(&box, &view);
}

static void upload_land(const LookScene *look) {
    const Terrain *land = look->terrain;
    if (L.height_from != land->height) {
        L.height_from = land->height;
        glActiveTexture(GL_TEXTURE0 + FIRST_UNIT + UNIT_HEIGHT);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, land->posts_x, land->posts_y, 0, GL_RED, GL_FLOAT,
                     land->height);
        L.has_map = false;
    }
    if (look->land.water && L.land_made != look->land.made) {
        L.land_made = look->land.made;
        glActiveTexture(GL_TEXTURE0 + FIRST_UNIT + UNIT_GROUND);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, look->land.cols, look->land.rows, 0, GL_RED_INTEGER,
                     GL_UNSIGNED_BYTE, look->land.ground);
        glActiveTexture(GL_TEXTURE0 + FIRST_UNIT + UNIT_WATER);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16_SNORM, look->land.cols, look->land.rows, 0,
                     GL_RGBA, GL_SHORT, look->land.water);
    }
    if (L.fallen_hash != look->bamboo.planted_hash) {
        L.fallen_hash = look->bamboo.planted_hash;
        glActiveTexture(GL_TEXTURE0 + FIRST_UNIT + UNIT_FALLEN);
        glr_bamboo_fallen(&look->bamboo);
    }
    const LookGrass *grass = &look->grass;
    if (grass->map && (!L.has_map || L.map_hash != grass->map_hash)) {
        L.has_map = true;
        L.map_hash = grass->map_hash;
        glActiveTexture(GL_TEXTURE0 + FIRST_UNIT + UNIT_TUFT_MAP);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, grass->cols, grass->rows, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, grass->map);
    }
}

static void upload_mesh(MeshBuffers *buffers, const SolidMesh *mesh) {
    glBindVertexArray(buffers->mesh_vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffers->vertices);
    glBufferData(GL_ARRAY_BUFFER, mesh->vertex_count * (GLsizeiptr)sizeof(MeshVertex),
                 mesh->vertices, GL_STREAM_DRAW);
    if (!is_sent(buffers, mesh)) {
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, mesh->index_count * (GLsizeiptr)sizeof(uint32_t),
                     mesh->indices, GL_DYNAMIC_DRAW);
    }
    glBindBuffer(GL_ARRAY_BUFFER, buffers->letters);
    glBufferData(GL_ARRAY_BUFFER, mesh->letter_count * (GLsizeiptr)sizeof(MeshLetter),
                 mesh->letters, GL_STREAM_DRAW);
}

/* PERF: her forms go to the card once, and both sets of their triangles with them. A picture brings
 * their bones and the points of what bends freely: a quarter of her, and none of the triangles. */
static void upload_her(const LookScene *look) {
    const SolidMesh *mesh = &look->hero;
    if (mesh->vertex_count == 0) {
        return;
    }
    const FormBones *bones = &look->bones;
    glBindBuffer(GL_UNIFORM_BUFFER, L.bones);
    glBufferData(GL_UNIFORM_BUFFER, sizeof bones->of, bones->of, GL_STREAM_DRAW);
    glBindVertexArray(L.hero.mesh_vao);
    glBindBuffer(GL_ARRAY_BUFFER, L.hero.vertices);
    const GLsizeiptr one = sizeof(MeshVertex), index = sizeof(uint32_t);
    if (L.hero.sent_count == mesh->vertex_count) {
        glBufferSubData(GL_ARRAY_BUFFER, bones->moving_first * one,
                        (bones->moving_end - bones->moving_first) * one,
                        mesh->vertices + bones->moving_first);
        return;
    }
    L.hero.sent_count = mesh->vertex_count;
    glBufferData(GL_ARRAY_BUFFER, mesh->vertex_count * one, mesh->vertices, GL_DYNAMIC_DRAW);
    int32_t near_count, far_count;
    const uint32_t *near = forms_indices(false, &near_count);
    const uint32_t *far = forms_indices(true, &far_count);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (near_count + far_count) * index, NULL, GL_STATIC_DRAW);
    glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, near_count * index, near);
    glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, near_count * index, far_count * index, far);
}

/* whether the card has these triangles already; if not, they are noted as sent */
static bool is_sent(MeshBuffers *buffers, const SolidMesh *mesh) {
    const size_t size = (size_t)mesh->index_count * sizeof *mesh->indices;
    if (buffers->sent && buffers->sent_count == mesh->index_count &&
        memcmp(buffers->sent, mesh->indices, size) == 0) {
        return true;
    }
    if (buffers->sent_max < mesh->index_max) {
        free(buffers->sent);
        buffers->sent = malloc((size_t)mesh->index_max * sizeof *buffers->sent);
        buffers->sent_max = buffers->sent ? mesh->index_max : 0;
    }
    if (buffers->sent) { /* without it they are sent every time */
        memcpy(buffers->sent, mesh->indices, size);
        buffers->sent_count = mesh->index_count;
    }
    return false;
}

static void draw_shadows(const LookScene *look) {
    glViewport(0, 0, SHADOW_TEXELS, SHADOW_TEXELS);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2);
    for (int32_t i = 0; i < 2; i++) {
        const LookPass pass = i == 0 ? PASS_SHADOW_NEAR : PASS_SHADOW_FAR;
        glBindFramebuffer(GL_FRAMEBUFFER, L.shadow_fbo[i]);
        glClear(GL_DEPTH_BUFFER_BIT);
        draw_land(look, pass);
        draw_bodies(look, pass);
        draw_village(look, pass);
        draw_bamboo(look, pass);
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
}

static void draw_lamp_shadows(const LookScene *look) {
    const LampMesh set = { L.set.mesh_vao,
                           L.set.indices,
                           &look->set.mesh,
                           vec3_sub(look->set.at, look->origin),
                           0,
                           look->set.mesh.index_count };
    int32_t near_count, far_count; /* the coarse ones are fine enough for a shadow */
    forms_indices(false, &near_count);
    forms_indices(true, &far_count);
    const LampMesh her = { L.hero.mesh_vao, L.hero.indices, &look->hero,
                           { 0, 0, 0 },     near_count,     far_count };
    glr_lamps_draw(look, L.program[PROGRAM_LAMP_SHADOW], &set, &her);
    glBindVertexArray(L.empty_vao);
    glr_lamps_draw_ground(look, L.program[PROGRAM_LAMP_GROUND]);
    const GLuint letters = L.program[PROGRAM_LETTER_LAMPS];
    glr_lamps_light_letters(look, letters, L.set.letter_vao, L.set.letter_lamps,
                            look->set.mesh.letter_count, set.from);
    glr_lamps_light_letters(look, letters, L.things.letter_vao, L.things.letter_lamps,
                            look->things.letter_count, (Vec3){ 0, 0, 0 });
}

static void draw_picture(const LookScene *look) {
    glBindFramebuffer(GL_FRAMEBUFFER, L.samples_fbo);
    glViewport(0, 0, L.width, L.height);
    glClearColor(0.0009f, 0.0010f, 0.0018f, 1); /* as BLACK in land.glsl: deep water */
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    draw_her(look, PROGRAM_HER, PASS_PICTURE);
    draw_other_bodies(look, PASS_PICTURE);
    draw_village(look, PASS_PICTURE);
    draw_bamboo(look, PASS_PICTURE);
    draw_grass(look);
    if (!is_off(look, LOOK_OUTLINE)) {
        glEnable(GL_CULL_FACE);
        glCullFace(GL_FRONT);
        draw_her(look, PROGRAM_MESH, PASS_OUTLINE);
        glDisable(GL_CULL_FACE);
    }
    draw_land(look, PASS_PICTURE);
    if (look->terrain->sea_level_m > -1000) {
        glBindVertexArray(L.empty_vao);
        use(PROGRAM_SEA, PASS_PICTURE);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
    glBindVertexArray(L.empty_vao);
    use(PROGRAM_SKY, PASS_PICTURE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (look->has_mirror) { /* seen through the holes that still water is in the land */
        glBindVertexArray(L.empty_vao);
        use(PROGRAM_POND, PASS_PICTURE);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
    if (look->has_mirror) {
        set_mirror(true);
        draw_bodies(look, PASS_PICTURE);
        glEnable(GL_BLEND);
        draw_all_letters(look);
        glDepthMask(GL_FALSE);
        glr_life_draw_fireflies(L.program[PROGRAM_FIREFLIES], &look->life);
        glr_life_draw_koi(L.program[PROGRAM_KOI], &look->life);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        set_mirror(false);
    }
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    draw_all_letters(look);
    use(PROGRAM_SMOKE, PASS_PICTURE);
    glr_village_draw_smoke(&look->village, look->origin, place_of(PROGRAM_SMOKE, "uSmoke"));
    draw_under_bamboo(look);
    const FallPrograms falls = { L.program[PROGRAM_FALL_LEAF],   L.program[PROGRAM_FALL_BASIN],
                                 L.program[PROGRAM_FALL_STREAM], L.program[PROGRAM_FALL_SHEET],
                                 L.program[PROGRAM_FALL_WATER],  L.program[PROGRAM_FALL_POOL],
                                 L.program[PROGRAM_FALL_MIST] };
    glr_fall_draw_water(&falls, look, L.work == &LIGHT);
    glActiveTexture(GL_TEXTURE0 + FIRST_UNIT + UNIT_TOPS);
    glr_rain_draw(L.program[PROGRAM_RAIN], look, L.work->rain);
    if (!is_off(look, LOOK_SEEDS) && look->rain->rate_mm_h <= 0) { /* wet ones do not fly */
        glBindVertexArray(L.empty_vao);
        use(PROGRAM_SEEDS, PASS_PICTURE);
        glDrawArrays(GL_TRIANGLES, 0, SEEDS * VERTICES_PER_LETTER);
    }
    glr_life_draw_fireflies(L.program[PROGRAM_FIREFLIES], &look->life);
    glr_blow_draw(L.program[PROGRAM_BLOW], look);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

static void draw_village(const LookScene *look, LookPass pass) {
    use(PROGRAM_VILLAGE, pass);
    glr_village_draw(&look->village, look->origin, place_of(PROGRAM_VILLAGE, "uFrom"));
}

static void set_mirror(bool is_on) {
    static const ProgramId MIRRORED[] = { PROGRAM_MESH, PROGRAM_THINGS, PROGRAM_FIREFLIES,
                                          PROGRAM_FALL_ROCK };
    for (size_t i = 0; i < sizeof MIRRORED / sizeof MIRRORED[0]; i++) {
        use(MIRRORED[i], PASS_PICTURE);
        glUniform1f(place_of(MIRRORED[i], "uMirror"), is_on);
    }
}

static void draw_land(const LookScene *look, LookPass pass) {
    glBindVertexArray(L.empty_vao);
    /* where people keep the ground it is paved */
    const bool is_wild = pass == PASS_PICTURE && (!look->dressed_by || look->set.is_in_the_wild);
    const ProgramId program = is_wild ? PROGRAM_WILD_LAND : PROGRAM_LAND;
    use(program, pass);
    const GLint ring_at = place_of(program, "uRing");
    const Vec3 middle = pass == PASS_PICTURE ? look->camera.eye : look->her;
    for (int32_t ring = 0; ring < RINGS; ring++) {
        const float square_m = RING_CELL_M * (float)(1 << ring), snap_m = 2 * square_m;
        const Vec2 at = { roundf(middle.x / snap_m) * snap_m, roundf(middle.y / snap_m) * snap_m };
        glUniform4f(ring_at, at.x - look->origin.x, at.y - look->origin.y, square_m, ring > 0);
        glDrawArrays(GL_TRIANGLES, 0, RING_SQUARES * RING_SQUARES * 6);
        if (pass == PASS_SHADOW_NEAR || (pass == PASS_SHADOW_FAR && ring == 2)) {
            break;
        }
    }
}

static void draw_bodies(const LookScene *look, LookPass pass) {
    if (pass != PASS_SHADOW_FAR) { /* too coarse for her: she would shade herself */
        draw_her(look, PROGRAM_MESH, pass);
    }
    draw_other_bodies(look, pass);
}

static void draw_other_bodies(const LookScene *look, LookPass pass) {
    draw_mesh(&L.things, &look->things, (Vec3){ 0, 0, 0 }, pass);
    draw_mesh(&L.set, &look->set.mesh, vec3_sub(look->set.at, look->origin), pass);
    use(PROGRAM_FALL_ROCK, pass);
    glr_fall_draw_rock(L.program[PROGRAM_FALL_ROCK], look, pass == PASS_PICTURE);
}

static void draw_mesh(const MeshBuffers *buffers, const SolidMesh *mesh, Vec3 from, LookPass pass) {
    use(PROGRAM_MESH, pass);
    glUniform3f(place_of(PROGRAM_MESH, "uFrom"), from.x, from.y, from.z);
    glBindVertexArray(buffers->mesh_vao);
    glDrawElements(GL_TRIANGLES, mesh->index_count, GL_UNSIGNED_INT, NULL);
}

static void draw_all_letters(const LookScene *look) {
    draw_things(&L.things, &look->things, (Vec3){ 0, 0, 0 });
    draw_things(&L.set, &look->set.mesh, vec3_sub(look->set.at, look->origin));
}

static void draw_things(const MeshBuffers *buffers, const SolidMesh *mesh, Vec3 from) {
    use(PROGRAM_THINGS, PASS_PICTURE);
    glUniform3f(place_of(PROGRAM_THINGS, "uFrom"), from.x, from.y, from.z);
    glBindVertexArray(buffers->letter_vao);
    glDrawArraysInstanced(GL_TRIANGLES, 0, VERTICES_PER_LETTER, mesh->letter_count);
}

/* What her letters are chosen by: her light and her forms as the eye sees them, a pixel each. */
static void draw_her_under(const LookScene *look) {
    static const float NO_LIGHT[4] = { 0, 0, 0, 0 }, NOBODY[4] = { 0, 0, 1000, 0 };
    glBindFramebuffer(GL_FRAMEBUFFER, L.her_fbo);
    glViewport(0, 0, L.width, L.height);
    glClearBufferfv(GL_COLOR, 0, NO_LIGHT);
    glClearBufferfv(GL_COLOR, 1, NOBODY);
    glClear(GL_DEPTH_BUFFER_BIT);
    draw_her(look, PROGRAM_HER_UNDER, PASS_PICTURE);
}

/* and the men who are drawn as she is; no bones carry them */
static void draw_her(const LookScene *look, ProgramId id, LookPass pass) {
    use(id, pass);
    if (id == PROGRAM_MESH) {
        glUniform3f(place_of(id, "uFrom"), 0, 0, 0);
    }
    if (look->folk.index_count > 0) {
        glBindVertexArray(L.folk.mesh_vao);
        glDrawElements(GL_TRIANGLES, look->folk.index_count, GL_UNSIGNED_INT, NULL);
    }
    if (look->hero.vertex_count == 0) {
        return;
    }
    const float away_m = vec3_len(vec3_sub(look->camera.eye, look->her));
    const bool is_far = pass == PASS_SHADOW_NEAR || /* its texels are coarser than her hairs */
                        (float)L.height / (2 * ORBIT_HALF_VIEW) < HER_FAR_PX_PER_M * away_m;
    int32_t near_count, count;
    forms_indices(false, &near_count);
    forms_indices(is_far, &count);
    glBindVertexArray(L.hero.mesh_vao);
    glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT,
                   (const void *)(is_far ? (size_t)near_count * sizeof(uint32_t) : 0));
}

static void draw_grass(const LookScene *look) {
    if (is_off(look, LOOK_GRASS)) {
        return;
    }
    const float far_m = vec3_len(vec3_sub(look->camera.eye, look->her));
    const float picture_m = 2 * ORBIT_HALF_VIEW * far_m;
    const float share = fminf(ALL_BLADES_M / picture_m, 1);
    const int32_t blades = (int32_t)(BLADES_ON_A_TILE * share * L.work->blades);
    use(PROGRAM_GRASS, PASS_PICTURE);
    glBindVertexArray(L.grass_vao);
    glUniform1f(place_of(PROGRAM_GRASS, "uBigger"), L.work->bigger / sqrtf(share));
    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glUniform1i(place_of(PROGRAM_GRASS, "uUpright"), blades);
    const int32_t all = (int32_t)(LYING_ON_A_TILE * (float)blades);
    glDrawElementsInstanced(GL_TRIANGLES, all * INDICES_PER_BLADE, GL_UNSIGNED_SHORT, NULL,
                            look->tile_count);
    use(PROGRAM_CLIPPINGS, PASS_PICTURE);
    glr_clippings_draw(&look->clippings);
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
}

static void draw_bamboo(const LookScene *look, LookPass pass) {
    static const BambooGroup GROUP[] = { BAMBOO_IN_SIGHT, BAMBOO_SHADES_NEAR, BAMBOO_SHADES_FAR };
    const LookCulms culms = look->bamboo.group[GROUP[pass]];
    const BambooLeafage leafage = leafage_of(look, pass);
    use(PROGRAM_BAMBOO, pass);
    glr_bamboo_draw(L.program[PROGRAM_BAMBOO], BAMBOO_STEMS, culms, leafage);
    glr_bamboo_draw(L.program[PROGRAM_BAMBOO], BAMBOO_LEAVES, culms, leafage);
    if (pass == PASS_PICTURE) { /* too thin to throw a shadow */
        glr_bamboo_draw(L.program[PROGRAM_BAMBOO], BAMBOO_TWIGS, culms, leafage);
    }
}

/* what lies there, blended over the land */
static void draw_under_bamboo(const LookScene *look) {
    const LookCulms culms = look->bamboo.group[BAMBOO_IN_SIGHT];
    const BambooLeafage leafage = leafage_of(look, PASS_PICTURE);
    use(PROGRAM_BAMBOO, PASS_PICTURE);
    glr_bamboo_draw(L.program[PROGRAM_BAMBOO], BAMBOO_LITTER, culms, leafage);
}

/* From far off fewer and larger leaves: as many signs in the picture, and as much roof. */
static BambooLeafage leafage_of(const LookScene *look, LookPass pass) {
    if (pass == PASS_SHADOW_NEAR) { /* seen sharply: each its own shadow */
        return (BambooLeafage){ 1, 1 };
    }
    if (pass != PASS_PICTURE) {
        return (BambooLeafage){ BAMBOO_SHADOW_LEAVES, 1.7f };
    }
    const float far_m = vec3_len(vec3_sub(look->camera.eye, look->her));
    const float share = clampf(BAMBOO_ALL_LEAVES_M / far_m, 0.6f, 1) * L.work->blades;
    return (BambooLeafage){ share, 1 / sqrtf(share) };
}

static void develop(const LookScene *look, const GlrLayer *text, GlrTarget target) {
    const bool is_air_lit = look->light.lamps > 0 && !is_off(look, LOOK_AIR);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, L.samples_fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, L.picture_fbo);
    glBlitFramebuffer(0, 0, L.width, L.height, 0, 0, L.width, L.height,
                      GL_COLOR_BUFFER_BIT | (is_air_lit ? GL_DEPTH_BUFFER_BIT : 0), GL_NEAREST);
    glBindVertexArray(L.empty_vao);
    use(PROGRAM_GLOW, PASS_PICTURE);
    glr_glow_draw(L.program[PROGRAM_GLOW]);
    glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffer);
    glViewport((GLint)target.x, (GLint)target.y, (GLsizei)target.w, (GLsizei)target.h);
    use(PROGRAM_DEVELOP, PASS_PICTURE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    use(PROGRAM_OVERLAY, PASS_PICTURE);
    glUniform4f(place_of(PROGRAM_OVERLAY, "uView"), target.x, target.y, target.w, target.h);
    glUniform3f(place_of(PROGRAM_OVERLAY, "uPlace"), (float)L.width, (float)L.height,
                1 - text->dim_below);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_BLEND);
}

static void use(ProgramId id, LookPass pass) {
    glUseProgram(L.program[id]);
    glUniform1i(place_of(id, "uPass"), pass);
}

static GLint place_of(ProgramId id, const char *name) {
    return glGetUniformLocation(L.program[id], name);
}

static bool is_off(const LookScene *look, uint32_t trick) {
    return (look->tricks_off & trick) != 0;
}
