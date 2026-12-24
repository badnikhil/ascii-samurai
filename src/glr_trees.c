#include "glr_trees.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "glr_gl.h"

#define VERTICES_PER_SIGN 6
#define BALL_VERTICES (14 * 8 * 6) /* COLS * ROWS * 6 in tree_body.glsl */
#define POST_VERTICES (8 * 6)      /* and SIDES * 6 */
#define PART_FIELDS 4
#define SIGN_FIELD PART_FIELDS /* the first attribute of a sign */

typedef enum { LIST_CLOUDS, LIST_WOOD, LIST_CAST_CLOUDS, LIST_CAST_WOOD, LIST_SIGNED,
               LIST_SIGNED_NEAR, LIST_SIGNED_FAR, LISTS } PartList;

static struct {
    GLuint parts[LISTS], signs;
    GLuint body_vao, sign_vao;
    SignRun foliage[SIGN_PATTERNS][SIGN_RANGES], bark[SIGN_RANGES];
} T;

static const TreeParts *list_of(const LookTrees *look, PartList list);
static void read_parts_from(PartList list, int32_t first);
static void draw_bodies(uint32_t program, const LookTrees *look, PartList clouds, PartList wood);
static void draw_run(SignRun signs, int32_t parts);
static void set_wood(uint32_t program, bool is_wood);

bool glr_trees_init(void) {
    TreeSigns signs;
    if (!tree_signs_make(&signs)) {
        return false;
    }
    const size_t vertices = (size_t)signs.count * VERTICES_PER_SIGN;
    TreeSign *six = malloc(vertices * sizeof *six);
    if (!six) {
        tree_signs_free(&signs);
        return false;
    }
    for (size_t i = 0; i < vertices; i++) {
        six[i] = signs.signs[i / VERTICES_PER_SIGN];
    }
    memcpy(T.foliage, signs.foliage, sizeof T.foliage);
    memcpy(T.bark, signs.bark, sizeof T.bark);
    glGenBuffers(LISTS, T.parts);
    glGenBuffers(1, &T.signs);
    glGenVertexArrays(1, &T.body_vao);
    glBindVertexArray(T.body_vao);
    read_parts_from(LIST_CLOUDS, 0);
    glGenVertexArrays(1, &T.sign_vao);
    glBindVertexArray(T.sign_vao);
    read_parts_from(LIST_SIGNED, 0);
    glBindBuffer(GL_ARRAY_BUFFER, T.signs);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(vertices * sizeof *six), six, GL_STATIC_DRAW);
    const GLsizei size = sizeof(TreeSign);
    glVertexAttribPointer(SIGN_FIELD, 4, GL_FLOAT, GL_FALSE, size,
                          (const void *)offsetof(TreeSign, on));
    glVertexAttribPointer(SIGN_FIELD + 1, 4, GL_FLOAT, GL_FALSE, size,
                          (const void *)offsetof(TreeSign, turn_rad));
    glVertexAttribIPointer(SIGN_FIELD + 2, 1, GL_UNSIGNED_INT, size,
                           (const void *)offsetof(TreeSign, seed));
    for (GLuint i = 0; i < 3; i++) {
        glEnableVertexAttribArray(SIGN_FIELD + i);
    }
    free(six);
    tree_signs_free(&signs);
    return true;
}

void glr_trees_shutdown(void) {
    if (T.signs) {
        glDeleteBuffers(LISTS, T.parts);
        glDeleteBuffers(1, &T.signs);
        const GLuint vaos[] = { T.body_vao, T.sign_vao };
        glDeleteVertexArrays(2, vaos);
    }
    memset(&T, 0, sizeof T);
}

void glr_trees_upload(const LookTrees *look) {
    for (int32_t i = 0; i < LISTS; i++) {
        const TreeParts *parts = list_of(look, (PartList)i);
        glBindBuffer(GL_ARRAY_BUFFER, T.parts[i]);
        glBufferData(GL_ARRAY_BUFFER, parts->count * (GLsizeiptr)sizeof(TreePart), parts->items,
                     GL_STREAM_DRAW);
    }
}

static const TreeParts *list_of(const LookTrees *look, PartList list) {
    const TreeParts *const parts[LISTS] = { &look->clouds,        &look->wood,
                                            &look->cast_clouds,   &look->cast_wood,
                                            &look->signed_clouds, &look->signed_wood[SIGNS_NEAR],
                                            &look->signed_wood[SIGNS_FAR] };
    return parts[list];
}

/* For the vertex array that is bound: its instances begin there. OpenGL 3.3 cannot be told so in
 * the call that draws. */
static void read_parts_from(PartList list, int32_t first) {
    glBindBuffer(GL_ARRAY_BUFFER, T.parts[list]);
    for (GLuint i = 0; i < PART_FIELDS; i++) {
        const size_t at = (size_t)first * sizeof(TreePart) + i * sizeof(Vec4);
        glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, sizeof(TreePart), (const void *)at);
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
}

void glr_trees_draw_bodies(uint32_t program, const LookTrees *look) {
    draw_bodies(program, look, LIST_CLOUDS, LIST_WOOD);
}

void glr_trees_draw_shadows(uint32_t program, const LookTrees *look) {
    draw_bodies(program, look, LIST_CAST_CLOUDS, LIST_CAST_WOOD);
}

static void draw_bodies(uint32_t program, const LookTrees *look, PartList clouds, PartList wood) {
    glBindVertexArray(T.body_vao);
    set_wood(program, false);
    read_parts_from(clouds, 0);
    glDrawArraysInstanced(GL_TRIANGLES, 0, BALL_VERTICES, list_of(look, clouds)->count);
    set_wood(program, true);
    read_parts_from(wood, 0);
    glDrawArraysInstanced(GL_TRIANGLES, 0, POST_VERTICES, list_of(look, wood)->count);
}

void glr_trees_draw_signs(uint32_t program, const LookTrees *look) {
    glBindVertexArray(T.sign_vao);
    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    set_wood(program, false);
    for (int32_t i = 0; i < TREE_SIGN_RUNS; i++) {
        const SignRun run = look->by_pattern[i];
        if (run.count > 0) {
            read_parts_from(LIST_SIGNED, run.first);
            draw_run(T.foliage[i / SIGN_RANGES][i % SIGN_RANGES], run.count);
        }
    }
    set_wood(program, true);
    for (int32_t range = 0; range < SIGN_RANGES; range++) {
        read_parts_from((PartList)(LIST_SIGNED_NEAR + range), 0);
        draw_run(T.bark[range], look->signed_wood[range].count);
    }
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
}

static void draw_run(SignRun signs, int32_t parts) {
    glDrawArraysInstanced(GL_TRIANGLES, signs.first * VERTICES_PER_SIGN,
                          signs.count * VERTICES_PER_SIGN, parts);
}

static void set_wood(uint32_t program, bool is_wood) {
    glUniform1f(glGetUniformLocation(program, "uWood"), is_wood);
}
