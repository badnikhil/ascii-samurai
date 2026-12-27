#include "glr_corners.h"

#include "glr_programs.h"
#include "glr_textures.h"

enum { COPY, FOUND, TARGETS }; /* both half the size of the picture */
#define COARSER 5              /* smaller copies of COPY, each half as fine as the one before */

static struct {
    GLuint texture[TARGETS], fbo[TARGETS], empty_vao;
    int32_t width, height; /* of the picture */
} C;

static void draw_into(int32_t target, ProgramId id);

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
    if (look->tricks_off & LOOK_CORNERS) {
        return;
    }
    glBindVertexArray(C.empty_vao);
    glr_unit_activate(UNIT_PICTURE);
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, samples);
    glr_unit_activate(UNIT_GLOW);
    glViewport(0, 0, C.width / 2, C.height / 2);
    draw_into(COPY, PROGRAM_CORNERS_COPY);
    glGenerateMipmap(GL_TEXTURE_2D);
    draw_into(FOUND, PROGRAM_CORNERS_FIND);
    glBindFramebuffer(GL_FRAMEBUFFER, picture_fbo);
    glViewport(0, 0, C.width, C.height);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ZERO, GL_SRC_COLOR);
    glr_program_use(PROGRAM_CORNERS, PASS_PICTURE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_BLEND);
}

/* and leaves it on UNIT_GLOW, for the pass after it */
static void draw_into(int32_t target, ProgramId id) {
    glBindFramebuffer(GL_FRAMEBUFFER, C.fbo[target]);
    glr_program_use(id, PASS_PICTURE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindTexture(GL_TEXTURE_2D, C.texture[target]);
}
