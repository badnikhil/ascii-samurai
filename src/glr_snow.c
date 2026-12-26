#include "glr_snow.h"

#include <math.h>
#include <string.h>

#define FLAKES_MOST 16000.0f    /* by eye: round her, in the full picture */
#define NEAR_FLAKES_MOST 260.0f /* and between her and the eye */
#define THICK_MM_H 4.0f
#define MORE_FLAKES_POWER 0.45f /* by eye */
#define SEEN_FROM_MM_H 0.01f
#define PRINTS_SEEN_M 45.0f
#define CORNERS 6

typedef struct {
    float x, y, z, heading_rad; /* from the origin */
    float deep_m, own;
} PrintSeen;

static struct {
    GLuint vao, prints_vao, prints;
} S;

void glr_snow_init(void) {
    glGenVertexArrays(1, &S.vao);
    glGenVertexArrays(1, &S.prints_vao);
    glGenBuffers(1, &S.prints);
    glBindVertexArray(S.prints_vao);
    glBindBuffer(GL_ARRAY_BUFFER, S.prints);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(PrintSeen), NULL);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(PrintSeen),
                          (const void *)(4 * sizeof(float)));
    for (GLuint i = 0; i < 2; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
    glBindVertexArray(0);
}

void glr_snow_shutdown(void) {
    glDeleteVertexArrays(1, &S.vao);
    glDeleteVertexArrays(1, &S.prints_vao);
    glDeleteBuffers(1, &S.prints);
    memset(&S, 0, sizeof S);
}

/* They multiply what is there: a hole is only less light, whatever light it is. */
void glr_snow_draw_prints(GLuint program, const LookScene *look) {
    static PrintSeen seen[SNOW_PRINTS];
    const Snow *snow = look->snow;
    if (!snow_lies(snow) || snow->trodden == 0 || (look->tricks_off & LOOK_SNOW)) {
        return;
    }
    const uint32_t kept = snow->trodden < SNOW_PRINTS ? snow->trodden : SNOW_PRINTS;
    GLsizei count = 0;
    for (uint32_t i = 0; i < kept; i++) {
        const SnowPrint *print = &snow->prints[i];
        const float deep_m = snow_print_deep_m(snow, print);
        const Vec3 at = vec3_sub(print->at, look->origin);
        if (deep_m > 0 && fabsf(at.x) < PRINTS_SEEN_M && fabsf(at.y) < PRINTS_SEEN_M) {
            seen[count++] = (PrintSeen){ at.x, at.y, at.z, print->heading_rad, deep_m, (float)i };
        }
    }
    glBindVertexArray(S.prints_vao);
    glBindBuffer(GL_ARRAY_BUFFER, S.prints);
    glBufferData(GL_ARRAY_BUFFER, count * (GLsizeiptr)sizeof *seen, seen, GL_STREAM_DRAW);
    glUseProgram(program);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ZERO, GL_SRC_COLOR);
    glDepthMask(GL_FALSE);
    glDrawArraysInstanced(GL_TRIANGLES, 0, CORNERS, count);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void glr_snow_draw_fall(GLuint program, const LookScene *look, float share) {
    const float rate = look->snow->rate_mm_h;
    if (rate < SEEN_FROM_MM_H || (look->tricks_off & LOOK_SNOW)) {
        return;
    }
    const float much = share * fminf(powf(rate / THICK_MM_H, MORE_FLAKES_POWER), 1.6f);
    glBindVertexArray(S.vao);
    glUseProgram(program);
    const GLint is_near = glGetUniformLocation(program, "uIsNear");
    glUniform1i(is_near, 0);
    glDrawArraysInstanced(GL_TRIANGLES, 0, CORNERS, (GLsizei)(FLAKES_MOST * much));
    glUniform1i(is_near, 1);
    glDrawArraysInstanced(GL_TRIANGLES, 0, CORNERS, (GLsizei)(NEAR_FLAKES_MOST * much));
}
