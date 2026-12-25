#include "glr_blow.h"

#include <stddef.h>
#include <string.h>

#include "glr_gl.h"

#define VERTICES_PER_LETTER 6

static struct {
    GLuint vao, letters;
} B;

void glr_blow_init(void) {
    static const struct {
        GLint size;
        size_t at;
    } FIELDS[] = { { 3, offsetof(BlowLetter, pos) },
                   { 3, offsetof(BlowLetter, along) },
                   { 3, offsetof(BlowLetter, over) },
                   { 3, offsetof(BlowLetter, light) } }; /* light, white, glyph */
    glGenVertexArrays(1, &B.vao);
    glGenBuffers(1, &B.letters);
    glBindVertexArray(B.vao);
    glBindBuffer(GL_ARRAY_BUFFER, B.letters);
    for (GLuint i = 0; i < sizeof FIELDS / sizeof FIELDS[0]; i++) {
        glVertexAttribPointer(i, FIELDS[i].size, GL_FLOAT, GL_FALSE, sizeof(BlowLetter),
                              (const void *)FIELDS[i].at);
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
}

void glr_blow_draw(uint32_t program, const LookScene *look) {
    const LookBlow *blow = &look->blow;
    if (blow->letter_count == 0 || (look->tricks_off & LOOK_BLOW)) {
        return;
    }
    glUseProgram(program);
    glBindVertexArray(B.vao);
    glBindBuffer(GL_ARRAY_BUFFER, B.letters);
    glBufferData(GL_ARRAY_BUFFER, blow->letter_count * (GLsizeiptr)sizeof(BlowLetter),
                 blow->letters, GL_STREAM_DRAW);
    glDrawArraysInstanced(GL_TRIANGLES, 0, VERTICES_PER_LETTER, blow->letter_count);
}

void glr_blow_shutdown(void) {
    glDeleteVertexArrays(1, &B.vao);
    glDeleteBuffers(1, &B.letters);
    memset(&B, 0, sizeof B);
}
