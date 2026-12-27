#include "glr_reeds.h"

#include "glr_gl.h"
#include "glr_programs.h"

#define SIGNS 24 /* of a stem, as in reeds.glsl */
#define CORNERS 6

static struct {
    GLuint vao, clumps;
} R;

void glr_reeds_init(void) {
    glGenVertexArrays(1, &R.vao);
    glGenBuffers(1, &R.clumps);
    glBindVertexArray(R.vao);
    glBindBuffer(GL_ARRAY_BUFFER, R.clumps);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(ReedClump), NULL);
    glEnableVertexAttribArray(0);
    glVertexAttribDivisor(0, 1);
}

void glr_reeds_shutdown(void) {
    glDeleteBuffers(1, &R.clumps);
    glDeleteVertexArrays(1, &R.vao);
    R.clumps = R.vao = 0;
}

void glr_reeds_draw(const LookReeds *look) {
    if (look->seen_count == 0) {
        return;
    }
    glr_program_use(PROGRAM_REEDS, PASS_PICTURE);
    glUniform2f(glr_program_place(PROGRAM_REEDS, "uSeason"), look->dry, look->plumes);
    glBindVertexArray(R.vao);
    glBindBuffer(GL_ARRAY_BUFFER, R.clumps);
    glBufferData(GL_ARRAY_BUFFER, look->seen_count * (GLsizeiptr)sizeof *look->seen, look->seen,
                 GL_STREAM_DRAW);
    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glDrawArraysInstanced(GL_TRIANGLES, 0, REED_STEMS * SIGNS * CORNERS, look->seen_count);
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
}
