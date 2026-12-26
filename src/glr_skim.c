#include "glr_skim.h"

#include "glr_gl.h"

#define DROPS 48 /* as in skim.glsl */
#define VERTICES_PER_LETTER 6

void glr_skim_draw(uint32_t program, const LookScene *look, uint32_t empty_vao) {
    const LookSkim *skim = &look->skim;
    if ((skim->count == 0 && skim->trail_count == 0) || (look->tricks_off & LOOK_SKIM)) {
        return;
    }
    glUseProgram(program);
    glBindVertexArray(empty_vao);
    if (skim->count > 0) {
        glUniform4fv(glGetUniformLocation(program, "uTouch"), skim->count, &skim->touch[0].x);
        glUniform4fv(glGetUniformLocation(program, "uWay"), skim->count, &skim->way[0].x);
        glDrawArraysInstanced(GL_TRIANGLES, 0, DROPS * VERTICES_PER_LETTER, skim->count);
    }
    if (skim->trail_count > 0) { /* the letter after the last drop: the stone and where it was */
        glUniform4fv(glGetUniformLocation(program, "uTrail"), skim->trail_count, &skim->trail[0].x);
        glDrawArraysInstanced(GL_TRIANGLES, DROPS * VERTICES_PER_LETTER, VERTICES_PER_LETTER,
                              skim->trail_count);
    }
}
