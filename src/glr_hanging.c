#include "glr_hanging.h"

#include <stddef.h>

#include "glr_gl.h"

static struct {
    GLuint vertices, indices, vao;
} H;

void glr_hanging_init(void) {
    glGenBuffers(1, &H.vertices);
    glGenBuffers(1, &H.indices);
    glGenVertexArrays(1, &H.vao);
    glBindVertexArray(H.vao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, H.indices);
    glBindBuffer(GL_ARRAY_BUFFER, H.vertices);
    const GLsizei size = sizeof(HungVertex);
#define FIELD(member) (const void *)offsetof(HungVertex, member)
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, size, FIELD(pos));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, size, FIELD(normal));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, size, FIELD(place_m));
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, size, FIELD(edge_m));
    glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, size, FIELD(size_m));
    glVertexAttribIPointer(5, 4, GL_UNSIGNED_BYTE, size, FIELD(stuff)); /* and wet, own, far_m */
    glVertexAttribPointer(6, 2, GL_FLOAT, GL_FALSE, size, FIELD(burnt));
    glVertexAttribPointer(7, 2 * HUNG_HOLES, GL_FLOAT, GL_FALSE, size, FIELD(holes));
#undef FIELD
    for (GLuint i = 0; i < 8; i++) {
        glEnableVertexAttribArray(i);
    }
    glBindVertexArray(0);
}

void glr_hanging_shutdown(void) {
    glDeleteBuffers(1, &H.vertices);
    glDeleteBuffers(1, &H.indices);
    glDeleteVertexArrays(1, &H.vao);
    H.vertices = H.indices = H.vao = 0;
}

void glr_hanging_upload(const LookHangings *hangings) {
    if (hangings->index_count == 0) {
        return;
    }
    glBindVertexArray(H.vao);
    glBindBuffer(GL_ARRAY_BUFFER, H.vertices);
    glBufferData(GL_ARRAY_BUFFER, hangings->vertex_count * (GLsizeiptr)sizeof(HungVertex),
                 hangings->vertices, GL_STREAM_DRAW);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, hangings->index_count * (GLsizeiptr)sizeof(uint32_t),
                 hangings->indices, GL_STREAM_DRAW);
}

void glr_hanging_draw(const LookHangings *hangings, LookPass pass) {
    if (hangings->index_count == 0) {
        return;
    }
    glr_program_use(PROGRAM_HANGING, pass);
    glBindVertexArray(H.vao);
    glDrawElements(GL_TRIANGLES, hangings->index_count, GL_UNSIGNED_INT, NULL);
}
