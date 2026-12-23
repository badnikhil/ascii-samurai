#include "glr_clippings.h"

#include <stddef.h>

#include "glr_gl.h"

#define VERTICES_PER_PIECE (6 * 8) /* LETTERS in clippings.glsl */

static struct {
    GLuint pieces, vao;
} C;

void glr_clippings_init(void) {
    glGenBuffers(1, &C.pieces);
    glGenVertexArrays(1, &C.vao);
    glBindVertexArray(C.vao);
    glBindBuffer(GL_ARRAY_BUFFER, C.pieces);
    const GLsizei size = sizeof(LookPiece);
#define FIELD(member) (const void *)offsetof(LookPiece, member)
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, size, FIELD(at));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, size, FIELD(way));
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, size, FIELD(length_m)); /* and the next two */
#undef FIELD
    for (GLuint i = 0; i < 3; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
    glBindVertexArray(0);
}

void glr_clippings_shutdown(void) {
    glDeleteBuffers(1, &C.pieces);
    glDeleteVertexArrays(1, &C.vao);
    C.pieces = C.vao = 0;
}

void glr_clippings_draw(const LookClippings *look) {
    glBindVertexArray(C.vao);
    glBindBuffer(GL_ARRAY_BUFFER, C.pieces);
    glBufferData(GL_ARRAY_BUFFER, look->count * (GLsizeiptr)sizeof *look->pieces, look->pieces,
                 GL_STREAM_DRAW);
    glDrawArraysInstanced(GL_TRIANGLES, 0, VERTICES_PER_PIECE, look->count);
}
