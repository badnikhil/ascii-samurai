#include "glr_look.h"

#include <string.h>

#include "glr_bamboo.h"
#include "glr_blow.h"
#include "glr_clippings.h"
#include "glr_deer.h"
#include "glr_fall.h"
#include "glr_frame.h"
#include "glr_gl.h"
#include "glr_glow.h"
#include "glr_grass.h"
#include "glr_lamps.h"
#include "glr_land.h"
#include "glr_life.h"
#include "glr_mesh.h"
#include "glr_overlay.h"
#include "glr_people.h"
#include "glr_programs.h"
#include "glr_rain.h"
#include "glr_rays.h"
#include "glr_sky_shade.h"
#include "glr_rings.h"
#include "glr_sky.h"
#include "glr_snow.h"
#include "glr_textures.h"
#include "glr_trees.h"
#include "glr_village.h"
#include "hero_mesh.h"

#define VERTICES_PER_LETTER 6
#define SEEDS 420

typedef struct {
    int32_t samples;      /* per pixel */
    float blades, bigger; /* how many of the blades of grass, and how much larger their letters */
    float rain;           /* how many of the signs of the rain */
    int32_t lamp_texels;  /* of the shadows of a lamp */
    /* PERF: for the shaders: what a program knows from the start costs it nothing to ask */
    const char *defined;
} LookWork;
/* clang-format off */
static const LookWork FULL = { 4, 1, 1, 1, 512,
                               "#define IS_LIGHT false\n#define LAMP_TAPS_PER_PIXEL 4\n" };
static const LookWork LIGHT = { 2, 0.25f, 1.50f, 0.5f, 256,
                                "#define IS_LIGHT true\n#define LAMP_TAPS_PER_PIXEL 1\n" };
/* clang-format on */

static struct {
    bool is_on;
    int32_t width, height;
    const LookWork *work;
    GLuint shadow_fbo[2], samples_fbo, samples_colour, samples_depth, picture_fbo;
    GLuint her_fbo, her_depth;
    GLuint empty_vao;
    MeshBuffers hero, folk, things, set;
    void (*set_from)(LookSet *set); /* whose set the card has */
} L;

static bool targets_init(void);
static bool shadow_targets_init(void);
static bool samples_target_init(void);
static bool picture_target_init(void);
static bool her_target_init(void);
static void buffers_init(void);
static void upload(const LookScene *look);
static void draw_sky_shade(const LookScene *look);
static void draw_shadows(const LookScene *look);
static void draw_lamp_shadows(const LookScene *look);
static void draw_picture(const LookScene *look);
static bool sees_sky(const OrbitView *camera);
static void draw_mirrored(const LookScene *look);
static void draw_blended(const LookScene *look);
static void draw_bodies(const LookScene *look, LookPass pass);
static void draw_other_bodies(const LookScene *look, LookPass pass);
static void draw_mesh(const MeshBuffers *buffers, const SolidMesh *mesh, Vec3 from, LookPass pass);
static void draw_all_letters(const LookScene *look);
static void draw_village(const LookScene *look, LookPass pass);
static void draw_things(const MeshBuffers *buffers, const SolidMesh *mesh, Vec3 from);
static void draw_her_under(const LookScene *look);
static void draw_people(const LookScene *look, ProgramId id, LookPass pass);
static void develop(const LookScene *look, const GlrLayer *text, GlrTarget target);
static bool is_off(const LookScene *look, uint32_t trick);

bool glr_look_init(const GlrLookConfig *config) {
    memset(&L, 0, sizeof L);
    L.is_on = true;
    L.width = config->width;
    L.height = config->height;
    L.work = config->detail == DETAIL_LIGHT ? &LIGHT : &FULL;
    const GlrTextureSizes sizes = { config->width, config->height, config->text_cols,
                                    config->text_rows };
    const bool has_textures = glr_textures_init(&sizes);
    buffers_init();
    if (!has_textures || !targets_init() ||
        !glr_lamps_init(FIRST_UNIT + UNIT_LAMPS, L.work->lamp_texels) ||
        !glr_programs_init(L.work->defined, glr_frame_bytes()) ||
        !glr_textures_strew(L.empty_vao) || !glr_trees_init() || !glr_gl_ok("the 3D picture")) {
        glr_look_shutdown();
        return false;
    }
    return true;
}

void glr_look_draw(const LookScene *look, const GlrLayer *text, GlrTarget target) {
    glr_textures_bind();
    upload(look);
    glBindVertexArray(L.empty_vao);
    glr_rings_step(look);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    draw_sky_shade(look);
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
    glr_programs_shutdown();
    glr_textures_shutdown();
    glr_frame_shutdown();
    glr_bones_shutdown();
    const GLuint fbos[] = { L.shadow_fbo[0], L.shadow_fbo[1], L.samples_fbo, L.picture_fbo,
                            L.her_fbo };
    glDeleteFramebuffers(sizeof fbos / sizeof fbos[0], fbos);
    const GLuint renderbuffers[] = { L.samples_colour, L.samples_depth, L.her_depth };
    glDeleteRenderbuffers(3, renderbuffers);
    glDeleteVertexArrays(1, &L.empty_vao);
    glr_mesh_shutdown(&L.hero);
    glr_mesh_shutdown(&L.folk);
    glr_mesh_shutdown(&L.things);
    glr_mesh_shutdown(&L.set);
    glr_grass_shutdown();
    glr_land_shutdown();
    glr_clippings_shutdown();
    glr_rain_shutdown();
    glr_snow_shutdown();
    glr_village_shutdown();
    glr_life_shutdown();
    glr_blow_shutdown();
    glr_bamboo_shutdown();
    glr_trees_shutdown();
    glr_glow_shutdown();
    glr_rays_shutdown();
    glr_sky_shade_shutdown();
    glr_rings_shutdown();
    glr_sky_shutdown();
    glr_fall_shutdown();
    glr_deer_shutdown();
    memset(&L, 0, sizeof L);
}

static bool targets_init(void) {
    return shadow_targets_init() && samples_target_init() && picture_target_init() &&
           glr_glow_init(FIRST_UNIT + UNIT_GLOW, L.width, L.height) &&
           glr_rays_init(L.width, L.height) && glr_rings_init() && glr_sky_shade_init() &&
           glr_sky_init(FIRST_UNIT + UNIT_GLOW, L.width, L.height) && her_target_init();
}

static bool shadow_targets_init(void) {
    glGenFramebuffers(2, L.shadow_fbo);
    for (int32_t i = 0; i < 2; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, L.shadow_fbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                               glr_texture_of(UNIT_SHADOW_NEAR + i), 0);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        if (!glr_fbo_is_whole("shadow")) {
            return false;
        }
    }
    return true;
}

static bool samples_target_init(void) {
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
    return glr_fbo_is_whole("samples");
}

static bool picture_target_init(void) {
    glGenFramebuffers(1, &L.picture_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, L.picture_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           glr_texture_of(UNIT_PICTURE), 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                           glr_texture_of(UNIT_DEPTH), 0);
    return glr_fbo_is_whole("picture");
}

static bool her_target_init(void) {
    glGenFramebuffers(1, &L.her_fbo);
    glGenRenderbuffers(1, &L.her_depth);
    glBindFramebuffer(GL_FRAMEBUFFER, L.her_fbo);
    glBindRenderbuffer(GL_RENDERBUFFER, L.her_depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT32F, L.width, L.height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, L.her_depth);
    static const GLenum TARGETS[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
    for (int32_t i = 0; i < 2; i++) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, TARGETS[i], GL_TEXTURE_2D,
                               glr_texture_of(UNIT_HER_LIGHT + i), 0);
    }
    glDrawBuffers(2, TARGETS);
    return glr_fbo_is_whole("her");
}

static void buffers_init(void) {
    glGenVertexArrays(1, &L.empty_vao);
    glr_frame_init();
    glr_bones_init();
    glr_mesh_init(&L.hero);
    glr_mesh_init(&L.folk);
    glr_mesh_split(&L.hero);
    glr_mesh_split(&L.folk);
    glr_mesh_init(&L.things);
    glr_mesh_init(&L.set);
    glr_grass_init();
    glr_land_init();
    glr_clippings_init();
    glr_rain_init();
    glr_snow_init();
    glr_village_init();
    glr_life_init();
    glr_blow_init();
    glr_bamboo_init();
    glr_fall_init();
    glr_deer_init();
    glBindVertexArray(L.empty_vao);
}

static void upload(const LookScene *look) {
    glr_frame_upload(look, L.width, L.height);
    glr_lamps_upload(look);
    glr_textures_upload(look);
    glr_unit_activate(UNIT_FLY_LIGHT);
    glr_life_upload_light(&look->life);
    glr_fall_upload(look, FIRST_UNIT + UNIT_FALL);
    glr_mesh_upload_her(&L.hero, look);
    glr_mesh_upload_folk(&L.folk, look);
    glr_mesh_upload(&L.things, &look->things);
    if (L.set_from != look->dressed_by) {
        glr_mesh_upload(&L.set, &look->set.mesh);
        L.set_from = look->dressed_by;
    }
    glr_deer_upload(look);
    glr_bamboo_upload(&look->bamboo);
    glr_trees_upload(&look->trees);
    glr_grass_upload(look);
}

/* What stands there for years; she and the men do not. */
static void draw_sky_shade(const LookScene *look) {
    Mat4 from_above;
    if (is_off(look, LOOK_SKYSHADE) || !glr_sky_shade_begin(look, &from_above)) {
        return;
    }
    glr_frame_lend_shadow(&from_above);
    draw_other_bodies(look, PASS_SHADOW_NEAR);
    draw_village(look, PASS_SHADOW_NEAR);
    glr_bamboo_draw(look, PASS_SHADOW_NEAR, L.work->blades);
    glBindVertexArray(L.empty_vao);
    glr_sky_shade_make();
    glr_frame_lend_shadow(NULL);
}

static void draw_shadows(const LookScene *look) {
    glViewport(0, 0, SHADOW_TEXELS, SHADOW_TEXELS);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2);
    for (int32_t i = 0; i < 2; i++) {
        const LookPass pass = i == 0 ? PASS_SHADOW_NEAR : PASS_SHADOW_FAR;
        glBindFramebuffer(GL_FRAMEBUFFER, L.shadow_fbo[i]);
        glClear(GL_DEPTH_BUFFER_BIT);
        glr_land_draw(look, pass);
        draw_bodies(look, pass);
        draw_village(look, pass);
        glr_bamboo_draw(look, pass, L.work->blades);
        if (!is_off(look, LOOK_TREES)) {
            glr_program_use(PROGRAM_TREE_SHADOW, pass);
            glr_trees_draw_shadows(glr_program(PROGRAM_TREE_SHADOW), &look->trees, i);
        }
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
    glr_lamps_draw(look, glr_program(PROGRAM_LAMP_SHADOW), &set, &her);
    glBindVertexArray(L.empty_vao);
    glr_lamps_draw_ground(look, glr_program(PROGRAM_LAMP_GROUND));
    const GLuint letters = glr_program(PROGRAM_LETTER_LAMPS);
    glr_lamps_light_letters(look, letters, L.set.letter_vao, L.set.letter_lamps,
                            look->set.mesh.letter_count, set.from);
    glr_lamps_light_letters(look, letters, L.things.letter_vao, L.things.letter_lamps,
                            look->things.letter_count, (Vec3){ 0, 0, 0 });
}

static void draw_picture(const LookScene *look) {
    const bool has_sky = sees_sky(&look->camera);
    const bool is_mirrored = look->terrain->sea_level_m > -1000 || glr_rays_has_mirror(look);
    if ((has_sky || is_mirrored) && !is_off(look, LOOK_SKY)) {
        glBindVertexArray(L.empty_vao);
        glr_sky_make(glr_program(PROGRAM_SKY), look, has_sky);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, L.samples_fbo);
    glViewport(0, 0, L.width, L.height);
    glClearColor(0.0009f, 0.0010f, 0.0018f, 1); /* as BLACK in land.glsl: deep water */
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    draw_people(look, PROGRAM_HER, PASS_PICTURE);
    draw_other_bodies(look, PASS_PICTURE);
    draw_village(look, PASS_PICTURE);
    glr_bamboo_draw(look, PASS_PICTURE, L.work->blades);
    if (!is_off(look, LOOK_TREES)) {
        glr_program_use(PROGRAM_TREE_BODY, PASS_PICTURE);
        glr_trees_draw_bodies(glr_program(PROGRAM_TREE_BODY), &look->trees);
        glr_program_use(PROGRAM_TREE_SIGNS, PASS_PICTURE);
        glr_trees_draw_signs(glr_program(PROGRAM_TREE_SIGNS), &look->trees);
    }
    if (!is_off(look, LOOK_GRASS)) {
        glr_grass_draw(look, L.work->blades, L.work->bigger);
    }
    if (!is_off(look, LOOK_OUTLINE)) {
        glEnable(GL_CULL_FACE);
        glCullFace(GL_FRONT);
        draw_people(look, PROGRAM_MESH, PASS_OUTLINE);
        glr_deer_draw(look, PASS_OUTLINE);
        glDisable(GL_CULL_FACE);
    }
    glr_land_draw(look, PASS_PICTURE);
    glr_snow_draw_prints(glr_program(PROGRAM_FOOTPRINTS), look);
    if (look->terrain->sea_level_m > -1000) {
        glBindVertexArray(L.empty_vao);
        glr_program_use(PROGRAM_SEA, PASS_PICTURE);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
    if (has_sky) {
        glBindVertexArray(L.empty_vao);
        glr_sky_draw(glr_program(PROGRAM_SKY), look);
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (look->has_mirror) { /* seen through the holes that still water is in the land */
        glBindVertexArray(L.empty_vao);
        glr_program_use(PROGRAM_POND, PASS_PICTURE);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        draw_mirrored(look);
    }
    draw_blended(look);
}

/* whether the uppermost row of the picture looks over the horizon: sky.glsl draws nothing below it
 */
static bool sees_sky(const OrbitView *camera) {
    return camera->fwd.z + camera->half_view * fabsf(camera->up.z) > -0.02f;
}

/* what still water shows */
static void draw_mirrored(const LookScene *look) {
    glr_programs_mirror(true);
    if (is_off(look, LOOK_RAYS)) {
        draw_bodies(look, PASS_PICTURE);
        glEnable(GL_BLEND);
        draw_all_letters(look);
    }
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glr_life_draw_fireflies(glr_program(PROGRAM_FIREFLIES), &look->life);
    glr_life_draw_koi(glr_program(PROGRAM_KOI), &look->life);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glr_programs_mirror(false);
}

/* what the solid picture shows through */
static void draw_blended(const LookScene *look) {
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    draw_all_letters(look);
    if (!is_off(look, LOOK_CATCH)) {
        glr_life_draw_catch(glr_program(PROGRAM_KOI), &look->life);
    }
    glr_program_use(PROGRAM_SMOKE, PASS_PICTURE);
    glr_village_draw_smoke(&look->village, look->origin,
                           glr_program_place(PROGRAM_SMOKE, "uSmoke"));
    glr_bamboo_draw_litter(look, L.work->blades);
    const FallPrograms falls = { glr_program(PROGRAM_FALL_LEAF),   glr_program(PROGRAM_FALL_BASIN),
                                 glr_program(PROGRAM_FALL_STREAM), glr_program(PROGRAM_FALL_SHEET),
                                 glr_program(PROGRAM_FALL_WATER),  glr_program(PROGRAM_FALL_POOL),
                                 glr_program(PROGRAM_FALL_MIST) };
    glr_fall_draw_water(&falls, look, L.work == &LIGHT);
    glr_unit_activate(UNIT_TOPS);
    glr_rain_draw(glr_program(PROGRAM_RAIN), look, L.work->rain);
    glr_snow_draw_fall(glr_program(PROGRAM_SNOWFALL), look, L.work->rain);
    if (!is_off(look, LOOK_SEEDS) && look->rain->rate_mm_h <= 0 &&
        !snow_lies(look->snow)) { /* wet ones do not fly */
        glBindVertexArray(L.empty_vao);
        glr_program_use(PROGRAM_SEEDS, PASS_PICTURE);
        glDrawArrays(GL_TRIANGLES, 0, SEEDS * VERTICES_PER_LETTER);
    }
    glr_life_draw_fireflies(glr_program(PROGRAM_FIREFLIES), &look->life);
    glr_blow_draw(glr_program(PROGRAM_BLOW), look);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

static void draw_village(const LookScene *look, LookPass pass) {
    glr_program_use(PROGRAM_VILLAGE, pass);
    glr_village_draw(&look->village, look->origin, glr_program_place(PROGRAM_VILLAGE, "uFrom"));
}

static void draw_bodies(const LookScene *look, LookPass pass) {
    if (pass != PASS_SHADOW_FAR) { /* too coarse for her: she would shade herself */
        draw_people(look, pass == PASS_PICTURE ? PROGRAM_MESH : PROGRAM_MESH_SHADOW, pass);
    }
    draw_other_bodies(look, pass);
}

static void draw_other_bodies(const LookScene *look, LookPass pass) {
    draw_mesh(&L.things, &look->things, (Vec3){ 0, 0, 0 }, pass);
    draw_mesh(&L.set, &look->set.mesh, vec3_sub(look->set.at, look->origin), pass);
    glr_program_use(PROGRAM_FALL_ROCK, pass);
    glr_fall_draw_rock(glr_program(PROGRAM_FALL_ROCK), look, pass == PASS_PICTURE);
    glr_deer_draw(look, pass);
}

static void draw_mesh(const MeshBuffers *buffers, const SolidMesh *mesh, Vec3 from, LookPass pass) {
    const ProgramId program = pass == PASS_PICTURE ? PROGRAM_MESH : PROGRAM_MESH_SHADOW;
    glr_program_use(program, pass);
    glUniform3f(glr_program_place(program, "uFrom"), from.x, from.y, from.z);
    glBindVertexArray(buffers->mesh_vao);
    glDrawElements(GL_TRIANGLES, mesh->index_count, GL_UNSIGNED_INT, NULL);
}

static void draw_all_letters(const LookScene *look) {
    draw_things(&L.things, &look->things, (Vec3){ 0, 0, 0 });
    draw_things(&L.set, &look->set.mesh, vec3_sub(look->set.at, look->origin));
}

static void draw_things(const MeshBuffers *buffers, const SolidMesh *mesh, Vec3 from) {
    glr_program_use(PROGRAM_THINGS, PASS_PICTURE);
    glUniform3f(glr_program_place(PROGRAM_THINGS, "uFrom"), from.x, from.y, from.z);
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
    draw_people(look, PROGRAM_HER_UNDER, PASS_PICTURE);
}

static void draw_people(const LookScene *look, ProgramId id, LookPass pass) {
    const GlrPeople people = { &L.hero, &L.folk, (float)L.height / (2 * look->camera.half_view) };
    glr_people_draw(look, &people, id, pass);
}

static void develop(const LookScene *look, const GlrLayer *text, GlrTarget target) {
    const bool is_air_lit = look->light.lamps > 0 && !is_off(look, LOOK_AIR);
    const bool has_rays = glr_rays_has_mirror(look) && !is_off(look, LOOK_RAYS);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, L.samples_fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, L.picture_fbo);
    glBlitFramebuffer(0, 0, L.width, L.height, 0, 0, L.width, L.height,
                      GL_COLOR_BUFFER_BIT | (is_air_lit || has_rays ? GL_DEPTH_BUFFER_BIT : 0),
                      GL_NEAREST);
    glBindVertexArray(L.empty_vao);
    if (has_rays) {
        glr_rays_draw(look->quality.of[QUALITY_TRACED]);
    }
    glr_program_use(PROGRAM_GLOW, PASS_PICTURE);
    glr_glow_draw(glr_program(PROGRAM_GLOW));
    glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffer);
    glViewport((GLint)target.x, (GLint)target.y, (GLsizei)target.w, (GLsizei)target.h);
    glr_program_use(PROGRAM_DEVELOP, PASS_PICTURE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glr_overlay_draw(text, target, L.width, L.height);
}

static bool is_off(const LookScene *look, uint32_t trick) {
    return (look->tricks_off & trick) != 0;
}
