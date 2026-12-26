#include "glr_life.h"

#include <string.h>

#include "glr_gl.h"
#include "glr_mesh.h"

/* as in koi.glsl */
#define FISH_VERTICES ((16 + 56 * 6 + 2 * 2 * 9 + 5 * 4) * 6)
#define RING_LETTERS 96
#define FLY_LETTERS 1
#define SEEDS 420

static struct {
    GLuint empty_vao, fly_vao, flies;
    bool has_light;
} F;

void glr_life_init(void) {
    glGenVertexArrays(1, &F.empty_vao);
    glGenVertexArrays(1, &F.fly_vao);
    glGenBuffers(1, &F.flies);
    glBindVertexArray(F.fly_vao);
    glBindBuffer(GL_ARRAY_BUFFER, F.flies);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(Vec4), NULL);
    glEnableVertexAttribArray(0);
    glVertexAttribDivisor(0, 1);
}

void glr_life_light_init(void) {
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R16F, LOOK_FLY_LIGHT_COLS, LOOK_FLY_LIGHT_COLS, 0, GL_RED,
                 GL_FLOAT, NULL);
}

void glr_life_upload_light(const LookLife *life) {
    if (life->fly_count > 0) { /* else no shader reads it */
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, LOOK_FLY_LIGHT_COLS, LOOK_FLY_LIGHT_COLS, GL_RED,
                        GL_FLOAT, life->light);
    }
}

void glr_life_draw_koi(uint32_t program, const LookLife *life) {
    if (life->koi_count == 0) {
        return;
    }
    glUseProgram(program);
    glBindVertexArray(F.empty_vao);
    glUniform4fv(glGetUniformLocation(program, "uKoi"), 3 * life->koi_count, &life->koi[0].at.x);
    glUniform1i(glGetUniformLocation(program, "uRings"), life->ring_count);
    if (life->ring_count > 0) {
        glUniform4fv(glGetUniformLocation(program, "uRipple"), life->ring_count, &life->rings[0].x);
    }
    const GLint is_ring = glGetUniformLocation(program, "uIsRing");
    glUniform1i(is_ring, 0);
    glDrawArraysInstanced(GL_TRIANGLES, 0, FISH_VERTICES, life->koi_count);
    glUniform1i(is_ring, 1);
    glDrawArraysInstanced(GL_TRIANGLES, 0, RING_LETTERS * 6, life->ring_count);
}

void glr_life_draw_catch(uint32_t program, const LookLife *life) {
    const LookCatch *taken = &life->taken;
    if (!taken->has_fish && taken->drop_count == 0 && taken->dip.w <= 0) {
        return;
    }
    glUseProgram(program);
    glBindVertexArray(F.empty_vao);
    const GLint what = glGetUniformLocation(program, "uIsRing");
    if (taken->dip.w > 0) {
        glUniform1i(what, 3);
        glUniform4fv(glGetUniformLocation(program, "uDip"), 1, &taken->dip.x);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
    if (taken->has_fish) {
        const GLint nose = glGetUniformLocation(program, "uNose");
        glUniform1i(what, 0);
        glUniform4fv(glGetUniformLocation(program, "uKoi"), 3, &taken->fish.at.x);
        glUniform4f(nose, taken->nose.x, taken->nose.y, taken->nose.z, 1);
        glDrawArrays(GL_TRIANGLES, 0, FISH_VERTICES);
        glUniform4f(nose, 0, 0, 0, 0);
    }
    if (taken->drop_count > 0) {
        glUniform1i(what, 2);
        glUniform4fv(glGetUniformLocation(program, "uDrops"), taken->drop_count,
                     &taken->drops[0].x);
        glDrawArraysInstanced(GL_TRIANGLES, 0, 6, taken->drop_count);
    }
}

void glr_life_draw_fireflies(uint32_t program, const LookLife *life) {
    if (life->fly_count == 0) {
        return;
    }
    glUseProgram(program);
    glBindVertexArray(F.fly_vao);
    glBindBuffer(GL_ARRAY_BUFFER, F.flies);
    glBufferData(GL_ARRAY_BUFFER, life->fly_count * (GLsizeiptr)sizeof(Vec4), life->flies,
                 GL_STREAM_DRAW);
    glDrawArraysInstanced(GL_TRIANGLES, 0, FLY_LETTERS * 6, life->fly_count);
}

void glr_life_shutdown(void) {
    const GLuint vaos[] = { F.empty_vao, F.fly_vao };
    glDeleteVertexArrays(2, vaos);
    glDeleteBuffers(1, &F.flies);
    memset(&F, 0, sizeof F);
}

void glr_life_draw_seeds(const LookScene *look) {
    if ((look->tricks_off & LOOK_SEEDS) || look->rain->rate_mm_h > 0 || snow_lies(look->snow)) {
        return; /* wet ones do not fly */
    }
    glBindVertexArray(F.empty_vao);
    glr_program_use(PROGRAM_SEEDS, PASS_PICTURE);
    glDrawArrays(GL_TRIANGLES, 0, SEEDS * VERTICES_PER_LETTER);
}
