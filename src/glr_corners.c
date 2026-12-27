#include "glr_corners.h"

#include <math.h>

#include "glr_programs.h"
#include "glr_textures.h"

enum { COPY, FOUND, TARGETS }; /* both half the size of the picture */
#define COARSER 5              /* smaller copies of COPY, each half as fine as the one before */

static struct {
    GLuint texture[TARGETS], fbo[TARGETS], empty_vao;
    int32_t width, height; /* of the picture */
} C;

#define MOST_SHARE 0.85f  /* of both each way */
#define LEAST_SHARE 0.5f /* when time is short */
#define FADES_FROM 2.0f   /* 1 / the work from which on the shade grows pale */

static void draw_into(int32_t target, ProgramId id, int32_t cols, int32_t rows);

bool glr_corners_init(int32_t width, int32_t height) {
    static const GLint KEPT[TARGETS] = { GL_R32F, GL_RG16F };
    C.width = width;
    C.height = height;
    glGenVertexArrays(1, &C.empty_vao);
    glGenTextures(TARGETS, C.texture);
    glGenFramebuffers(TARGETS, C.fbo);
    glr_unit_activate(UNIT_GLOW);
    bool is_whole = true;
    for (int32_t i = 0; i < TARGETS; i++) {
        glBindTexture(GL_TEXTURE_2D, C.texture[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                        i == COPY ? GL_NEAREST_MIPMAP_NEAREST : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, i == COPY ? GL_NEAREST : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, i == COPY ? COARSER : 0);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, KEPT[i], width / 2, height / 2, 0, GL_RED, GL_FLOAT, NULL);
        glGenerateMipmap(GL_TEXTURE_2D);
        glBindFramebuffer(GL_FRAMEBUFFER, C.fbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, C.texture[i],
                               0);
        is_whole &= glr_fbo_is_whole("corners");
    }
    return is_whole;
}

void glr_corners_shutdown(void) {
    glDeleteFramebuffers(TARGETS, C.fbo);
    glDeleteTextures(TARGETS, C.texture);
    glDeleteVertexArrays(1, &C.empty_vao);
}

void glr_corners_draw(const LookScene *look, GLuint picture_fbo, GLuint samples) {
    const float work = quality_first_half(look->quality.of[QUALITY_BLUR]);
    if ((look->tricks_off & LOOK_CORNERS) || work <= 0) {
        return;
    }
    glBindVertexArray(C.empty_vao);
    glr_unit_activate(UNIT_PICTURE);
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, samples);
    glr_unit_activate(UNIT_GLOW);
    const float share = LEAST_SHARE + (MOST_SHARE - LEAST_SHARE) * work;
    const int32_t cols = (int32_t)((float)(C.width / 2) * share);
    const int32_t rows = (int32_t)((float)(C.height / 2) * share);
    glViewport(0, 0, cols, rows);
    draw_into(COPY, PROGRAM_CORNERS_COPY, cols, rows);
    glGenerateMipmap(GL_TEXTURE_2D);
    draw_into(FOUND, PROGRAM_CORNERS_FIND, cols, rows);
    glBindFramebuffer(GL_FRAMEBUFFER, picture_fbo);
    glViewport(0, 0, C.width, C.height);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ZERO, GL_SRC_COLOR);
    glr_program_use(PROGRAM_CORNERS, PASS_PICTURE);
    glUniform2f(glr_program_place(PROGRAM_CORNERS, "uFoundPx"), (float)cols, (float)rows);
    /* PERF: it goes altogether when time is short, softly: its three passes cost 0.4 ms at the least */
    glUniform1f(glr_program_place(PROGRAM_CORNERS, "uShade"), fminf(FADES_FROM * work, 1));
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_BLEND);
}

/* and leaves it on UNIT_GLOW, for the pass after it */
static void draw_into(int32_t target, ProgramId id, int32_t cols, int32_t rows) {
    glBindFramebuffer(GL_FRAMEBUFFER, C.fbo[target]);
    glr_program_use(id, PASS_PICTURE);
    glUniform2f(glr_program_place(id, "uFoundPx"), (float)cols, (float)rows);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindTexture(GL_TEXTURE_2D, C.texture[target]);
}
