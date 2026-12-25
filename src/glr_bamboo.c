#include "glr_bamboo.h"

#include <stddef.h>

#define STEM_JOINTS 14 /* as in bamboo.glsl */
#define TWIGS 40       /* and as many leaves as fit on them, as in bamboo.glsl */
#define LEAVES (TWIGS * 2 * 7)
#define TWIG_PARTS 2
#define LITTER 120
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

void glr_bamboo_fallen(const LookBamboo *look) {
    static const uint8_t NONE = 0;
    const bool grows = look->fallen != NULL;
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, grows ? look->fallen_cols : 1,
                 grows ? look->fallen_rows : 1, 0, GL_RED, GL_UNSIGNED_BYTE,
                 grows ? look->fallen : &NONE);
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
    const float leaves = (part == BAMBOO_LITTER ? LITTER : LEAVES) * leafage.share;
    glUniform1i(glGetUniformLocation(program, "uPart"), part);
    glUniform2f(glGetUniformLocation(program, "uLeaves"), leaves, leafage.larger);
    switch (part) {
    case BAMBOO_STEMS:
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 2 * STEM_JOINTS, culms.count);
        break;
    case BAMBOO_LEAVES:
    case BAMBOO_LITTER:
        glDrawArraysInstanced(GL_TRIANGLES, 0, ((int32_t)leaves + 1) * CORNERS, culms.count);
        break;
    case BAMBOO_TWIGS:
        glDrawArraysInstanced(GL_TRIANGLES, 0, TWIGS * TWIG_PARTS * CORNERS, culms.count);
        break;
    }
}
