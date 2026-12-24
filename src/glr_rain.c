#include "glr_rain.h"

#include <stddef.h>
#include <string.h>

#include "clock.h"
#include "glr_gl.h"

#define DROP_FIELDS 7
#define DROP_LETTERS 2   /* as in rain.glsl */
#define SPLASH_LETTERS 8 /* as in rain.glsl */
#define SPLASH_LIVES_STEPS SIM_HZ

static struct {
    GLuint drop_vao, splash_vao, fields[DROP_FIELDS], landings;
} R;

void glr_rain_init(void) {
    glGenVertexArrays(1, &R.drop_vao);
    glGenBuffers(DROP_FIELDS, R.fields);
    glBindVertexArray(R.drop_vao);
    for (GLuint i = 0; i < DROP_FIELDS; i++) {
        glBindBuffer(GL_ARRAY_BUFFER, R.fields[i]);
        glVertexAttribPointer(i, 1, GL_FLOAT, GL_FALSE, 0, NULL);
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
    glGenVertexArrays(1, &R.splash_vao);
    glGenBuffers(1, &R.landings);
    glBindVertexArray(R.splash_vao);
    glBindBuffer(GL_ARRAY_BUFFER, R.landings);
    const GLsizei size = sizeof(RainLanding);
#define FIELD(member) (const void *)offsetof(RainLanding, member)
    glVertexAttribPointer(7, 4, GL_FLOAT, GL_FALSE, size, FIELD(at)); /* and the diameter */
    glVertexAttribIPointer(8, 1, GL_UNSIGNED_INT, size, FIELD(step));
    glVertexAttribIPointer(9, 2, GL_UNSIGNED_BYTE, size, FIELD(surface)); /* and has_crown */
#undef FIELD
    for (GLuint i = 7; i < 10; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
}

void glr_rain_draw(uint32_t program, const Rain *rain, float back_s) {
    const uint32_t last = rain->landings[(rain->landed - 1) % RAIN_LANDINGS].step;
    const bool is_still = rain->landed == 0 || rain->step - last > SPLASH_LIVES_STEPS;
    if (rain->count == 0 && is_still) {
        return;
    }
    glUseProgram(program);
    glUniform1f(glGetUniformLocation(program, "uBack"), back_s);
    glUniform1i(glGetUniformLocation(program, "uNow"), (GLint)rain->step);
    glUniform1f(glGetUniformLocation(program, "uStep"), SIM_DT_S);
    const GLint is_splash = glGetUniformLocation(program, "uSplash");
    const int32_t landed = rain->landed < RAIN_LANDINGS ? (int32_t)rain->landed : RAIN_LANDINGS;
    glUniform1i(is_splash, 1);
    glBindVertexArray(R.splash_vao);
    glBindBuffer(GL_ARRAY_BUFFER, R.landings);
    glBufferData(GL_ARRAY_BUFFER, landed * (GLsizeiptr)sizeof(RainLanding), rain->landings,
                 GL_STREAM_DRAW);
    glDrawArraysInstanced(GL_TRIANGLES, 0, SPLASH_LETTERS * 6, landed);
    const float *const fields[DROP_FIELDS] = { rain->x_m,        rain->y_m,       rain->z_m,
                                               rain->east_mps,   rain->north_mps, rain->fall_mps,
                                               rain->diameter_mm };
    glUniform1i(is_splash, 0);
    glBindVertexArray(R.drop_vao);
    for (int32_t i = 0; i < DROP_FIELDS; i++) {
        glBindBuffer(GL_ARRAY_BUFFER, R.fields[i]);
        glBufferData(GL_ARRAY_BUFFER, rain->count * (GLsizeiptr)sizeof(float), fields[i],
                     GL_STREAM_DRAW);
    }
    glDrawArraysInstanced(GL_TRIANGLES, 0, DROP_LETTERS * 6, rain->count);
}

void glr_rain_shutdown(void) {
    const GLuint vaos[] = { R.drop_vao, R.splash_vao };
    glDeleteVertexArrays(2, vaos);
    glDeleteBuffers(DROP_FIELDS, R.fields);
    glDeleteBuffers(1, &R.landings);
    memset(&R, 0, sizeof R);
}
