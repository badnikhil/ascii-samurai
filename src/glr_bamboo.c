#include "glr_bamboo.h"

#include <stddef.h>

#define STEM_JOINTS 14 /* as in bamboo.glsl */
#define LEAVES 264     /* of one culm, all of them */
#define LITTER 90
#define SHAFT_SIGNS 46
#define CORNERS 6

static struct {
    GLuint vao, instances;
} B;

void glr_bamboo_init(void) {
    glGenVertexArrays(1, &B.vao);
    glGenBuffers(1, &B.instances);
}

void glr_bamboo_shutdown(void) {
    glDeleteVertexArrays(1, &B.vao);
    glDeleteBuffers(1, &B.instances);
    B.vao = B.instances = 0;
}

void glr_bamboo_upload(const LookBamboo *look) {
    glBindBuffer(GL_ARRAY_BUFFER, B.instances);
    const LookCulms last = look->group[BAMBOO_GROUPS - 1];
    glBufferData(GL_ARRAY_BUFFER, (last.first + last.count) * (GLsizeiptr)sizeof(LookCulm),
                 look->culms, GL_STREAM_DRAW);
}

static void point_at(int32_t first) {
    const GLsizei culm = sizeof(LookCulm);
    const size_t from = (size_t)first * sizeof(LookCulm);
#define FIELD(member) (const void *)(from + offsetof(LookCulm, member))
    glBindVertexArray(B.vao);
    glBindBuffer(GL_ARRAY_BUFFER, B.instances);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, culm, FIELD(foot));
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, culm, FIELD(lean));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, culm, FIELD(radius_m));
    glVertexAttribIPointer(3, 1, GL_UNSIGNED_INT, culm, FIELD(seed));
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, culm, FIELD(has_leaves));
#undef FIELD
    for (GLuint i = 0; i < 5; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
}

void glr_bamboo_draw(GLuint program, BambooPart part, LookCulms culms, BambooLeafage leafage) {
    if (culms.count == 0) {
        return;
    }
    point_at(culms.first);
    const float leaves = LEAVES * leafage.share;
    glUniform1i(glGetUniformLocation(program, "uPart"), part);
    glUniform2f(glGetUniformLocation(program, "uLeaves"), leaves, leafage.larger);
    switch (part) {
    case BAMBOO_STEMS:
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 2 * STEM_JOINTS, culms.count);
        break;
    case BAMBOO_LEAVES:
        glDrawArraysInstanced(GL_TRIANGLES, 0, ((int32_t)leaves + 1) * CORNERS, culms.count);
        break;
    case BAMBOO_LITTER:
        glDrawArraysInstanced(GL_TRIANGLES, 0, LITTER * CORNERS, culms.count);
        break;
    case BAMBOO_SHAFTS:
        glDrawArraysInstanced(GL_TRIANGLES, 0, SHAFT_SIGNS * CORNERS, culms.count);
        break;
    }
}
