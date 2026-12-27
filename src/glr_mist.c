#include "glr_mist.h"

#include "glr_programs.h"
#include "glr_textures.h"

#define SMALLER 3        /* pixels of the picture to one of the mist, each way */
#define LEAST_SHARE 0.45f /* of them each way, when time is short */
#define STEPS_SHORT 8    /* along a line of sight, at most: when time is short */
#define STEPS_LONG 40    /* and when there is enough */

/* the small pictures; FAR: how far off is what is seen there, made together with MARCHED */
enum { MARCHED, SMOOTH, FAR, SMALL_COUNT };

static struct {
    GLuint small[SMALL_COUNT], marched_fbo, smooth_fbo;
    GLuint mean_heights; /* a sampler: reads the smaller copies of uHeight, means over the land */
    int32_t width, height;
} M;

static void use(ProgramId id, int32_t cols, int32_t rows);

bool glr_mist_init(int32_t width, int32_t height) {
    M.width = width;
    M.height = height;
    glGenSamplers(1, &M.mean_heights);
    glSamplerParameteri(M.mean_heights, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glSamplerParameteri(M.mean_heights, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glSamplerParameteri(M.mean_heights, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(M.mean_heights, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenTextures(SMALL_COUNT, M.small);
    glr_unit_activate(UNIT_GLOW);
    for (int32_t i = 0; i < SMALL_COUNT; i++) {
        glBindTexture(GL_TEXTURE_2D, M.small[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, i == FAR ? GL_R32F : GL_RGBA16F, width / SMALLER,
                     height / SMALLER, 0, i == FAR ? GL_RED : GL_RGBA, GL_FLOAT, NULL);
    }
    static const GLenum TARGETS[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
    glGenFramebuffers(1, &M.marched_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, M.marched_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, TARGETS[0], GL_TEXTURE_2D, M.small[MARCHED], 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, TARGETS[1], GL_TEXTURE_2D, M.small[FAR], 0);
    glDrawBuffers(2, TARGETS);
    if (!glr_fbo_is_whole("mist")) {
        return false;
    }
    glGenFramebuffers(1, &M.smooth_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, M.smooth_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, TARGETS[0], GL_TEXTURE_2D, M.small[SMOOTH], 0);
    return glr_fbo_is_whole("smooth mist");
}

void glr_mist_shutdown(void) {
    glDeleteFramebuffers(1, &M.marched_fbo);
    glDeleteFramebuffers(1, &M.smooth_fbo);
    glDeleteTextures(SMALL_COUNT, M.small);
    glDeleteSamplers(1, &M.mean_heights);
}

void glr_mist_draw(const LookScene *look, GLuint picture_fbo) {
    if (look->mist <= 0 || (look->tricks_off & LOOK_MIST)) {
        return;
    }
    const float quality = quality_first_half(look->quality.of[QUALITY_BLUR]);
    const float share = lerpf(LEAST_SHARE, 1, quality);
    const int32_t cols = (int32_t)((float)(M.width / SMALLER) * share);
    const int32_t rows = (int32_t)((float)(M.height / SMALLER) * share);
    glr_unit_activate(UNIT_GLOW);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, M.marched_fbo);
    glViewport(0, 0, cols, rows);
    use(PROGRAM_MIST_MARCH, cols, rows);
    glUniform1f(glr_program_place(PROGRAM_MIST_MARCH, "uSteps"),
                lerpf(STEPS_SHORT, STEPS_LONG, quality));
    glBindSampler(FIRST_UNIT + UNIT_HEIGHT, M.mean_heights);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindSampler(FIRST_UNIT + UNIT_HEIGHT, 0);

    glr_unit_activate(UNIT_PICTURE);
    glBindTexture(GL_TEXTURE_2D, M.small[FAR]);
    glr_unit_activate(UNIT_GLOW);
    glBindTexture(GL_TEXTURE_2D, M.small[MARCHED]);
    glBindFramebuffer(GL_FRAMEBUFFER, M.smooth_fbo);
    use(PROGRAM_MIST_SMOOTH, cols, rows);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindTexture(GL_TEXTURE_2D, M.small[SMOOTH]);
    glBindFramebuffer(GL_FRAMEBUFFER, picture_fbo);
    glViewport(0, 0, M.width, M.height);
    use(PROGRAM_MIST, cols, rows);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_BLEND);
    glr_unit_activate(UNIT_PICTURE);
    glBindTexture(GL_TEXTURE_2D, glr_texture_of(UNIT_PICTURE));
}

static void use(ProgramId id, int32_t cols, int32_t rows) {
    glr_program_use(id, PASS_PICTURE);
    glUniform2f(glr_program_place(id, "uSmall"), (float)cols, (float)rows);
}
