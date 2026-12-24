#include "glr_glow.h"

#include <stddef.h>

#define FINEST 4 /* pixels of the picture to one of the first copy */
#define LEVELS 6 /* each half as fine as the one before */

enum { STEP_BRIGHT, STEP_DOWN, STEP_UP }; /* as in glow.glsl */

static struct {
    GLuint texture[LEVELS], fbo[LEVELS];
    int32_t width, height; /* of the first copy */
    GLenum unit;
} W;

static void draw_into(int32_t level, int32_t from);
static int32_t evenly_halved(int32_t size);

bool glr_glow_init(int32_t unit, int32_t width, int32_t height) {
    W.unit = GL_TEXTURE0 + (GLenum)unit;
    W.width = evenly_halved(width / FINEST);
    W.height = evenly_halved(height / FINEST);
    glGenTextures(LEVELS, W.texture);
    glGenFramebuffers(LEVELS, W.fbo);
    glActiveTexture(W.unit);
    bool is_whole = true;
    for (int32_t i = 0; i < LEVELS; i++) {
        glBindTexture(GL_TEXTURE_2D, W.texture[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R11F_G11F_B10F, W.width >> i, W.height >> i, 0, GL_RGB,
                     GL_FLOAT, NULL);
        glBindFramebuffer(GL_FRAMEBUFFER, W.fbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, W.texture[i],
                               0);
        is_whole &= glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }
    return is_whole;
}

void glr_glow_shutdown(void) {
    glDeleteFramebuffers(LEVELS, W.fbo);
    glDeleteTextures(LEVELS, W.texture);
}

void glr_glow_draw(GLuint program) {
    /* how much of the next coarser copy joins each on the way up; by eye, from the glow before */
    static const float SHARE[LEVELS] = { 0, 0.9f, 1.2f, 0.35f, 0.7f };
    const GLint step_at = glGetUniformLocation(program, "uStep");
    glUniform1i(step_at, STEP_BRIGHT);
    draw_into(0, 0);
    glUniform1i(step_at, STEP_DOWN);
    for (int32_t i = 1; i < LEVELS; i++) {
        draw_into(i, i - 1);
    }
    glUniform1i(step_at, STEP_UP);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    for (int32_t i = LEVELS - 2; i > 0; i--) {
        glUniform1f(glGetUniformLocation(program, "uShare"), SHARE[i]);
        draw_into(i, i + 1);
    }
    glDisable(GL_BLEND);
    glBindTexture(GL_TEXTURE_2D, W.texture[1]);
}

static void draw_into(int32_t level, int32_t from) {
    glActiveTexture(W.unit);
    glBindTexture(GL_TEXTURE_2D, level == from ? 0 : W.texture[from]);
    glBindFramebuffer(GL_FRAMEBUFFER, W.fbo[level]);
    glViewport(0, 0, W.width >> level, W.height >> level);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

/* rounded up so that each copy has just half the texels of the one before: else lights wander */
static int32_t evenly_halved(int32_t size) {
    const int32_t coarsest = 1 << (LEVELS - 1);
    return (size + coarsest - 1) / coarsest * coarsest;
}
