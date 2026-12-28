#include "glr_trees.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "glr_gl.h"
#include "glr_programs.h"

#define CORNERS 4    /* of a sign, and of a square of a body */
#define PER_SQUARE 6 /* corners of its two triangles */
#define BALL_COLS 16 /* COLS in tree_body.glsl */
#define BALL_ROWS 8  /* ROWS */
#define BALL_CORNERS (BALL_COLS * BALL_ROWS * PER_SQUARE)
#define CAST_STEP 2 /* a shadow is thrown by a ball of half as many squares each way */
#define CAST_CORNERS (BALL_CORNERS / (CAST_STEP * CAST_STEP))
#define POST_SQUARES 8 /* SIDES: the first squares of the ball, wound round a post */
#define PART_FIELDS 4
#define SIGN_FIELD PART_FIELDS /* the first attribute of a sign */

typedef enum {
    LIST_CLOUDS,
    LIST_FAR_CLOUDS,
    LIST_WOOD,
    LIST_CAST_CLOUDS, /* one for each shadow map */
    LIST_CAST_WOOD = LIST_CAST_CLOUDS + TREE_SHADOW_MAPS,
    LIST_MIRRORED_CLOUDS = LIST_CAST_WOOD + TREE_SHADOW_MAPS,
    LIST_MIRRORED_WOOD,
    LIST_SIGNED,
    LIST_SIGNED_WOOD, /* one for each range */
    LISTS = LIST_SIGNED_WOOD + SIGN_RANGES
} PartList;

static const GLuint TWO[PER_SQUARE] = { 0, 1, 2, 0, 2, 3 }; /* corners of a square */

static struct {
    GLuint parts[LISTS], signs, body_order, sign_order;
    GLuint body_vao, sign_vao;
    SignRun foliage[SIGN_PATTERNS][SIGN_RANGES], bark[SIGN_RANGES];
} T;

static const TreeParts *list_of(const LookTrees *look, PartList list);
static void read_parts_from(PartList list, int32_t first);
static void draw_wood(uint32_t program, const LookTrees *look, PartList wood);
static void draw_balls(uint32_t program, const LookTrees *look, PartList clouds);
static bool order_corners(const TreeSigns *signs);
static void order_ball(GLuint *out, GLuint step);
static void draw_signs(uint32_t program, const LookTrees *look);
static void draw_run(SignRun signs, int32_t parts);
static void set_wood(uint32_t program, bool is_wood);

bool glr_trees_init(void) {
    TreeSigns signs;
    if (!tree_signs_make(&signs)) {
        return false;
    }
    const size_t vertices = (size_t)signs.count * CORNERS;
    TreeSign *four = malloc(vertices * sizeof *four);
    if (!four || !order_corners(&signs)) {
        free(four);
        tree_signs_free(&signs);
        return false;
    }
    for (size_t i = 0; i < vertices; i++) {
        four[i] = signs.signs[i / CORNERS];
    }
    memcpy(T.foliage, signs.foliage, sizeof T.foliage);
    memcpy(T.bark, signs.bark, sizeof T.bark);
    glGenBuffers(LISTS, T.parts);
    glGenBuffers(1, &T.signs);
    glGenVertexArrays(1, &T.body_vao);
    glBindVertexArray(T.body_vao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, T.body_order);
    read_parts_from(LIST_CLOUDS, 0);
    glGenVertexArrays(1, &T.sign_vao);
    glBindVertexArray(T.sign_vao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, T.sign_order);
    read_parts_from(LIST_SIGNED, 0);
    glBindBuffer(GL_ARRAY_BUFFER, T.signs);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(vertices * sizeof *four), four, GL_STATIC_DRAW);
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
    free(four);
    tree_signs_free(&signs);
    return true;
}

/* The squares of a ball, each over `step` columns and rows of its corners. */
static void order_ball(GLuint *out, GLuint step) {
    for (GLuint row = 0; row < BALL_ROWS; row += step) {
        for (GLuint col = 0; col < BALL_COLS; col += step) {
            const GLuint west = row * (BALL_COLS + 1) + col, below = step * (BALL_COLS + 1);
            const GLuint around[CORNERS] = { west, west + step, west + below + step, west + below };
            for (int32_t i = 0; i < PER_SQUARE; i++) {
                *out++ = around[TWO[i]];
            }
        }
    }
}

/* Each corner is worked out once and shared by the triangles that meet there: a cloud has 153 and
 * not 768. The array objects take these buffers when they are made. */
static bool order_corners(const TreeSigns *signs) {
    GLuint body[BALL_CORNERS + CAST_CORNERS];
    order_ball(body, 1);
    order_ball(&body[BALL_CORNERS], CAST_STEP);
    const size_t count = (size_t)signs->count * PER_SQUARE;
    GLuint *order = malloc(count * sizeof *order);
    if (!order) {
        return false;
    }
    for (size_t i = 0; i < count; i++) {
        order[i] = (GLuint)(i / PER_SQUARE) * CORNERS + TWO[i % PER_SQUARE];
    }
    glBindVertexArray(0);
    glGenBuffers(1, &T.body_order);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, T.body_order);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof body, body, GL_STATIC_DRAW);
    glGenBuffers(1, &T.sign_order);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, T.sign_order);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(count * sizeof *order), order,
                 GL_STATIC_DRAW);
    free(order);
    return true;
}

void glr_trees_shutdown(void) {
    if (T.signs) {
        glDeleteBuffers(LISTS, T.parts);
        const GLuint buffers[] = { T.signs, T.body_order, T.sign_order };
        glDeleteBuffers(3, buffers);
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
    const TreeParts *const parts[LISTS] = { &look->clouds,
                                            &look->far_clouds,
                                            &look->wood,
                                            &look->cast_clouds[0],
                                            &look->cast_clouds[1],
                                            &look->cast_wood[0],
                                            &look->cast_wood[1],
                                            &look->mirrored_clouds,
                                            &look->mirrored_wood,
                                            &look->signed_clouds,
                                            &look->signed_wood[SIGNS_NEAR],
                                            &look->signed_wood[SIGNS_FAR],
                                            &look->signed_wood[SIGNS_FARTHER],
                                            &look->signed_wood[SIGNS_FARTHEST] };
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

void glr_trees_draw(const LookTrees *look) {
    glBindVertexArray(T.body_vao);
    glEnable(
        GL_CULL_FACE); /* PERF: a ball hides its own far side; not in a shadow, which has holes */
    glCullFace(GL_FRONT);
    glr_program_use(PROGRAM_TREE_BODY, PASS_PICTURE);
    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE); /* for the leaves on their rims */
    draw_balls(glr_program(PROGRAM_TREE_BODY), look, LIST_CLOUDS);
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glr_program_use(PROGRAM_TREE_FAR, PASS_PICTURE);
    draw_balls(glr_program(PROGRAM_TREE_FAR), look, LIST_FAR_CLOUDS);
    glDisable(GL_CULL_FACE);
    draw_wood(glr_program(PROGRAM_TREE_FAR), look, LIST_WOOD);
    glr_program_use(PROGRAM_TREE_SIGNS, PASS_PICTURE);
    draw_signs(glr_program(PROGRAM_TREE_SIGNS), look);
}

void glr_trees_draw_mirrored(const LookTrees *look) {
    glBindVertexArray(T.body_vao);
    glr_program_use(PROGRAM_TREE_FAR, PASS_PICTURE);
    draw_balls(glr_program(PROGRAM_TREE_FAR), look, LIST_MIRRORED_CLOUDS);
    draw_wood(glr_program(PROGRAM_TREE_FAR), look, LIST_MIRRORED_WOOD);
}

void glr_trees_draw_shadows(uint32_t program, const LookTrees *look, int32_t map) {
    glBindVertexArray(T.body_vao);
    draw_wood(program, look, (PartList)(LIST_CAST_WOOD + map));
    draw_balls(program, look, (PartList)(LIST_CAST_CLOUDS + map));
}

static void draw_wood(uint32_t program, const LookTrees *look, PartList wood) {
    set_wood(program, true);
    read_parts_from(wood, 0);
    glDrawElementsInstanced(GL_TRIANGLES, POST_SQUARES * PER_SQUARE, GL_UNSIGNED_INT, NULL,
                            list_of(look, wood)->count);
}

/* only what is near and in the picture is round */
static void draw_balls(uint32_t program, const LookTrees *look, PartList clouds) {
    const bool is_near = clouds == LIST_CLOUDS;
    const size_t from = is_near ? 0 : BALL_CORNERS * sizeof(GLuint);
    set_wood(program, false);
    read_parts_from(clouds, 0);
    glDrawElementsInstanced(GL_TRIANGLES, is_near ? BALL_CORNERS : CAST_CORNERS, GL_UNSIGNED_INT,
                            (const void *)from, list_of(look, clouds)->count);
}

static void draw_signs(uint32_t program, const LookTrees *look) {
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
        read_parts_from((PartList)(LIST_SIGNED_WOOD + range), 0);
        draw_run(T.bark[range], look->signed_wood[range].count);
    }
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
}

static void draw_run(SignRun signs, int32_t parts) {
    const size_t from = (size_t)signs.first * PER_SQUARE * sizeof(GLuint);
    glDrawElementsInstanced(GL_TRIANGLES, signs.count * PER_SQUARE, GL_UNSIGNED_INT,
                            (const void *)from, parts);
}

static void set_wood(uint32_t program, bool is_wood) {
    glUniform1f(glGetUniformLocation(program, "uWood"), is_wood);
}
