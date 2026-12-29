#include "glr_look.h"

#include <string.h>

#include "glr_bamboo.h"
#include "glr_blow.h"
#include "glr_bounce.h"
#include "glr_clippings.h"
#include "glr_corners.h"
#include "glr_deer.h"
#include "glr_fowl.h"
#include "glr_horse.h"
#include "glr_fall.h"
#include "glr_fire.h"
#include "glr_fireworks.h"
#include "glr_frame.h"
#include "glr_glow.h"
#include "glr_grass.h"
#include "glr_hanging.h"
#include "glr_lamps.h"
#include "glr_land.h"
#include "glr_leaves.h"
#include "glr_lens.h"
#include "glr_life.h"
#include "glr_mesh.h"
#include "glr_mist.h"
#include "glr_motion.h"
#include "glr_overlay.h"
#include "glr_people.h"
#include "glr_programs.h"
#include "glr_rain.h"
#include "glr_skim.h"
#include "glr_rays.h"
#include "glr_reeds.h"
#include "glr_rings.h"
#include "glr_sky.h"
#include "glr_sky_shade.h"
#include "glr_snow.h"
#include "glr_textures.h"
#include "glr_through.h"
#include "glr_trees.h"
#include "glr_village.h"
#include "hero_mesh.h"

typedef struct {
    int32_t samples;      /* per pixel */
    float blades, bigger; /* how many of the blades of grass, and how much larger their letters */
    float rain;           /* how many of the signs of the rain */
    int32_t lamp_texels;  /* of the shadows of a lamp */
    /* PERF: for the shaders: what a program knows from the start costs it nothing to ask */
    const char *defined;
} LookWork;
/* clang-format off */
static const LookWork FULL = { 4, 1, 1, 0.75f, 512,
                               "#define IS_LIGHT false\n#define LAMP_TAPS_PER_PIXEL 4\n" };
static const LookWork LIGHT = { 2, 0.25f, 1.50f, 0.5f, 256,
                                "#define IS_LIGHT true\n#define LAMP_TAPS_PER_PIXEL 1\n" };
/* clang-format on */

static struct {
    bool is_on;
    int32_t width, height;
    const LookWork *work;
    GLuint samples_fbo, samples_colour, picture_fbo, her_fbo, her_depth, empty_vao;
    MeshBuffers hero, folk, things, shore, set; /* shore: loose stones */
    void (*set_from)(LookSet *set);             /* whose set the card has */
} L;

static bool targets_init(void);
static bool samples_target_init(void);
static bool picture_target_init(void);
static void buffers_init(void);
static void upload(const LookScene *look);
static void make_picture(const LookScene *look, const GlrLayer *text, GlrTarget target);
static void draw_sky_shade(const LookScene *look);
static void draw_shadows(const LookScene *look);
static void draw_what_stands(const LookScene *look, LookPass pass);
static void draw_tree_shadows(const LookScene *look, LookPass pass, int32_t map);
static void draw_lamp_shadows(const LookScene *look);
static void draw_picture(const LookScene *look);
static void draw_mirrored(const LookScene *look);
static void draw_blended(const LookScene *look);
static void draw_bodies(const LookScene *look, LookPass pass);
static void draw_other_bodies(const LookScene *look, LookPass pass);
static void draw_all_letters(const LookScene *look);
static void draw_her_under(const LookScene *look);
static GlrPeople people_of(const LookScene *look);
static void draw_people(const LookScene *look, ProgramId id, LookPass pass);
static void develop(const LookScene *look, const GlrLayer *text, GlrTarget target);
static bool is_off(const LookScene *look, uint64_t trick);

bool glr_look_init(const GlrLookConfig *config) {
    memset(&L, 0, sizeof L);
    L.is_on = true;
    L.width = config->width;
    L.height = config->height;
    L.work = config->detail == DETAIL_LIGHT ? &LIGHT : &FULL;
    const GlrTextureSizes sizes = { config->width, config->height, config->text_cols,
                                    config->text_rows, L.work->samples };
    const bool has_textures = glr_textures_init(&sizes);
    buffers_init();
    if (!has_textures || !targets_init() ||
        !glr_lamps_init(FIRST_UNIT + UNIT_LAMPS, L.work->lamp_texels) ||
        !glr_programs_init(L.work->defined, glr_frame_bytes()) ||
        !glr_textures_strew(L.empty_vao) || !glr_trees_init()) {
        glr_look_shutdown();
        return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, L.samples_fbo);
    glr_land_warm_up();
    if (!glr_gl_ok("the 3D picture")) {
        glr_look_shutdown();
        return false;
    }
    return true;
}

void glr_look_draw(const LookScene *look, const GlrLayer *text, GlrTarget target) {
    glr_textures_bind();
    upload(look);
    glr_rings_step(look);
    glr_fire_step(look);
    /* The light of the sky is made out of the picture before. The very first one has none before
     * it, and its ground would be brown: it is drawn again until that light is there. */
    while (glr_bounce_waits(look)) {
        make_picture(look, text, target);
        glr_textures_bind();
        upload(look); /* now this picture is the one before */
    }
    make_picture(look, text, target);
    glClearColor(0, 0, 0, 1); /* what is beside the flat views */
}

static void make_picture(const LookScene *look, const GlrLayer *text, GlrTarget target) {
    glBindVertexArray(L.empty_vao);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    draw_sky_shade(look);
    draw_shadows(look);
    draw_lamp_shadows(look);
    draw_her_under(look);
    draw_picture(look);
    glDisable(GL_DEPTH_TEST);
    develop(look, text, target);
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
    const GLuint fbos[] = { L.samples_fbo, L.picture_fbo, L.her_fbo };
    glDeleteFramebuffers(sizeof fbos / sizeof fbos[0], fbos);
    glDeleteTextures(1, &L.samples_colour);
    glDeleteRenderbuffers(1, &L.her_depth);
    glDeleteVertexArrays(1, &L.empty_vao);
    MeshBuffers *const MESHES[] = { &L.hero, &L.folk, &L.things, &L.shore, &L.set };
    for (size_t i = 0; i < sizeof MESHES / sizeof MESHES[0]; i++) {
        glr_mesh_shutdown(MESHES[i]);
    }
    static void (*const ENDS[])(void) = {
        glr_grass_shutdown, glr_land_shutdown, glr_clippings_shutdown, glr_leaves_shutdown,
        glr_rain_shutdown, glr_snow_shutdown, glr_village_shutdown, glr_life_shutdown,
        glr_blow_shutdown, glr_bamboo_shutdown, glr_trees_shutdown, glr_reeds_shutdown,
        glr_glow_shutdown, glr_rays_shutdown, glr_sky_shade_shutdown, glr_rings_shutdown,
        glr_sky_shutdown, glr_through_shutdown, glr_fall_shutdown, glr_deer_shutdown, glr_horse_shutdown,
        glr_fowl_shutdown,
        glr_corners_shutdown, glr_lens_shutdown, glr_motion_shutdown, glr_mist_shutdown,
        glr_fire_shutdown,    glr_bounce_shutdown, glr_hanging_shutdown,
    };
    for (size_t i = 0; i < sizeof ENDS / sizeof ENDS[0]; i++) {
        ENDS[i]();
    }
    memset(&L, 0, sizeof L);
}

static bool targets_init(void) {
    const int32_t w = L.width, h = L.height;
    return glr_frame_shadows_init() && samples_target_init() &&
           picture_target_init() && glr_glow_init(FIRST_UNIT + UNIT_GLOW, w, h) &&
           glr_corners_init(w, h) && glr_rays_init(w, h) && glr_mist_init(w, h) &&
           glr_motion_init(w, h) && glr_lens_init(w, h) && glr_rings_init() &&
           glr_sky_shade_init() && glr_sky_init(FIRST_UNIT + UNIT_GLOW, w, h) &&
           glr_people_target_init(&L.her_fbo, &L.her_depth, w, h) && glr_through_init() &&
           glr_bounce_init(w, h);
}

static bool samples_target_init(void) {
    glGenFramebuffers(1, &L.samples_fbo);
    glGenTextures(1, &L.samples_colour);
    glBindFramebuffer(GL_FRAMEBUFFER, L.samples_fbo);
    glr_unit_activate(UNIT_PICTURE);
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, L.samples_colour);
    glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, L.work->samples, GL_R11F_G11F_B10F, L.width,
                            L.height, GL_TRUE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D_MULTISAMPLE,
                           L.samples_colour, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D_MULTISAMPLE,
                           glr_texture_of(UNIT_DEPTH), 0);
    return glr_fbo_is_whole("samples");
}

static bool picture_target_init(void) {
    glGenFramebuffers(1, &L.picture_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, L.picture_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           glr_texture_of(UNIT_PICTURE), 0);
    return glr_fbo_is_whole("picture");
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
    glr_mesh_init(&L.shore);
    glr_mesh_init(&L.set);
    static void (*const BEGINS[])(void) = {
        glr_grass_init, glr_land_init,    glr_clippings_init, glr_leaves_init, glr_rain_init,
        glr_snow_init,  glr_village_init, glr_hanging_init,   glr_life_init,   glr_blow_init,
        glr_bamboo_init, glr_reeds_init,  glr_fall_init,      glr_deer_init,   glr_fire_init, glr_horse_init,
        glr_fowl_init,
    };
    for (size_t i = 0; i < sizeof BEGINS / sizeof BEGINS[0]; i++) {
        BEGINS[i]();
    }
    glBindVertexArray(L.empty_vao);
}

static void upload(const LookScene *look) {
    glr_frame_upload(look, L.width, L.height);
    glr_lamps_upload(look);
    glr_mesh_cut(&look->cut);
    glr_textures_upload(look);
    glr_unit_activate(UNIT_FLY_LIGHT);
    glr_life_upload_light(&look->life);
    glr_fall_upload(look, FIRST_UNIT + UNIT_FALL);
    glr_mesh_upload_her(&L.hero, look);
    glr_mesh_upload_folk(&L.folk, look);
    glr_mesh_upload(&L.things, &look->things);
    if (L.shore.made != look->skim.shore_made) {
        L.shore.made = look->skim.shore_made;
        glr_mesh_upload(&L.shore, &look->skim.shore);
    }
    if (L.set_from != look->dressed_by) {
        glr_mesh_upload(&L.set, &look->set.mesh);
        L.set_from = look->dressed_by;
    }
    glr_deer_upload(look);
    glr_fowl_upload(look);
    glr_horse_upload(look);
    glr_bamboo_upload(&look->bamboo);
    glr_trees_upload(&look->trees);
    glr_grass_upload(look);
    glr_hanging_upload(&look->hangings);
    glr_village_upload(&look->village);
}

/* What stands there for years; she and the men do not. */
static void draw_sky_shade(const LookScene *look) {
    Mat4 from_above;
    if (is_off(look, LOOK_SKYSHADE) || !glr_sky_shade_begin(look, &from_above)) {
        return;
    }
    glr_frame_lend_shadow(&from_above);
    draw_other_bodies(look, PASS_SHADOW_NEAR);
    glr_village_draw(&look->village, look->origin, PASS_SHADOW_NEAR);
    glr_bamboo_draw(look, PASS_SHADOW_NEAR, L.work->blades);
    draw_tree_shadows(look, PASS_SHADOW_NEAR, 1);
    glBindVertexArray(L.empty_vao);
    glr_sky_shade_make();
    glr_frame_lend_shadow(NULL);
}

static void draw_shadows(const LookScene *look) {
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2);
    const bool has_any = glr_frame_shadows_drawn(look) > 0;
    glr_frame_begin_near_shadow();
    if (has_any) {
        draw_what_stands(look, PASS_SHADOW_NEAR);
        glr_bamboo_draw(look, PASS_SHADOW_NEAR, L.work->blades);
        draw_tree_shadows(look, PASS_SHADOW_NEAR, 0);
        glr_leaves_draw_shadows(look, PASS_SHADOW_NEAR); /* the other map is too coarse for them */
        glr_fowl_draw(look, PASS_SHADOW_NEAR);
    }
    const FarShadowPart part = glr_frame_begin_far_shadow();
    if (has_any && part != FAR_SECOND_HALF) {
        draw_what_stands(look, PASS_SHADOW_FAR);
        glr_bamboo_draw_half(look, PASS_SHADOW_FAR, L.work->blades, 0);
    }
    if (has_any && part != FAR_FIRST_HALF) {
        glr_bamboo_draw_half(look, PASS_SHADOW_FAR, L.work->blades, 1);
        draw_tree_shadows(look, PASS_SHADOW_FAR, 1);
    }
    glr_frame_end_far_shadow();
    glDisable(GL_POLYGON_OFFSET_FILL);
}

/* land, houses and all bodies: what has no leaves */
static void draw_what_stands(const LookScene *look, LookPass pass) {
    glr_land_draw(look, pass);
    draw_bodies(look, pass);
    glr_village_draw(&look->village, look->origin, pass);
    glr_hanging_draw(&look->hangings, pass);
}

/* map: whose trees, 0 those near her, 1 those of the far map */
static void draw_tree_shadows(const LookScene *look, LookPass pass, int32_t map) {
    if (!is_off(look, LOOK_TREES)) {
        glr_program_use(PROGRAM_TREE_SHADOW, pass);
        glr_trees_draw_shadows(glr_program(PROGRAM_TREE_SHADOW), &look->trees, map);
    }
}

static void draw_lamp_shadows(const LookScene *look) {
    LampCasters casters;
    casters.set = (LampMesh){ L.set.mesh_vao,  L.set.indices,
                              &look->set.mesh, vec3_sub(look->set.at, look->origin),
                              0,               look->set.mesh.index_count };
    int32_t near_count, far_count; /* the coarse ones are fine enough for a shadow */
    forms_indices(false, &near_count);
    forms_indices(true, &far_count);
    casters.her = (LampMesh){ L.hero.mesh_vao, L.hero.indices, &look->hero,
                           { 0, 0, 0 },     near_count,     far_count };
    casters.stands = (LampMesh){ L.things.mesh_vao,        L.things.indices,
                                 &look->things,            { 0, 0, 0 },
                                 look->fires.stand_first, look->fires.stand_count };
    casters.folk = (LampMesh){ L.folk.mesh_vao, L.folk.indices, &look->folk, { 0, 0, 0 }, 0,
                               look->folk.index_count };
    glr_lamps_draw(look, &casters);
    glBindVertexArray(L.empty_vao);
    glr_lamps_draw_ground(look, glr_program(PROGRAM_LAMP_GROUND));
    const GLuint letters = glr_program(PROGRAM_LETTER_LAMPS);
    glr_lamps_light_letters(look, letters, L.set.letter_vao, L.set.letter_lamps,
                            look->set.mesh.letter_count, casters.set.from);
    glr_lamps_light_letters(look, letters, L.things.letter_vao, L.things.letter_lamps,
                            look->things.letter_count, (Vec3){ 0, 0, 0 });
    glr_lamps_light_letters(look, letters, L.shore.letter_vao, L.shore.letter_lamps,
                            look->skim.shore.letter_count,
                            vec3_sub(look->skim.shore_from, look->origin));
}

static void draw_picture(const LookScene *look) {
    const bool has_sky = glr_sky_is_seen(&look->camera);
    const bool is_mirrored = look->terrain->sea_level_m > -1000 || glr_rays_has_mirror(look);
    if (!is_off(look, LOOK_SKY) && (has_sky || is_mirrored || !is_off(look, LOOK_SKYLIGHT))) {
        glBindVertexArray(L.empty_vao);
        glr_sky_make(glr_program(PROGRAM_SKY), look);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, L.samples_fbo);
    glViewport(0, 0, L.width, L.height);
    glClearColor(0.0009f, 0.0010f, 0.0018f, 1); /* as BLACK in land.glsl: deep water */
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    draw_people(look, PROGRAM_HER, PASS_PICTURE);
    draw_other_bodies(look, PASS_PICTURE);
    glr_deer_draw(look, PASS_PICTURE);
    glr_horse_draw(look, PASS_PICTURE);
    glr_village_show_slabs(look->snow_roofs, look->origin);
    glr_fowl_draw(look, PASS_PICTURE);
    glr_village_draw(&look->village, look->origin, PASS_PICTURE);
    glr_snow_draw_lumps(glr_program(PROGRAM_SNOW_LUMP), look);
    glr_hanging_draw(&look->hangings, PASS_PICTURE);
    glr_bamboo_draw(look, PASS_PICTURE, L.work->blades);
    if (!is_off(look, LOOK_TREES)) {
        glr_trees_draw(&look->trees);
    }
    if (!is_off(look, LOOK_REEDS)) {
        glr_reeds_draw(&look->reeds);
    }
    if (!is_off(look, LOOK_GRASS)) {
        glr_grass_draw(look, L.work->blades, L.work->bigger);
    }
    if (!is_off(look, LOOK_OUTLINE)) {
        glEnable(GL_CULL_FACE);
        glCullFace(GL_FRONT);
        draw_people(look, PROGRAM_MESH, PASS_OUTLINE);
        glr_deer_draw(look, PASS_OUTLINE);
        glr_horse_draw(look, PASS_OUTLINE);
        glDisable(GL_CULL_FACE);
    }
    glr_snow_draw_holes(glr_program(PROGRAM_FOOTPRINTS), look);
    glr_land_draw(look, PASS_PICTURE);
    glr_snow_draw_lips(glr_program(PROGRAM_FOOTPRINTS), look);
    glr_leaves_draw(look); /* PERF: after the land, whose depth ends most that are hidden */
    glBindVertexArray(L.empty_vao);
    if (look->terrain->sea_level_m > -1000) {
        glr_program_use(PROGRAM_SEA, PASS_PICTURE);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
    if (has_sky) {
        glr_sky_draw(glr_program(PROGRAM_SKY), look, L.samples_fbo);
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (look->has_mirror && glr_rays_has_mirror(look)) { /* seen through its holes in the land */
        glr_program_use(PROGRAM_POND, PASS_PICTURE);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        draw_mirrored(look);
    }
    draw_blended(look);
}

static void draw_mirrored(const LookScene *look) {
    glr_programs_mirror(true);
    /* trees stand all along a canal: with none of them in the water it is not in the picture */
    const bool sees_canal = look->trees.mirrored_clouds.count > 0;
    if (sees_canal && !is_off(look, LOOK_TREES)) {
        glr_trees_draw_mirrored(&look->trees);
    }
    if (is_off(look, LOOK_RAYS) || sees_canal) {
        draw_bodies(look, PASS_PICTURE);
        glEnable(GL_BLEND);
        draw_all_letters(look);
    }
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glr_life_draw_fireflies(glr_program(PROGRAM_FIREFLIES), &look->life);
    glr_life_draw_koi(glr_program(PROGRAM_KOI), &look->life);
    glr_fireworks_draw(look, L.empty_vao);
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
    glr_skim_draw(glr_program(PROGRAM_SKIM), look, L.empty_vao);
    const FallPrograms falls = { glr_program(PROGRAM_FALL_LEAF),   glr_program(PROGRAM_FALL_BASIN),
                                 glr_program(PROGRAM_FALL_STREAM), glr_program(PROGRAM_FALL_SHEET),
                                 glr_program(PROGRAM_FALL_WATER),  glr_program(PROGRAM_FALL_POOL),
                                 glr_program(PROGRAM_FALL_MIST) };
    glr_fall_draw_water(&falls, look, L.work == &LIGHT);
    glr_unit_activate(UNIT_TOPS);
    glr_rain_draw(glr_program(PROGRAM_RAIN), look, L.work->rain);
    glr_snow_draw_fall(glr_program(PROGRAM_SNOWFALL), look, L.work->rain);
    glr_life_draw_seeds(look);
    glr_life_draw_fireflies(glr_program(PROGRAM_FIREFLIES), &look->life);
    glr_fire_draw(look);
    glr_fireworks_draw(look, L.empty_vao);
    glr_blow_draw(glr_program(PROGRAM_BLOW), look);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

static void draw_bodies(const LookScene *look, LookPass pass) {
    if (pass != PASS_SHADOW_FAR) { /* too coarse for her: she would shade herself */
        draw_people(look, pass == PASS_PICTURE ? PROGRAM_MESH : PROGRAM_MESH_SHADOW, pass);
    }
    draw_other_bodies(look, pass);
    glr_deer_draw(look, pass);
    glr_horse_draw(look, pass);
}

static void draw_other_bodies(const LookScene *look, LookPass pass) {
    glr_mesh_draw(&L.things, &look->things, (Vec3){ 0, 0, 0 }, pass);
    glr_mesh_draw(&L.shore, &look->skim.shore, vec3_sub(look->skim.shore_from, look->origin), pass);
    glr_mesh_draw(&L.set, &look->set.mesh, vec3_sub(look->set.at, look->origin), pass);
    glr_program_use(PROGRAM_FALL_ROCK, pass);
    glr_fall_draw_rock(glr_program(PROGRAM_FALL_ROCK), look, pass == PASS_PICTURE);
}

static void draw_all_letters(const LookScene *look) {
    glr_mesh_draw_letters(&L.things, &look->things, (Vec3){ 0, 0, 0 });
    glr_mesh_draw_letters(&L.shore, &look->skim.shore, vec3_sub(look->skim.shore_from, look->origin));
    glr_mesh_draw_letters(&L.set, &look->set.mesh, vec3_sub(look->set.at, look->origin));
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

static GlrPeople people_of(const LookScene *look) {
    return (GlrPeople){ &L.hero, &L.folk, (float)L.height / (2 * look->camera.half_view) };
}

static void draw_people(const LookScene *look, ProgramId id, LookPass pass) {
    const GlrPeople people = people_of(look);
    glr_people_draw(look, &people, id, pass);
}

static void develop(const LookScene *look, const GlrLayer *text, GlrTarget target) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, L.samples_fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, L.picture_fbo);
    glBlitFramebuffer(0, 0, L.width, L.height, 0, 0, L.width, L.height, GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
    glr_corners_draw(look, L.picture_fbo, L.samples_colour);
    const GlrPeople people = people_of(look);
    glr_through_draw(look, &people);
    glBindVertexArray(L.empty_vao);
    glr_bounce_draw(look);
    if (glr_rays_has_mirror(look) && !is_off(look, LOOK_RAYS)) {
        glr_rays_draw(look->quality.of[QUALITY_TRACED], L.samples_colour);
    }
    glr_mist_draw(look, L.picture_fbo);
    glr_program_use(PROGRAM_GLOW, PASS_PICTURE);
    glr_glow_draw(glr_program(PROGRAM_GLOW));
    const bool has_lens = glr_lens_is_used(look), has_motion = glr_motion_begin(look);
    const GlrTarget before_lens = has_lens ? glr_lens_input() : target;
    const GlrTarget to = has_motion ? glr_motion_input() : before_lens;
    glBindFramebuffer(GL_FRAMEBUFFER, to.framebuffer);
    glViewport((GLint)to.x, (GLint)to.y, (GLsizei)to.w, (GLsizei)to.h);
    glr_program_use(PROGRAM_DEVELOP, PASS_PICTURE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    if (has_motion) {
        glr_motion_draw(look, &people, before_lens);
    }
    if (has_lens) {
        glr_lens_draw(look, target);
    }
    glr_overlay_draw(text, target, L.width, L.height);
}

static bool is_off(const LookScene *look, uint64_t trick) {
    return (look->tricks_off & trick) != 0;
}
