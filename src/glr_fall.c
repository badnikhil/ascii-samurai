#include "glr_fall.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "glr_gl.h"

#define SIGNS_MAX 50000
#define PASS_DEPTH_ONLY 4 /* uPass of fall_rock.glsl */
#define CORNERS 4
#define INDICES 6
#define MIST_SHEETS 5
#define MIST_QUADS (16 * 9)                  /* the net of a sheet, as in fall_mist.glsl */
#define SHEET_QUADS (60 * (FALL_LANES - 1))  /* as in fall_sheet.glsl */
#define STREAM_QUADS (20 * (FALL_LANES + 1)) /* as in fall_stream.glsl */
#define USUAL_M 24.0f

/* signs behind, in the sheet, before it, thrown up; and on the pool; at the usual distance */
static const int32_t FULL_PARTS[4] = { 3000, 21000, 6000, 5200 }, FULL_FOAM = 12000;
static const float LIGHT_SHARE = 0.72f; /* of them in the light picture */

static struct {
    GLuint rock, rock_vao, leaves, leaves_vao, corners, signs_vao, empty_vao, textures[2];
    uint32_t sent; /* the hash of the fall that the card has */
    uint32_t first_unit;
    bool has_corners; /* without them no sign is drawn */
} F;

static void leaves_init(void);
static void send_rock(const LookFall *fall);
static void send_ways(const LookScene *look);
static void ways_texture(int32_t index, GLsizei width, GLsizei height, const void *texels);
static void tell_place(uint32_t program, const LookScene *look);
static bool is_near(const LookScene *look);
static void draw_falling(GLuint program, const LookScene *look, float share);

void glr_fall_init(void) {
    memset(&F, 0, sizeof F);
    glGenVertexArrays(1, &F.empty_vao);
    glGenVertexArrays(1, &F.rock_vao);
    glGenBuffers(1, &F.rock);
    glBindVertexArray(F.rock_vao);
    glBindBuffer(GL_ARRAY_BUFFER, F.rock);
    const GLsizei size = sizeof(FallVertex);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, size, (void *)offsetof(FallVertex, pos));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, size, (void *)offsetof(FallVertex, normal));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, size, (void *)offsetof(FallVertex, on));
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, size, (void *)offsetof(FallVertex, size));
    glVertexAttribIPointer(4, 1, GL_UNSIGNED_INT, size, (void *)offsetof(FallVertex, bits));
    for (GLuint i = 0; i < 5; i++) {
        glEnableVertexAttribArray(i);
    }
    leaves_init();
    glGenVertexArrays(1, &F.signs_vao);
    glBindVertexArray(F.signs_vao);
    glGenBuffers(1, &F.corners);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, F.corners);
    static const uint32_t ORDER[INDICES] = { 0, 1, 2, 0, 2, 3 };
    uint32_t *corners = malloc(SIGNS_MAX * INDICES * sizeof *corners);
    if (corners) {
        for (int32_t i = 0; i < SIGNS_MAX * INDICES; i++) {
            corners[i] = (uint32_t)(i / INDICES * CORNERS) + ORDER[i % INDICES];
        }
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, SIGNS_MAX * INDICES * (GLsizeiptr)sizeof *corners,
                     corners, GL_STATIC_DRAW);
        F.has_corners = true;
    } else {
        fprintf(stderr, "look: out of memory for the signs of the waterfall\n");
    }
    free(corners);
    glGenTextures(2, F.textures);
}

void glr_fall_shutdown(void) {
    glDeleteTextures(2, F.textures);
    const GLuint buffers[] = { F.rock, F.corners, F.leaves };
    glDeleteBuffers(3, buffers);
    const GLuint vaos[] = { F.rock_vao, F.signs_vao, F.empty_vao, F.leaves_vao };
    glDeleteVertexArrays(4, vaos);
    memset(&F, 0, sizeof F);
}

void glr_fall_upload(const LookScene *look, uint32_t first_unit) {
    F.first_unit = first_unit;
    if (!look->fall.is_there) {
        return;
    }
    if (F.sent != look->fall.made_of) {
        F.sent = look->fall.made_of;
        send_rock(&look->fall);
        send_ways(look);
    }
    for (uint32_t i = 0; i < 2; i++) {
        glActiveTexture(GL_TEXTURE0 + first_unit + i);
        glBindTexture(GL_TEXTURE_2D, F.textures[i]);
    }
}

static void leaves_init(void) {
    glGenVertexArrays(1, &F.leaves_vao);
    glGenBuffers(1, &F.leaves);
    glBindVertexArray(F.leaves_vao);
    glBindBuffer(GL_ARRAY_BUFFER, F.leaves);
    const GLsizei size = sizeof(FallLeaf);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, size, (void *)offsetof(FallLeaf, at));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, size, (void *)offsetof(FallLeaf, along));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, size, (void *)offsetof(FallLeaf, size));
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, size, (void *)offsetof(FallLeaf, sways));
    glVertexAttribIPointer(4, 1, GL_UNSIGNED_INT, size, (void *)offsetof(FallLeaf, glyph));
    for (GLuint i = 0; i < 5; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
}

static void send_rock(const LookFall *fall) {
    glBindBuffer(GL_ARRAY_BUFFER, F.rock);
    glBufferData(GL_ARRAY_BUFFER, fall->rock_count * (GLsizeiptr)sizeof(FallVertex), fall->rock,
                 GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, F.leaves);
    glBufferData(GL_ARRAY_BUFFER, fall->leaf_count * (GLsizeiptr)sizeof(FallLeaf), fall->leaves,
                 GL_STATIC_DRAW);
}

static void send_ways(const LookScene *look) {
    ways_texture(0, FALL_MOMENTS, FALL_LANES, look->fall_flow->way);
    ways_texture(1, POOL_MOMENTS, POOL_WAYS, look->fall.pool);
}

static void ways_texture(int32_t index, GLsizei width, GLsizei height, const void *texels) {
    glActiveTexture(GL_TEXTURE0 + F.first_unit + (GLenum)index);
    glBindTexture(GL_TEXTURE_2D, F.textures[index]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, width, height, 0, GL_RGBA, GL_FLOAT, texels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
}

void glr_fall_draw_rock(uint32_t program, const LookScene *look, bool is_picture) {
    if (!look->fall.is_there || !is_near(look)) {
        return;
    }
    tell_place(program, look);
    glBindVertexArray(F.rock_vao);
    if (is_picture) { /* PERF: first its depth alone, then each pixel is worked out once */
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glUniform1i(glGetUniformLocation(program, "uPass"), PASS_DEPTH_ONLY);
        glDrawArrays(GL_TRIANGLES, 0, look->fall.rock_count);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glUniform1i(glGetUniformLocation(program, "uPass"), 0);
    }
    glDrawArrays(GL_TRIANGLES, 0, look->fall.rock_count);
}

void glr_fall_draw_water(const FallPrograms *programs, const LookScene *look, bool is_light) {
    if (!look->fall.is_there || !F.has_corners || !is_near(look)) {
        return;
    }
    const float far_m = vec3_len(vec3_sub(look->camera.eye, look->waterfall->lip));
    const float share = (is_light ? LIGHT_SHARE : 1) * clampf(USUAL_M / far_m, 0.55f, 1.35f);
    glUseProgram(programs->leaf);
    tell_place(programs->leaf, look);
    glBindVertexArray(F.leaves_vao);
    glDrawArraysInstanced(GL_TRIANGLES, 0, INDICES, look->fall.leaf_count);
    glUseProgram(programs->basin);
    tell_place(programs->basin, look);
    glBindVertexArray(F.empty_vao);
    glDrawArrays(GL_TRIANGLES, 0, INDICES);
    glUseProgram(programs->stream);
    tell_place(programs->stream, look);
    glUniform4fv(glGetUniformLocation(programs->stream, "uStones"), LOOK_FALL_STONES,
                 &look->fall.stones[0].x);
    glDrawArrays(GL_TRIANGLES, 0, STREAM_QUADS * INDICES);
    glBindVertexArray(F.signs_vao);
    glUseProgram(programs->pool);
    tell_place(programs->pool, look);
    glDrawElements(GL_TRIANGLES, (int32_t)((float)FULL_FOAM * share) * INDICES, GL_UNSIGNED_INT,
                   NULL);
    glUseProgram(programs->sheet);
    tell_place(programs->sheet, look);
    glBindVertexArray(F.empty_vao);
    glDrawArrays(GL_TRIANGLES, 0, SHEET_QUADS * INDICES);
    glBindVertexArray(F.signs_vao);
    draw_falling(programs->water, look, share);
    glUseProgram(programs->mist);
    tell_place(programs->mist, look);
    glBindVertexArray(F.empty_vao);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLES, 0,
                 (is_light ? MIST_SHEETS - 1 : MIST_SHEETS) * MIST_QUADS * INDICES);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

/* strands, clots, drops and spray, all in one call */
static void draw_falling(GLuint program, const LookScene *look, float share) {
    glUseProgram(program);
    tell_place(program, look);
    int32_t parts[4], all = 0;
    for (int32_t i = 0; i < 4; i++) {
        parts[i] = (int32_t)((float)FULL_PARTS[i] * share);
        all += parts[i];
    }
    glUniform4iv(glGetUniformLocation(program, "uParts"), 1, parts);
    glUniform1f(glGetUniformLocation(program, "uOnHer"), look->fall_on_her);
    const FallFlow *flow = look->fall_flow;
    Vec4 strikes[FALL_STRIKES_MAX] = { { 0 } };
    for (int32_t i = 0; i < flow->strike_count; i++) {
        const FallStrike *strike = &flow->strikes[i];
        strikes[i] = (Vec4){ strike->at.x, strike->at.y, strike->at.z, strike->share };
    }
    glUniform4fv(glGetUniformLocation(program, "uStrikes"), FALL_STRIKES_MAX, &strikes[0].x);
    glUniform1i(glGetUniformLocation(program, "uStrikeCount"), flow->strike_count);
    glDrawElements(GL_TRIANGLES, all * INDICES, GL_UNSIGNED_INT, NULL);
}

static void tell_place(uint32_t program, const LookScene *look) {
    const Waterfall *fall = look->waterfall;
    const Vec3 lip = vec3_sub(fall->lip, look->origin);
    glUniform3f(glGetUniformLocation(program, "uLip"), lip.x, lip.y, lip.z);
    glUniform4f(glGetUniformLocation(program, "uFall"), fall->way.x, fall->way.y, fall->high_m,
                FALL_LIP_HALF_M);
    glUniform2f(glGetUniformLocation(program, "uStream"), look->fall_flow->lip_mps,
                look->fall_much);
    glUniform1f(glGetUniformLocation(program, "uLevel"), look->fall_flow->level_m);
    float shares[FALL_LANES];
    for (int32_t lane = 0; lane < FALL_LANES; lane++) {
        shares[lane] = look->fall_flow->share[lane] * FALL_LANES * look->fall_much;
    }
    glUniform4fv(glGetUniformLocation(program, "uShares"), FALL_LANES / 4, shares);
    glUniform1i(glGetUniformLocation(program, "uFallWays"), (GLint)F.first_unit);
    glUniform1i(glGetUniformLocation(program, "uPoolWays"), (GLint)F.first_unit + 1);
}

/* whether any of it can be in the picture */
static bool is_near(const LookScene *look) {
    const Vec3 to = vec3_sub(look->waterfall->lip, look->her);
    return vec2_len((Vec2){ to.x, to.y }) < 60;
}
