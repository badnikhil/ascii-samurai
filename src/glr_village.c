#include "glr_village.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "look_lamps.h"

#define VERTICES_PER_FACE 6
#define VERTICES_PER_LETTER 6
#define ROUND_FACES 4096
#define SAME_LAMP_M 0.01f
#define PUFFS 1900 /* letters over each roof, as in smoke.glsl */

typedef struct { /* copies of the faces that a lamp may reach */
    GLuint vao, faces;
    int32_t count;
    uint32_t made;
    Vec3 at; /* the lamp, in the world */
} Round;

static struct {
    Round round[LAMPS_WITH_SHADOW];
    GLuint closed_vao, cut_vao, faces, smoke_vao;
    uint32_t made; /* which village the card has */
} V;

static void read_from(GLuint vao, GLuint faces, int32_t first);
static void gather_round(Round *round, const VillageLook *village, Vec3 at);
static bool is_near(const VillageLook *village, Vec3 origin);

void glr_village_init(void) {
    memset(&V, 0, sizeof V);
    glGenVertexArrays(1, &V.smoke_vao);
    glGenVertexArrays(1, &V.closed_vao);
    glGenVertexArrays(1, &V.cut_vao);
    glGenBuffers(1, &V.faces);
    for (int32_t i = 0; i < LAMPS_WITH_SHADOW; i++) {
        glGenVertexArrays(1, &V.round[i].vao);
        glGenBuffers(1, &V.round[i].faces);
    }
}

/* what a vertex array reads from: the faces from number `first` on */
static void read_from(GLuint vao, GLuint faces, int32_t first) {
    const GLsizei face = sizeof(VillageFace);
    const size_t start = (size_t)first * sizeof(VillageFace);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, faces);
    for (GLuint i = 0; i < 4; i++) {
        glVertexAttribPointer(
            i, 3, GL_FLOAT, GL_FALSE, face,
            (const void *)(start + offsetof(VillageFace, corner) + i * sizeof(Vec3)));
    }
    glVertexAttribIPointer(4, 2, GL_UNSIGNED_SHORT, face,
                           (const void *)(start + offsetof(VillageFace, cols)));
    glVertexAttribIPointer(5, 3, GL_UNSIGNED_BYTE, face,
                           (const void *)(start + offsetof(VillageFace, stuff)));
    glVertexAttribIPointer(6, 1, GL_UNSIGNED_INT, face,
                           (const void *)(start + offsetof(VillageFace, seed)));
    for (GLuint i = 0; i < 7; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
}

void glr_village_shutdown(void) {
    glDeleteBuffers(1, &V.faces);
    for (int32_t i = 0; i < LAMPS_WITH_SHADOW; i++) {
        glDeleteVertexArrays(1, &V.round[i].vao);
        glDeleteBuffers(1, &V.round[i].faces);
    }
    glDeleteVertexArrays(1, &V.closed_vao);
    glDeleteVertexArrays(1, &V.cut_vao);
    glDeleteVertexArrays(1, &V.smoke_vao);
    memset(&V, 0, sizeof V);
}

void glr_village_draw(const VillageLook *village, Vec3 origin, LookPass pass) {
    if (!is_near(village, origin)) {
        return;
    }
    const int32_t closed = village->face_count - village->cut_count;
    if (V.made != village->made) {
        V.made = village->made;
        glBindBuffer(GL_ARRAY_BUFFER, V.faces);
        glBufferData(GL_ARRAY_BUFFER, village->face_count * (GLsizeiptr)sizeof(VillageFace),
                     village->faces, GL_STATIC_DRAW);
        read_from(V.closed_vao, V.faces, 0);
        read_from(V.cut_vao, V.faces, closed);
    }
    const Vec3 from = vec3_sub(village->at, origin);
    glr_program_use(PROGRAM_VILLAGE, pass);
    glUniform3f(glr_program_place(PROGRAM_VILLAGE, "uFrom"), from.x, from.y, from.z);
    glBindVertexArray(V.closed_vao);
    glDrawArraysInstanced(GL_TRIANGLES, 0, VERTICES_PER_FACE, closed);
    glBindVertexArray(V.cut_vao);
    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glDrawArraysInstanced(GL_TRIANGLES, 0, VERTICES_PER_FACE, village->cut_count);
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
}

void glr_village_draw_round(const VillageLook *village, Vec3 origin, int32_t light, Vec3 at,
                            GLint from_at) {
    if (!is_near(village, origin)) {
        return;
    }
    Round *round = &V.round[light];
    const Vec3 in_world = vec3_add(at, origin), from = vec3_sub(village->at, origin);
    if (round->made != village->made || vec3_len(vec3_sub(in_world, round->at)) > SAME_LAMP_M) {
        gather_round(round, village, in_world);
    }
    glUniform3f(from_at, from.x, from.y, from.z);
    glBindVertexArray(round->vao);
    glDrawArraysInstanced(GL_TRIANGLES, 0, VERTICES_PER_FACE, round->count);
}

static void gather_round(Round *round, const VillageLook *village, Vec3 at) {
    static VillageFace near[ROUND_FACES];
    const Vec3 lamp = vec3_sub(at, village->at);
    round->count = 0;
    round->made = village->made;
    round->at = at;
    for (int32_t i = 0; i < village->face_count - village->cut_count; i++) {
        const VillageFace *face = &village->faces[i];
        if (face->stuff != FACE_LANTERN && round->count < ROUND_FACES &&
            vec3_len(vec3_sub(face->corner[0], lamp)) < LAMP_REACH_M) {
            near[round->count++] = *face;
        }
    }
    glBindBuffer(GL_ARRAY_BUFFER, round->faces);
    glBufferData(GL_ARRAY_BUFFER, round->count * (GLsizeiptr)sizeof(VillageFace), near,
                 GL_STATIC_DRAW);
    read_from(round->vao, round->faces, 0);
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
