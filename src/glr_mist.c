#include "glr_mist.h"

#include "glr_programs.h"
#include "glr_textures.h"

#define SMALLER 3         /* pixels of the picture to one of the mist, each way */
#define LEAST_SHARE 0.6f  /* of them each way, when time is short */
#define STEPS_LEAST 12    /* along a line of sight */
#define STEPS_MOST 40

static struct {
    GLuint small, small_fbo;
    GLuint mean_heights; /* a sampler that reads the smaller copies of uHeight: means over the land */
    int32_t width, height;
} M;

bool glr_mist_init(int32_t width, int32_t height) {
    M.width = width;
    M.height = height;
    glGenSamplers(1, &M.mean_heights);
    glSamplerParameteri(M.mean_heights, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glSamplerParameteri(M.mean_heights, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glSamplerParameteri(M.mean_heights, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(M.mean_heights, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenTextures(1, &M.small);
    glr_unit_activate(UNIT_GLOW);
    glBindTexture(GL_TEXTURE_2D, M.small);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width / SMALLER, height / SMALLER, 0, GL_RGBA,
                 GL_FLOAT, NULL);
    glGenFramebuffers(1, &M.small_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, M.small_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, M.small, 0);
    return glr_fbo_is_whole("mist");
}

void glr_mist_shutdown(void) {
    glDeleteFramebuffers(1, &M.small_fbo);
    glDeleteTextures(1, &M.small);
    glDeleteSamplers(1, &M.mean_heights);
}

void glr_mist_draw(const LookScene *look, GLuint picture_fbo) {
    if (look->mist <= 0 || (look->tricks_off & LOOK_MIST)) {
        return;
    }
    const float quality = look->quality.of[QUALITY_BLUR];
    const float share = LEAST_SHARE + (1 - LEAST_SHARE) * quality;
    const int32_t cols = (int32_t)((float)(M.width / SMALLER) * share);
    const int32_t rows = (int32_t)((float)(M.height / SMALLER) * share);
    const int32_t steps = STEPS_LEAST + (int32_t)((STEPS_MOST - STEPS_LEAST) * quality);
    glr_unit_activate(UNIT_GLOW);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, M.small_fbo);
    glViewport(0, 0, cols, rows);
    glr_program_use(PROGRAM_MIST_MARCH, PASS_PICTURE);
    glUniform2f(glr_program_place(PROGRAM_MIST_MARCH, "uSmall"), (float)cols, (float)rows);
    glUniform1i(glr_program_place(PROGRAM_MIST_MARCH, "uSteps"), steps);
    glBindSampler(FIRST_UNIT + UNIT_HEIGHT, M.mean_heights);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindSampler(FIRST_UNIT + UNIT_HEIGHT, 0);

    glBindTexture(GL_TEXTURE_2D, M.small);
    glBindFramebuffer(GL_FRAMEBUFFER, picture_fbo);
    glViewport(0, 0, M.width, M.height);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_SRC_ALPHA);
    glr_program_use(PROGRAM_MIST, PASS_PICTURE);
    glUniform2f(glr_program_place(PROGRAM_MIST, "uSmall"), (float)cols, (float)rows);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_BLEND);
}
