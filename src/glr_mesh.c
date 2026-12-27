#include "glr_mesh.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "hero_mesh.h"

static GLuint bones_buffer, bones_before;

static void send_all_of_her(MeshBuffers *buffers, const LookScene *look);
static bool is_sent(MeshBuffers *buffers, const SolidMesh *mesh);
static void point_at_motion(const MeshBuffers *buffers);
static void swap_motion(MeshBuffers *buffers);
static void swap_names(GLuint *a, GLuint *b);

void glr_mesh_init(MeshBuffers *buffers) {
    glGenBuffers(1, &buffers->vertices);
    glGenBuffers(1, &buffers->indices);
    glGenBuffers(1, &buffers->letters);
    glGenBuffers(1, &buffers->letter_lamps);
    glGenVertexArrays(1, &buffers->mesh_vao);
    glBindVertexArray(buffers->mesh_vao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers->indices);
    glBindBuffer(GL_ARRAY_BUFFER, buffers->vertices);
    const GLsizei vertex = sizeof(MeshVertex), letter = sizeof(MeshLetter);
#define FIELD(type, member) (const void *)offsetof(type, member)
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, vertex, FIELD(MeshVertex, pos));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, vertex, FIELD(MeshVertex, normal));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, vertex, FIELD(MeshVertex, place));
    glVertexAttribIPointer(3, 1, GL_UNSIGNED_BYTE, vertex, FIELD(MeshVertex, stuff));
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, vertex, FIELD(MeshVertex, weave));
    glVertexAttribIPointer(5, 1, GL_UNSIGNED_BYTE, vertex, FIELD(MeshVertex, part));
    glVertexAttribPointer(6, 1, GL_UNSIGNED_BYTE, GL_TRUE, vertex, FIELD(MeshVertex, share));
    for (GLuint i = 0; i < 7; i++) {
        glEnableVertexAttribArray(i);
    }
    glGenVertexArrays(1, &buffers->letter_vao);
    glBindVertexArray(buffers->letter_vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffers->letters);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, letter, FIELD(MeshLetter, pos));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, letter, FIELD(MeshLetter, normal));
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, letter, FIELD(MeshLetter, grain));
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, letter, FIELD(MeshLetter, half_m));
    glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, letter, FIELD(MeshLetter, place));
    glVertexAttribIPointer(5, 1, GL_UNSIGNED_INT, letter, FIELD(MeshLetter, seed));
    glVertexAttribIPointer(6, 1, GL_UNSIGNED_BYTE, letter, FIELD(MeshLetter, stuff));
    glVertexAttribIPointer(7, 1, GL_UNSIGNED_BYTE, letter, FIELD(MeshLetter, lamp));
#undef FIELD
    for (GLuint i = 0; i < 8; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
}

void glr_mesh_split(MeshBuffers *buffers) {
    glGenBuffers(1, &buffers->motion);
    glGenBuffers(1, &buffers->motion_before);
    point_at_motion(buffers);
    glEnableVertexAttribArray(7);
}

static void point_at_motion(const MeshBuffers *buffers) {
    glBindVertexArray(buffers->mesh_vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffers->motion);
    const GLsizei stride = sizeof(MeshMotion);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void *)offsetof(MeshMotion, pos));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void *)offsetof(MeshMotion, normal));
    glBindBuffer(GL_ARRAY_BUFFER, buffers->motion_before);
    glVertexAttribPointer(7, 3, GL_FLOAT, GL_FALSE, stride, (void *)offsetof(MeshMotion, pos));
}

void glr_mesh_shutdown(MeshBuffers *buffers) {
    const GLuint held[] = { buffers->vertices, buffers->indices, buffers->letters,
                            buffers->letter_lamps, buffers->motion, buffers->motion_before };
    glDeleteBuffers(sizeof held / sizeof held[0], held);
    glDeleteVertexArrays(1, &buffers->mesh_vao);
    glDeleteVertexArrays(1, &buffers->letter_vao);
    free(buffers->sent);
    memset(buffers, 0, sizeof *buffers);
}

void glr_bones_init(void) {
    GLuint *const BUFFERS[2] = { &bones_buffer, &bones_before };
    for (int32_t i = 0; i < 2; i++) {
        glGenBuffers(1, BUFFERS[i]);
        glBindBuffer(GL_UNIFORM_BUFFER, *BUFFERS[i]);
        glBufferData(GL_UNIFORM_BUFFER, sizeof(((FormBones *)0)->of), NULL, GL_STREAM_DRAW);
    }
}

void glr_bones_shutdown(void) {
    glDeleteBuffers(1, &bones_buffer);
    glDeleteBuffers(1, &bones_before);
    bones_buffer = bones_before = 0;
}

void glr_mesh_upload(MeshBuffers *buffers, const SolidMesh *mesh) {
    glBindVertexArray(buffers->mesh_vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffers->vertices);
    glBufferData(GL_ARRAY_BUFFER, mesh->vertex_count * (GLsizeiptr)sizeof(MeshVertex),
                 mesh->vertices, GL_STREAM_DRAW);
    if (!is_sent(buffers, mesh)) {
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, mesh->index_count * (GLsizeiptr)sizeof(uint32_t),
                     mesh->indices, GL_DYNAMIC_DRAW);
    }
    glBindBuffer(GL_ARRAY_BUFFER, buffers->letters);
    glBufferData(GL_ARRAY_BUFFER, mesh->letter_count * (GLsizeiptr)sizeof(MeshLetter),
                 mesh->letters, GL_STREAM_DRAW);
}

/* PERF: of the men half of each vertex, and no triangles: 1.6 MB a picture become 0.8. */
void glr_mesh_upload_folk(MeshBuffers *buffers, const LookScene *look) {
    const SolidMesh *mesh = &look->folk;
    if (mesh->vertex_count == 0) {
        return;
    }
    glBindVertexArray(buffers->mesh_vao);
    const GLsizeiptr size = mesh->vertex_count * (GLsizeiptr)sizeof(MeshMotion);
    const bool are_the_same = buffers->made == look->folk_places.made;
    if (are_the_same) {
        swap_motion(buffers);
    } else {
        buffers->made = look->folk_places.made;
        glBindBuffer(GL_ARRAY_BUFFER, buffers->vertices);
        glBufferData(GL_ARRAY_BUFFER, mesh->vertex_count * (GLsizeiptr)sizeof(MeshVertex),
                     mesh->vertices, GL_STATIC_DRAW);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, mesh->index_count * (GLsizeiptr)sizeof(uint32_t),
                     mesh->indices, GL_STATIC_DRAW);
    }
    glBindBuffer(GL_ARRAY_BUFFER, buffers->motion);
    glBufferData(GL_ARRAY_BUFFER, size, look->folk_motion, GL_STREAM_DRAW);
    if (!are_the_same) { /* others than before: they have not moved yet */
        glBindBuffer(GL_ARRAY_BUFFER, buffers->motion_before);
        glBufferData(GL_ARRAY_BUFFER, size, look->folk_motion, GL_STREAM_DRAW);
    }
}

/* What is there becomes the picture before. PERF: copied on the card it took 0.4 to 0.7 ms. */
static void swap_motion(MeshBuffers *buffers) {
    swap_names(&buffers->motion, &buffers->motion_before);
    point_at_motion(buffers);
}

static void swap_names(GLuint *a, GLuint *b) {
    const GLuint was = *a;
    *a = *b;
    *b = was;
}

/* PERF: her forms go to the card once, and both sets of their triangles with them. A picture brings
 * their bones and the points of what bends freely: a quarter of her, and none of the triangles. */
void glr_mesh_upload_her(MeshBuffers *buffers, const LookScene *look) {
    const SolidMesh *mesh = &look->hero;
    if (mesh->vertex_count > 0) {
        swap_names(&bones_buffer, &bones_before);
    }
    glBindBufferBase(GL_UNIFORM_BUFFER, BONES_BINDING, bones_buffer); /* the men's meshes too */
    glBindBufferBase(GL_UNIFORM_BUFFER, BONES_BEFORE_BINDING, bones_before);
    if (mesh->vertex_count == 0) {
        return;
    }
    const FormBones *bones = &look->bones;
    glBindBuffer(GL_UNIFORM_BUFFER, bones_buffer);
    glBufferData(GL_UNIFORM_BUFFER, sizeof bones->of, bones->of, GL_STREAM_DRAW);
    const GLsizeiptr one = sizeof(MeshMotion);
    if (buffers->sent_count == mesh->vertex_count) {
        swap_motion(buffers);
        glBindBuffer(GL_ARRAY_BUFFER, buffers->motion);
        glBufferSubData(GL_ARRAY_BUFFER, bones->moving_first * one,
                        (bones->moving_end - bones->moving_first) * one,
                        look->hero_motion + bones->moving_first);
        return;
    }
    buffers->sent_count = mesh->vertex_count;
    send_all_of_her(buffers, look);
}

static void send_all_of_her(MeshBuffers *buffers, const LookScene *look) {
    const GLsizeiptr count = look->hero.vertex_count, index = sizeof(uint32_t);
    glBindVertexArray(buffers->mesh_vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffers->vertices);
    glBufferData(GL_ARRAY_BUFFER, count * (GLsizeiptr)sizeof(MeshVertex), look->hero.vertices,
                 GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, buffers->motion);
    glBufferData(GL_ARRAY_BUFFER, count * (GLsizeiptr)sizeof(MeshMotion), look->hero_motion,
                 GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, buffers->motion_before);
    glBufferData(GL_ARRAY_BUFFER, count * (GLsizeiptr)sizeof(MeshMotion), look->hero_motion,
                 GL_DYNAMIC_DRAW);
    int32_t near_count, far_count;
    const uint32_t *near = forms_indices(false, &near_count);
    const uint32_t *far = forms_indices(true, &far_count);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (near_count + far_count) * index, NULL, GL_STATIC_DRAW);
    glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, near_count * index, near);
    glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, near_count * index, far_count * index, far);
}

/* whether the card has these triangles already; if not, they are noted as sent */
static bool is_sent(MeshBuffers *buffers, const SolidMesh *mesh) {
    const size_t size = (size_t)mesh->index_count * sizeof *mesh->indices;
    if (buffers->sent && buffers->sent_count == mesh->index_count &&
        memcmp(buffers->sent, mesh->indices, size) == 0) {
        return true;
    }
    if (buffers->sent_max < mesh->index_max) {
        free(buffers->sent);
        buffers->sent = malloc((size_t)mesh->index_max * sizeof *buffers->sent);
        buffers->sent_max = buffers->sent ? mesh->index_max : 0;
    }
    if (buffers->sent) { /* without it they are sent every time */
        memcpy(buffers->sent, mesh->indices, size);
        buffers->sent_count = mesh->index_count;
    }
    return false;
}

void glr_mesh_draw(const MeshBuffers *buffers, const SolidMesh *mesh, Vec3 from, LookPass pass) {
    const ProgramId program = pass == PASS_PICTURE ? PROGRAM_MESH : PROGRAM_MESH_SHADOW;
    glr_program_use(program, pass);
    glUniform3f(glr_program_place(program, "uFrom"), from.x, from.y, from.z);
    glBindVertexArray(buffers->mesh_vao);
    glDrawElements(GL_TRIANGLES, mesh->index_count, GL_UNSIGNED_INT, NULL);
}

void glr_mesh_draw_letters(const MeshBuffers *buffers, const SolidMesh *mesh, Vec3 from) {
    glr_program_use(PROGRAM_THINGS, PASS_PICTURE);
    glUniform3f(glr_program_place(PROGRAM_THINGS, "uFrom"), from.x, from.y, from.z);
    glBindVertexArray(buffers->letter_vao);
    glDrawArraysInstanced(GL_TRIANGLES, 0, VERTICES_PER_LETTER, mesh->letter_count);
}

void glr_mesh_cut(const LookCut *cut) {
    static const ProgramId CUT[] = { PROGRAM_MESH, PROGRAM_THINGS, PROGRAM_RAIN };
    for (size_t i = 0; i < sizeof CUT / sizeof CUT[0]; i++) {
        glUseProgram(glr_program(CUT[i]));
        glUniform4fv(glr_program_place(CUT[i], "uHouse"), 1, &cut->house.x);
        glUniform4fv(glr_program_place(CUT[i], "uHouseMoves"), 1, &cut->moves.x);
    }
}
