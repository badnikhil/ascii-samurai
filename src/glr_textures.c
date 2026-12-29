#include "glr_textures.h"

#include <stdlib.h>
#include <string.h>

#include "glr_bamboo.h"
#include "glr_frame.h"
#include "glr_life.h"
#include "ground_material.h"
#include "look_grain.h"
#include "look_squares.h"

#define PATH_CHARS 64
#define STREWN_LAYERS (COMBED_LAYER + 1)
#define LETTER_W 24
#define LETTER_H 48

typedef char each_ground_has_two_layers[COMBED_LAYER == 2 * GROUND_MATERIALS ? 1 : -1];

static struct {
    GLuint texture[UNIT_COUNT];
    GLuint far_shadow_spare;
    GLuint plain; /* reads a shadow map as heights */
    int32_t text_cols, text_rows;
    uint32_t fallen_hash;     /* of the bamboo whose leaves uFallen holds */
    const float *height_from; /* the terrain that uHeight holds */
    uint32_t land_made;       /* and the LookLand of uGround and uWater */
    uint32_t map_hash;
    uint32_t yards_made;  /* of the LookYards */
    uint32_t shelter_key, shelter_changes; /* of the Snow whose uShelter it is */
    bool has_map;
} T;

static void grain_init(void);
static void clouds_init(void);
static void land_textures_init(void);
static void target_textures_init(const GlrTextureSizes *sizes);
static void shadow_map_init(LookUnit unit, int32_t texels);
static bool glyphs_init(void);
static void flat_texture(int32_t unit, GLint filter);
static void upload_land(const LookScene *look);
static void upload_squares(const LookLand *land, float sea_level_m);

bool glr_textures_init(const GlrTextureSizes *sizes) {
    memset(&T, 0, sizeof T);
    T.text_cols = sizes->text_cols;
    T.text_rows = sizes->text_rows;
    glGenTextures(UNIT_COUNT, T.texture);
    grain_init();
    clouds_init();
    land_textures_init();
    flat_texture(UNIT_TOPS, GL_NEAREST);
    flat_texture(UNIT_YARDS, GL_LINEAR);
    flat_texture(UNIT_CELLS, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, T.text_cols, T.text_rows, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 NULL);
    target_textures_init(sizes);
    flat_texture(UNIT_FLY_LIGHT, GL_LINEAR);
    glr_life_light_init();
    return glyphs_init();
}

bool glr_textures_strew(GLuint empty_vao) {
    glr_unit_activate(UNIT_STREWN);
    glBindTexture(GL_TEXTURE_2D_ARRAY, T.texture[UNIT_STREWN]);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RG8, STREWN_TEXELS, STREWN_TEXELS, STREWN_LAYERS, 0,
                 GL_RG, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    GLuint fbo;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, STREWN_TEXELS, STREWN_TEXELS);
    glBindVertexArray(empty_vao);
    glr_program_use(PROGRAM_STREWN, PASS_PICTURE);
    bool ok = true;
    for (int32_t layer = 0; layer < STREWN_LAYERS && ok; layer++) {
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, T.texture[UNIT_STREWN], 0,
                                  layer);
        ok = glr_fbo_is_whole("signs of the ground");
        glUniform1i(glr_program_place(PROGRAM_STREWN, "uLayer"), layer);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    return ok;
}

void glr_textures_shutdown(void) {
    glDeleteTextures(UNIT_COUNT, T.texture);
    glDeleteTextures(1, &T.far_shadow_spare);
    glDeleteSamplers(1, &T.plain);
    memset(&T, 0, sizeof T);
}

GLuint glr_texture_of(LookUnit unit) {
    return T.texture[unit];
}

GLuint glr_far_shadow_spare(void) {
    return T.far_shadow_spare;
}

void glr_textures_swap_far_shadow(void) {
    const GLuint read = T.far_shadow_spare;
    T.far_shadow_spare = T.texture[UNIT_SHADOW_FAR];
    T.texture[UNIT_SHADOW_FAR] = read;
    glr_unit_activate(UNIT_SHADOW_FAR);
    glBindTexture(GL_TEXTURE_2D, read);
    glr_unit_activate(UNIT_FAR_DEEP);
    glBindTexture(GL_TEXTURE_2D, read);
}

void glr_textures_bind(void) {
    for (int32_t i = 0; i < UNIT_COUNT; i++) {
        glr_unit_activate((LookUnit)i);
        const bool is_array = i == UNIT_GLYPHS || i == UNIT_STREWN;
        glBindTexture(is_array          ? GL_TEXTURE_2D_ARRAY
                      : i == UNIT_DEPTH ? GL_TEXTURE_2D_MULTISAMPLE
                                        : GL_TEXTURE_2D,
                      T.texture[i]);
    }
    for (int32_t i = 0; i < 2; i++) {
        glr_unit_activate((LookUnit)(UNIT_NEAR_DEEP + i));
        glBindTexture(GL_TEXTURE_2D, T.texture[UNIT_SHADOW_NEAR + i]);
        glBindSampler(FIRST_UNIT + UNIT_NEAR_DEEP + (GLuint)i, T.plain);
    }
}

void glr_textures_upload(const LookScene *look) {
    upload_land(look);
    glr_unit_activate(UNIT_TUFT_NEAR);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GROUND_ACTIVE_COLS, GROUND_ACTIVE_ROWS, GL_RGBA,
                    GL_UNSIGNED_BYTE, look->grass.near);
    glr_unit_activate(UNIT_LEAN);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GROUND_ACTIVE_COLS, GROUND_ACTIVE_ROWS, GL_RG, GL_SHORT,
                    look->grass.lean);
    if (look->is_wet || look->is_burnt) { /* else no shader asks for it */
        glr_unit_activate(UNIT_RAIN_ON_LAND);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GROUND_ACTIVE_COLS, GROUND_ACTIVE_ROWS, GL_RGBA,
                        GL_UNSIGNED_BYTE, look->wet);
    }
    glr_unit_activate(UNIT_WIND);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, WIND_NODES, WIND_NODES, GL_RG, GL_FLOAT, look->wind);
}

void glr_unit_activate(LookUnit unit) {
    glActiveTexture(GL_TEXTURE0 + FIRST_UNIT + (GLenum)unit);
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

static void land_textures_init(void) {
    flat_texture(UNIT_HEIGHT, GL_LINEAR);
    flat_texture(UNIT_TUFT_MAP, GL_NEAREST);
    /* plain earth without water, should there be no memory for the land */
    static const uint8_t EARTH = GROUND_EARTH;
    static const int16_t DRY[4] = { -INT16_MAX, 0, 0, 0 };
    flat_texture(UNIT_GROUND, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, 1, 1, 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, &EARTH);
    static const uint8_t ALL_WILD = LAND_WILD;
    flat_texture(UNIT_SQUARES, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, 1, 1, 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, &ALL_WILD);
    flat_texture(UNIT_WATER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16_SNORM, 1, 1, 0, GL_RGBA, GL_SHORT, DRY);
    flat_texture(UNIT_TUFT_NEAR, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, GROUND_ACTIVE_COLS, GROUND_ACTIVE_ROWS, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, NULL);
    flat_texture(UNIT_LEAN, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16_SNORM, GROUND_ACTIVE_COLS, GROUND_ACTIVE_ROWS, 0, GL_RG,
                 GL_SHORT, NULL);
    flat_texture(UNIT_RAIN_ON_LAND, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, GROUND_ACTIVE_COLS, GROUND_ACTIVE_ROWS, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, NULL);
    static const uint8_t NOTHING = 0; /* no bamboo: no leaves lie anywhere */
    flat_texture(UNIT_FALLEN, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 1, 1, 0, GL_RED, GL_UNSIGNED_BYTE, &NOTHING);
    flat_texture(UNIT_SHELTER, GL_LINEAR);
    flat_texture(UNIT_WIND, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG32F, WIND_NODES, WIND_NODES, 0, GL_RG, GL_FLOAT, NULL);
}

static void target_textures_init(const GlrTextureSizes *sizes) {
    const int32_t width = sizes->width, height = sizes->height;
    glGenSamplers(1, &T.plain);
    glSamplerParameteri(T.plain, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glSamplerParameteri(T.plain, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glSamplerParameteri(T.plain, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(T.plain, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    shadow_map_init(UNIT_SHADOW_NEAR, SHADOW_NEAR_TEXELS);
    shadow_map_init(UNIT_SHADOW_FAR, SHADOW_FAR_TEXELS);
    T.far_shadow_spare = T.texture[UNIT_SHADOW_FAR];
    glGenTextures(1, &T.texture[UNIT_SHADOW_FAR]);
    shadow_map_init(UNIT_SHADOW_FAR, SHADOW_FAR_TEXELS);
    flat_texture(UNIT_PICTURE, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R11F_G11F_B10F, width, height, 0, GL_RGB, GL_FLOAT, NULL);
    flat_texture(UNIT_SKY, GL_LINEAR);
    flat_texture(UNIT_SKY_SHADE, GL_LINEAR);
    /* PERF: read as it was drawn. A copy with one sample for each pixel cost 0.16 ms. */
    glr_unit_activate(UNIT_DEPTH);
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, T.texture[UNIT_DEPTH]);
    glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, sizes->samples, GL_DEPTH_COMPONENT32F, width,
                            height, GL_TRUE);
    for (int32_t unit = UNIT_HER_LIGHT; unit <= UNIT_HER_FORM; unit++) {
        flat_texture(unit, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, NULL);
    }
}

static void shadow_map_init(LookUnit unit, int32_t texels) {
    flat_texture((int32_t)unit, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, texels, texels, 0, GL_DEPTH_COMPONENT,
                 GL_FLOAT, NULL);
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
    glr_unit_activate(UNIT_GLYPHS);
    glBindTexture(GL_TEXTURE_2D_ARRAY, T.texture[UNIT_GLYPHS]);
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

static void flat_texture(int32_t unit, GLint filter) {
    glr_unit_activate((LookUnit)unit);
    glBindTexture(GL_TEXTURE_2D, T.texture[unit]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

static void upload_land(const LookScene *look) {
    const Terrain *land = look->terrain;
    if (T.height_from != land->height) {
        T.height_from = land->height;
        glr_unit_activate(UNIT_HEIGHT);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, land->posts_x, land->posts_y, 0, GL_RED, GL_FLOAT,
                     land->height);
        glGenerateMipmap(GL_TEXTURE_2D); /* for glr_mist.c; all others read the finest */
        T.has_map = false;
    }
    if (look->land.water && T.land_made != look->land.made) {
        T.land_made = look->land.made;
        glr_unit_activate(UNIT_GROUND);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, look->land.cols, look->land.rows, 0, GL_RED_INTEGER,
                     GL_UNSIGNED_BYTE, look->land.ground);
        glr_unit_activate(UNIT_WATER);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16_SNORM, look->land.cols, look->land.rows, 0,
                     GL_RGBA, GL_SHORT, look->land.water);
        upload_squares(&look->land, land->sea_level_m);
    }
    if (T.fallen_hash != look->bamboo.planted_hash) {
        T.fallen_hash = look->bamboo.planted_hash;
        glr_unit_activate(UNIT_FALLEN);
        glr_bamboo_fallen(&look->bamboo);
    }
    if (look->yards.cells && T.yards_made != look->yards.made) {
        T.yards_made = look->yards.made;
        glr_unit_activate(UNIT_YARDS);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, LOOK_YARDS_CELLS, LOOK_YARDS_CELLS, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, look->yards.cells);
    }
    if (T.shelter_key != look->snow->shelter_key ||
        T.shelter_changes != look->snow->shelter_changes) {
        T.shelter_key = look->snow->shelter_key;
        T.shelter_changes = look->snow->shelter_changes;
        glr_unit_activate(UNIT_SHELTER);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SNOW_SHELTER_CELLS, SNOW_SHELTER_CELLS, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, look->snow->shelter);
    }
    const LookGrass *grass = &look->grass;
    if (grass->map && (!T.has_map || T.map_hash != grass->map_hash)) {
        T.has_map = true;
        T.map_hash = grass->map_hash;
        glr_unit_activate(UNIT_TUFT_MAP);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, grass->cols, grass->rows, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, grass->map);
    }
}

static void upload_squares(const LookLand *land, float sea_level_m) {
    LookSquares squares;
    if (!look_squares_make(&squares, land, sea_level_m)) { /* all of it is wild then */
        return;
    }
    glr_unit_activate(UNIT_SQUARES);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    int32_t lod = 0;
    do {
        glTexImage2D(GL_TEXTURE_2D, lod++, GL_R8UI, squares.side, squares.side, 0, GL_RED_INTEGER,
                     GL_UNSIGNED_BYTE, squares.land);
    } while (look_squares_halve(&squares));
    look_squares_free(&squares);
}
