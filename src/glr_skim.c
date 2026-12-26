#include "glr_skim.h"

#include "glr_gl.h"

/* as in skim.glsl */
#define DROPS 22
#define VERTICES_PER_LETTER 6

void glr_skim_draw(uint32_t program, const LookScene *look, uint32_t empty_vao) {
    const LookSkim *skim = &look->skim;
    if ((skim->count == 0 && skim->moon <= 0) || (look->tricks_off & LOOK_SKIM)) {
        return;
    }
    glUseProgram(program);
    glBindVertexArray(empty_vao);
    glUniform1i(glGetUniformLocation(program, "uTouches"), skim->count);
    glUniform1f(glGetUniformLocation(program, "uMoon"), skim->moon);
    if (skim->count > 0) {
        glUniform4fv(glGetUniformLocation(program, "uTouch"), skim->count, &skim->touch[0].x);
        glUniform4fv(glGetUniformLocation(program, "uWay"), skim->count, &skim->way[0].x);
    }
    const GLint part = glGetUniformLocation(program, "uPart");
    glUniform1i(part, 0); /* the water: the box round all rings, and that of the moon */
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, 2);
    glUniform1i(part, 1);
    glDrawArraysInstanced(GL_TRIANGLES, 0, DROPS * VERTICES_PER_LETTER, skim->count);
}
