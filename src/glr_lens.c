#include "glr_lens.h"

#include <math.h>

#include "glr_gl.h"
#include "glr_programs.h"
#include "glr_textures.h"
#include "glr_through.h"

#define FILM_HIGH_M 0.024f /* a picture on 35 mm film, top to bottom */
#define F_NUMBER 1.4f
#define SASH_M 0.85f /* over her feet: the focus lies there unless a take says otherwise */
/* All is sharp from this share of the distance before the focus to as much behind it. A true lens
 * at f/1.4 has less: her own hands would blur. */
#define SHARP_SHARE 0.15f
/* PERF: with an opening so small that the farthest thing has no larger disc nothing is drawn */
#define LEAST_SEEN_PX 0.7f
#define LARGEST_RADIUS 0.022f /* of a disc, by the height of the picture */

/* measured: light and the radius of its disc. nearest: how far the discs of near things reach, one
 * texel for each tile of TILE_PX */
typedef enum { SHARP, MEASURED, NEAREST, FAR_DISCS, NEAR_DISCS, TEXTURE_COUNT } LensTexture;

/* the units of ground, grass and wind: when the picture is finished nobody reads those any more,
 * and glr_textures_bind gives them back before the next one */
static const LookUnit UNIT_OF[TEXTURE_COUNT] = { UNIT_GRAIN, UNIT_ROUGH, UNIT_LEAN, UNIT_WIND,
                                                 UNIT_TUFT_NEAR };
static const char *const SAMPLER_OF[TEXTURE_COUNT] = { "uSharp", "uMeasured", "uNearest", "uFar",
                                                       "uNear" };

static struct {
    GLuint texture[TEXTURE_COUNT];
    GLuint fbo[TEXTURE_COUNT]; /* that of FAR_DISCS holds NEAR_DISCS too, whose own is unused */
    int32_t width, height;
} N;

static void texture_init(LensTexture which, GLint kept, int32_t pixels_each_way);
static float focus_m(const LookScene *look);
static float aperture_m(const LookScene *look);
static float px_at_1m(const LookScene *look);
static void draw(ProgramId id, const LookScene *look);
static void draw_into(LensTexture to, int32_t pixels_each_way, ProgramId id, const LookScene *look);
static int32_t divided_up(int32_t size, int32_t by);

bool glr_lens_init(int32_t width, int32_t height) {
    N.width = width;
    N.height = height;
    texture_init(SHARP, GL_SRGB8_ALPHA8, 1); /* read back as light */
    texture_init(MEASURED, GL_RGBA16F, 1);
    texture_init(NEAREST, GL_R16F, TILE_PX);
    texture_init(FAR_DISCS, GL_RGBA16F, 2);
    texture_init(NEAR_DISCS, GL_RGBA16F, 2);
    glGenFramebuffers(TEXTURE_COUNT, N.fbo);
    bool is_whole = true;
    for (int32_t i = SHARP; i <= FAR_DISCS; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, N.fbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, N.texture[i],
                               0);
        is_whole &= glr_fbo_is_whole("lens");
    }
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D,
                           N.texture[NEAR_DISCS], 0);
    static const GLenum BOTH[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
    glDrawBuffers(2, BOTH);
    return is_whole && glr_fbo_is_whole("discs of the lens");
}

static void texture_init(LensTexture which, GLint kept, int32_t pixels_each_way) {
    /* between two texels of MEASURED or NEAREST there is no radius that anything has */
    const GLint filter = which == MEASURED || which == NEAREST ? GL_NEAREST : GL_LINEAR;
    glr_unit_activate(UNIT_OF[which]);
    N.texture[which] = glr_target_texture(kept, divided_up(N.width, pixels_each_way),
                                          divided_up(N.height, pixels_each_way), filter);
}

void glr_lens_shutdown(void) {
    glDeleteFramebuffers(TEXTURE_COUNT, N.fbo);
    glDeleteTextures(TEXTURE_COUNT, N.texture);
}

bool glr_lens_is_used(const LookScene *look) {
    const float focus = focus_m(look);
    return look->has_lens && !(look->tricks_off & LOOK_LENS) && focus > 0 &&
           aperture_m(look) / 2 * px_at_1m(look) / focus > LEAST_SEEN_PX;
}

GlrTarget glr_lens_input(void) {
    return (GlrTarget){ N.fbo[SHARP], 0, 0, (float)N.width, (float)N.height };
}

void glr_lens_draw(const LookScene *look, GlrTarget target) {
    for (int32_t i = 0; i < TEXTURE_COUNT; i++) {
        glr_unit_activate(UNIT_OF[i]);
        glBindTexture(GL_TEXTURE_2D, N.texture[i]);
    }
    draw_into(MEASURED, 1, PROGRAM_LENS_MEASURE, look);
    draw_into(NEAREST, TILE_PX, PROGRAM_LENS_NEAREST, look);
    draw_into(FAR_DISCS, 2, PROGRAM_LENS_SPREAD, look);
    glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffer);
    glViewport((GLint)target.x, (GLint)target.y, (GLsizei)target.w, (GLsizei)target.h);
    draw(PROGRAM_LENS, look);
}

static void draw_into(LensTexture to, int32_t pixels_each_way, ProgramId id,
                      const LookScene *look) {
    glBindFramebuffer(GL_FRAMEBUFFER, N.fbo[to]);
    glViewport(0, 0, divided_up(N.width, pixels_each_way), divided_up(N.height, pixels_each_way));
    draw(id, look);
}

static void draw(ProgramId id, const LookScene *look) {
    const float focus = focus_m(look);
    /* What lies at d makes a disc aperture * |d - focus| / d wide where the focus is, and a metre
     * there is px_at_1m / focus pixels. */
    glr_program_use(id, PASS_PICTURE);
    glUniform4f(glr_program_place(id, "uLens"), 1 / (focus * (1 - SHARP_SHARE)),
                1 / (focus * (1 + SHARP_SHARE)), aperture_m(look) / 2 * px_at_1m(look),
                LARGEST_RADIUS * (float)N.height);
    for (int32_t i = 0; i < TEXTURE_COUNT; i++) {
        glUniform1i(glr_program_place(id, SAMPLER_OF[i]), FIRST_UNIT + (GLint)UNIT_OF[i]);
    }
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

/* along the line of sight; 0: there is nobody to look at */
static float focus_m(const LookScene *look) {
    const OrbitView *camera = &look->camera;
    if (camera->focus_m > 0 || !look->has_her) {
        return camera->focus_m;
    }
    const Vec3 sash = vec3_add(look->her, (Vec3){ 0, 0, SASH_M });
    return fmaxf(vec3_dot(vec3_sub(sash, camera->eye), camera->fwd), ORBIT_NEAR_M);
}

/* The opening of the lens: focal length by f-number. It closes when pictures take too long,
 * while she is seen through a roof (she would be blurred as the roof is), and in mist, which parts near
 * from far by itself. */
static float aperture_m(const LookScene *look) {
    const float focal_m = FILM_HIGH_M / (2 * look->camera.half_view);
    return focal_m / F_NUMBER * quality_second_half(look->quality.of[QUALITY_BLUR]) *
           (1 - glr_through_figure()) * fmaxf(1 - 3 * look->mist, 0);
}

static float px_at_1m(const LookScene *look) {
    return (float)N.height / (2 * look->camera.half_view);
}

static int32_t divided_up(int32_t size, int32_t by) {
    return (size + by - 1) / by;
}
