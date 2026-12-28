#include "glr_fowl.h"

#include <stddef.h>
#include <string.h>

#include "glr_gl.h"

/* the parts of the net: PART_ in fowl.glsl. Each is a sheet of cols x rows squares */
static const struct {
    uint8_t cols, rows;
} SHEETS[] = {
    { 14, 12 }, /* body, from its rear to its breast, and round */
    { 10, 8 },  /* neck */
    { 14, 10 }, /* head and bill */
    { 12, 4 },  /* left wing, from the shoulder out, and from its front to its back */
    { 12, 4 },  /* right wing */
    { 3, 6 },   /* tail, back and across */
    { 6, 2 },   /* left leg with its foot */
    { 6, 2 },   /* right leg */
    { 1, 1 },   /* far off: one letter for the whole bird */
};
#define SHEET_COUNT ((int32_t)(sizeof SHEETS / sizeof SHEETS[0]))
#define NET_CORNERS_MAX 4000
#define VEC4S ((GLuint)(sizeof(FowlMark) / sizeof(Vec4)))

typedef struct { /* a corner of a square: which sheet, and where on it, 0..255 */
    uint8_t part, along, across, spare;
} FowlCorner;

static GLuint vao, net, marks;
static int32_t corner_count;

static int32_t cut_net(FowlCorner *out) {
    int32_t count = 0;
    for (int32_t part = 0; part < SHEET_COUNT; part++) {
        const int32_t cols = SHEETS[part].cols, rows = SHEETS[part].rows;
        for (int32_t square = 0; square < cols * rows; square++) {
            static const int32_t AT[6][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 },
                                              { 0, 0 }, { 1, 1 }, { 0, 1 } };
            for (int32_t k = 0; k < 6; k++) {
                const int32_t along = square % cols + AT[k][0], across = square / cols + AT[k][1];
                out[count++] = (FowlCorner){ (uint8_t)part, (uint8_t)(255 * along / cols),
                                             (uint8_t)(255 * across / rows), 0 };
            }
        }
    }
    return count;
}

void glr_fowl_init(void) {
    static FowlCorner corners[NET_CORNERS_MAX];
    corner_count = cut_net(corners);
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &net);
    glBindBuffer(GL_ARRAY_BUFFER, net);
    glBufferData(GL_ARRAY_BUFFER, corner_count * (GLsizeiptr)sizeof corners[0], corners,
                 GL_STATIC_DRAW);
    glVertexAttribIPointer(0, 4, GL_UNSIGNED_BYTE, 0, NULL);
    glEnableVertexAttribArray(0);
    glGenBuffers(1, &marks);
    glBindBuffer(GL_ARRAY_BUFFER, marks);
    for (GLuint i = 0; i < VEC4S; i++) {
        glVertexAttribPointer(1 + i, 4, GL_FLOAT, GL_FALSE, sizeof(FowlMark),
                              (const void *)(i * sizeof(Vec4)));
        glVertexAttribDivisor(1 + i, 1);
        glEnableVertexAttribArray(1 + i);
    }
    glBindVertexArray(0);
}

void glr_fowl_shutdown(void) {
    glDeleteBuffers(1, &net);
    glDeleteBuffers(1, &marks);
    glDeleteVertexArrays(1, &vao);
    vao = net = marks = 0;
}

void glr_fowl_upload(const LookScene *look) {
    if (look->fowl.count > 0) {
        glBindBuffer(GL_ARRAY_BUFFER, marks);
        glBufferData(GL_ARRAY_BUFFER, look->fowl.count * (GLsizeiptr)sizeof look->fowl.marks[0],
                     look->fowl.marks, GL_STREAM_DRAW);
    }
}

void glr_fowl_draw(const LookScene *look, LookPass pass) {
    if (look->fowl.count > 0) {
        glr_program_use(pass == PASS_PICTURE ? PROGRAM_FOWL : PROGRAM_FOWL_SHADOW, pass);
        glBindVertexArray(vao);
        glDrawArraysInstanced(GL_TRIANGLES, 0, corner_count, look->fowl.count);
    }
}
