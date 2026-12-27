#include "glr_corners.h"

#include "glr_programs.h"
#include "glr_textures.h"

static struct {
    GLuint found, found_fbo; /* half the size of the picture */
    GLuint empty_vao;
    int32_t width, height;
} C;

bool glr_corners_init(int32_t width, int32_t height) {
    C.width = width;
    C.height = height;
    glGenVertexArrays(1, &C.empty_vao);
    glGenTextures(1, &C.found);
    glr_unit_activate(UNIT_GLOW);
    glBindTexture(GL_TEXTURE_2D, C.found);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG32F, width / 2, height / 2, 0, GL_RG, GL_FLOAT, NULL);
    glGenFramebuffers(1, &C.found_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, C.found_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, C.found, 0);
    return glr_fbo_is_whole("corners");
}

void glr_corners_shutdown(void) {
    glDeleteFramebuffers(1, &C.found_fbo);
    glDeleteTextures(1, &C.found);
    glDeleteVertexArrays(1, &C.empty_vao);
}

void glr_corners_draw(const LookScene *look, GLuint picture_fbo, GLuint samples) {
    if (look->tricks_off & LOOK_CORNERS) {
        return;
    }
    glBindVertexArray(C.empty_vao);
    glBindFramebuffer(GL_FRAMEBUFFER, C.found_fbo);
    glViewport(0, 0, C.width / 2, C.height / 2);
    glr_unit_activate(UNIT_GLOW);
    glBindTexture(GL_TEXTURE_2D, 0); /* it is written now */
    glr_program_use(PROGRAM_CORNERS_FIND, PASS_PICTURE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindTexture(GL_TEXTURE_2D, C.found);
    glr_unit_activate(UNIT_PICTURE);
    glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, samples);
    glBindFramebuffer(GL_FRAMEBUFFER, picture_fbo);
    glViewport(0, 0, C.width, C.height);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ZERO, GL_SRC_COLOR);
    glr_program_use(PROGRAM_CORNERS, PASS_PICTURE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_BLEND);
}
