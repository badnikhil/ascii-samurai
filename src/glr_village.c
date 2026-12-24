#include "glr_village.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#define VERTICES_PER_FACE 6
#define VERTICES_PER_LETTER 6
#define PUFFS 1900 /* letters over each roof, as in smoke.glsl */

static struct {
    GLuint vao, faces, smoke_vao;
    uint32_t made; /* which village the card has */
} V;

static bool is_near(const VillageLook *village, Vec3 origin);

void glr_village_init(void) {
    memset(&V, 0, sizeof V);
    glGenVertexArrays(1, &V.smoke_vao);
    glGenVertexArrays(1, &V.vao);
    glGenBuffers(1, &V.faces);
    glBindVertexArray(V.vao);
    glBindBuffer(GL_ARRAY_BUFFER, V.faces);
    const GLsizei face = sizeof(VillageFace);
    for (GLuint i = 0; i < 4; i++) {
        glVertexAttribPointer(i, 3, GL_FLOAT, GL_FALSE, face,
                              (const void *)(offsetof(VillageFace, corner) + i * sizeof(Vec3)));
    }
    glVertexAttribIPointer(4, 2, GL_UNSIGNED_SHORT, face,
                           (const void *)offsetof(VillageFace, cols));
    glVertexAttribIPointer(5, 2, GL_UNSIGNED_BYTE, face,
                           (const void *)offsetof(VillageFace, stuff));
    glVertexAttribIPointer(6, 1, GL_UNSIGNED_INT, face, (const void *)offsetof(VillageFace, seed));
    for (GLuint i = 0; i < 7; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
}

void glr_village_shutdown(void) {
    glDeleteBuffers(1, &V.faces);
    glDeleteVertexArrays(1, &V.vao);
    glDeleteVertexArrays(1, &V.smoke_vao);
    memset(&V, 0, sizeof V);
}

void glr_village_draw(const VillageLook *village, Vec3 origin, GLint from_at) {
    if (!is_near(village, origin)) {
        return;
    }
    glBindVertexArray(V.vao);
    if (V.made != village->made) {
        V.made = village->made;
        glBindBuffer(GL_ARRAY_BUFFER, V.faces);
        glBufferData(GL_ARRAY_BUFFER, village->face_count * (GLsizeiptr)sizeof(VillageFace),
                     village->faces, GL_DYNAMIC_DRAW);
    }
    const Vec3 from = vec3_sub(village->at, origin);
    glUniform3f(from_at, from.x, from.y, from.z);
    glDrawArraysInstanced(GL_TRIANGLES, 0, VERTICES_PER_FACE, village->face_count);
}

void glr_village_draw_smoke(const VillageLook *village, Vec3 origin, GLint smoke_at) {
    if (!is_near(village, origin)) {
        return;
    }
    glBindVertexArray(V.smoke_vao);
    for (int32_t i = 0; i < village->smoke_count; i++) {
        const Vec4 smoke = village->smokes[i];
        const Vec3 at =
            vec3_sub(vec3_add(village->at, (Vec3){ smoke.x, smoke.y, smoke.z }), origin);
        glUniform4f(smoke_at, at.x, at.y, at.z, smoke.w);
        glDrawArrays(GL_TRIANGLES, 0, PUFFS * VERTICES_PER_LETTER);
    }
}

static bool is_near(const VillageLook *village, Vec3 origin) {
    return village->face_count > 0 &&
           hypotf(village->at.x - origin.x, village->at.y - origin.y) < GLR_VILLAGE_FAR_M;
}
