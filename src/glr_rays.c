#include "glr_rays.h"

#include "glr_programs.h"
#include "glr_textures.h"

#define COARSER 3 /* pixels of the picture to one ray, each way */
#define LEAST_SHARE 0.6f /* of them each way, when time is short */
#define SEEN_ROUND_HER 0.7f /* the picture reaches so far on the ground, by the camera's distance */

static struct {
    GLuint found, found_fbo, picture_fbo;
    GLuint copy, copy_fbo; /* of the picture: it cannot be read while it is written */
    int32_t width, height;
} R;

static void texture_init(GLuint *texture, GLenum kept, int32_t width, int32_t height);
static bool target_init(GLuint *fbo, GLuint texture);

bool glr_rays_init(int32_t width, int32_t height) {
    R.width = width;
    R.height = height;
    glr_unit_activate(UNIT_GLOW);
    texture_init(&R.found, GL_RGBA16F, width / COARSER, height / COARSER);
    texture_init(&R.copy, GL_R11F_G11F_B10F, width, height);
    /* a target of its own for the picture: that of glr_look.c holds the depth that is read here */
    return target_init(&R.found_fbo, R.found) && target_init(&R.copy_fbo, R.copy) &&
           target_init(&R.picture_fbo, glr_texture_of(UNIT_PICTURE));
}

static void texture_init(GLuint *texture, GLenum kept, int32_t width, int32_t height) {
    glGenTextures(1, texture);
    glBindTexture(GL_TEXTURE_2D, *texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint)kept, width, height, 0, GL_RGB, GL_FLOAT, NULL);
}

static bool target_init(GLuint *fbo, GLuint texture) {
    glGenFramebuffers(1, fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, *fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    return glr_fbo_is_whole("rays");
}

void glr_rays_shutdown(void) {
    const GLuint fbos[] = { R.found_fbo, R.copy_fbo, R.picture_fbo };
    glDeleteFramebuffers(3, fbos);
    glDeleteTextures(1, &R.found);
    glDeleteTextures(1, &R.copy);
}

bool glr_rays_has_mirror(const LookScene *look) {
    const float reach_m = SEEN_ROUND_HER * look->camera.far_m;
    return look->has_mirror || look->is_wet ||
           look_land_has_water_within(&look->land, (Vec2){ look->her.x, look->her.y }, reach_m);
}

void glr_rays_draw(float quality) {
    const float share = LEAST_SHARE + (1 - LEAST_SHARE) * quality;
    const int32_t cols = (int32_t)((float)(R.width / COARSER) * share);
    const int32_t rows = (int32_t)((float)(R.height / COARSER) * share);
    glr_unit_activate(UNIT_GLOW);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, R.found_fbo);
    glViewport(0, 0, cols, rows);
    glr_program_use(PROGRAM_RAYS_TRACE, PASS_PICTURE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindTexture(GL_TEXTURE_2D, R.found);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, R.picture_fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, R.copy_fbo);
    glBlitFramebuffer(0, 0, R.width, R.height, 0, 0, R.width, R.height, GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
    glr_unit_activate(UNIT_PICTURE);
    glBindTexture(GL_TEXTURE_2D, R.copy);
    glBindFramebuffer(GL_FRAMEBUFFER, R.picture_fbo);
    glViewport(0, 0, R.width, R.height);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glr_program_use(PROGRAM_RAYS, PASS_PICTURE);
    glUniform2f(glr_program_place(PROGRAM_RAYS, "uFoundPx"), (float)cols, (float)rows);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_BLEND);
    glBindTexture(GL_TEXTURE_2D, glr_texture_of(UNIT_PICTURE));
}
