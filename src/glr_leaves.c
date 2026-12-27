#include "glr_leaves.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "glr_gl.h"
#include "glr_programs.h"
#include "leaves.h"

#define CORNERS 4
#define FLOCK 10 /* petals drawn for each leaf that flies: leaves.glsl; */
#define LEAST_FLOCK 5 /* when time is short */

typedef struct {
    GLuint marks, vao;
    float flock; /* so many are drawn for each mark */
} LeafBuffer;

static struct {
    LeafBuffer flying, lying;
    const Leaves *lying_of; /* whose the card has, and how old they are */
    uint32_t lying_changes;
} V;

static void buffer_init(LeafBuffer *buffer, float flock);
static void flock_set(LeafBuffer *buffer, float flock);
static void draw(const LeafBuffer *buffer, const LeafMark *marks, int32_t count, bool is_new);

void glr_leaves_init(void) {
    buffer_init(&V.flying, FLOCK);
    buffer_init(&V.lying, 1);
    glBindVertexArray(0);
}

void glr_leaves_shutdown(void) {
    glDeleteBuffers(1, &V.flying.marks);
    glDeleteBuffers(1, &V.lying.marks);
    glDeleteVertexArrays(1, &V.flying.vao);
    glDeleteVertexArrays(1, &V.lying.vao);
    memset(&V, 0, sizeof V);
}

void glr_leaves_draw(const LookScene *look) {
    const Leaves *leaves = look->leaves;
    if (!leaves || (look->tricks_off & LOOK_LEAVES)) {
        return;
    }
    glr_program_use(PROGRAM_LEAVES, PASS_PICTURE);
    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    const bool is_new = V.lying_of != leaves || V.lying_changes != leaves->lying_changes;
    /* the last petal of a flock grows bit by bit: leaves.glsl */
    const float flock = lerpf(LEAST_FLOCK, FLOCK, look->quality.of[QUALITY_SMALL]);
    flock_set(&V.flying, flock);
    draw(&V.lying, leaves->lying, leaves->lying_count, is_new);
    draw(&V.flying, leaves->shown, leaves->shown_count, false); /* the shadows have sent them */
    V.lying_of = leaves;
    V.lying_changes = leaves->lying_changes;
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
}

void glr_leaves_draw_shadows(const LookScene *look, LookPass pass) {
    if (look->leaves && !(look->tricks_off & LOOK_LEAVES)) {
        glr_program_use(PROGRAM_LEAVES, pass);
        draw(&V.flying, look->leaves->shown, look->leaves->shown_count, true);
    }
}

static void buffer_init(LeafBuffer *buffer, float flock) {
    glGenBuffers(1, &buffer->marks);
    glGenVertexArrays(1, &buffer->vao);
    glBindVertexArray(buffer->vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffer->marks);
    const GLsizei size = sizeof(LeafMark);
#define FIELD(member) (const void *)offsetof(LeafMark, member)
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, size, FIELD(at));
    glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, size, FIELD(along));
    glVertexAttribPointer(2, 4, GL_BYTE, GL_TRUE, size, FIELD(normal));
    glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, size, FIELD(look));
#undef FIELD
    for (GLuint i = 0; i < 4; i++) {
        glEnableVertexAttribArray(i);
    }
    flock_set(buffer, flock);
}

static void flock_set(LeafBuffer *buffer, float flock) {
    buffer->flock = flock;
    glBindVertexArray(buffer->vao);
    for (GLuint i = 0; i < 4; i++) {
        glVertexAttribDivisor(i, (GLuint)ceilf(flock));
    }
}

static void draw(const LeafBuffer *buffer, const LeafMark *marks, int32_t count, bool is_new) {
    if (count == 0) {
        return;
    }
    glBindVertexArray(buffer->vao);
    if (is_new) {
        glBindBuffer(GL_ARRAY_BUFFER, buffer->marks);
        glBufferData(GL_ARRAY_BUFFER, count * (GLsizeiptr)sizeof *marks, marks, GL_STREAM_DRAW);
    }
    glUniform1f(glGetUniformLocation(glr_program(PROGRAM_LEAVES), "uFlock"), buffer->flock);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, CORNERS, count * (int32_t)ceilf(buffer->flock));
}
