#include "glr_fireworks.h"

#include "glr_gl.h"
#include "glr_mesh.h"
#include "glr_programs.h"

#define SMOKE_LETTERS 190
#define RISE_LETTERS 34 /* the shell and its tail on the way up */
#define TRAIL_LEAST 0.4f /* the governor takes the ends of the trails first, */
#define STARS_LEAST 0.6f /* then stars */

#define MUZZLE_LETTERS 150
#define MUZZLE_SMOKES_S 3.4f

enum { DRAWS_STARS, DRAWS_SMOKE, DRAWS_RISE, DRAWS_MUZZLE }; /* fireworks.glsl has the same */

static GLint place(const char *name) {
    return glr_program_place(PROGRAM_FIREWORKS, name);
}

static void set_rgb(const char *name, Rgbf c) {
    glUniform3f(place(name), c.r, c.g, c.b);
}

/* what lights the smoke of the others from within */
static void set_lights(const LookScene *look) {
    Vec4 at[FIREWORKS_KEPT] = { { 0, 0, 0, 0 } }, light[FIREWORKS_KEPT] = { { 0, 0, 0, 0 } };
    const Fireworks *all = look->fireworks;
    int32_t count = 0;
    for (uint32_t i = 0; i < FIREWORKS_KEPT && i < all->count; i++) {
        const Firework *one = &all->all[i];
        const float burst_s = one->age_s - look->back_s - one->flies_s;
        const float shines = firework_shines(one, burst_s);
        if (shines > 0) {
            const Vec3 middle = vec3_sub(firework_middle(one, burst_s), look->origin);
            at[count] = (Vec4){ middle.x, middle.y, middle.z, 0 };
            const Rgbf colour = rgbf_scaled(firework_colour(one, burst_s), shines);
            light[count++] = (Vec4){ colour.r, colour.g, colour.b, 0 };
        }
    }
    glUniform1i(place("uLights"), count);
    glUniform4fv(place("uLightAt"), FIREWORKS_KEPT, &at[0].x);
    glUniform4fv(place("uLight"), FIREWORKS_KEPT, &light[0].x);
}

static void draw_letters(int32_t what, int32_t letters) {
    glUniform1i(place("uDraws"), what);
    glDrawArraysInstanced(GL_TRIANGLES, 0, VERTICES_PER_LETTER, letters);
}

static void set_burst(const LookScene *look, const Firework *one, float burst_s) {
    const FireworkKind *kind = &FIREWORK_KINDS[one->form];
    const Vec3 at = vec3_sub(one->burst_at, look->origin);
    glUniform4f(place("uFrom"), at.x, at.y, at.z, burst_s);
    glUniform4f(place("uThrown"), kind->mps, kind->falls_mps, kind->burns_s, kind->trail_s);
    glUniform4f(place("uHeart"), kind->heart.r, kind->heart.g, kind->heart.b, kind->heart_share);
    glUniform1f(place("uChangesAt"), kind->changes_at);
    glUniform1i(place("uFlat"), kind->is_flat);
    set_rgb("uStar", kind->star);
    set_rgb("uLater", kind->later);
    set_rgb("uEmber", kind->ember);
}

static void draw_one(const LookScene *look, const Firework *one) {
    const FireworkKind *kind = &FIREWORK_KINDS[one->form];
    const float age_s = one->age_s - look->back_s, burst_s = age_s - one->flies_s;
    glUniform2f(place("uAir"), one->wind_mps.x, one->wind_mps.y);
    glUniform1i(place("uSeed"), (GLint)(one->seed & 0xffffff));
    if (age_s > 0 && (age_s < MUZZLE_SMOKES_S || burst_s < 0)) {
        const Vec3 at = vec3_sub(one->from, look->origin);
        glUniform4f(place("uFrom"), at.x, at.y, at.z, age_s);
        glUniform4f(place("uThrown"), one->mps.x, one->mps.y, one->mps.z, FIREWORK_SHELL_FALLS_MPS);
        draw_letters(DRAWS_MUZZLE, age_s < MUZZLE_SMOKES_S ? MUZZLE_LETTERS : 0);
        draw_letters(DRAWS_RISE, burst_s < 0 ? RISE_LETTERS : 0);
    }
    if (burst_s < 0 || burst_s > FIREWORK_SMOKE_S) {
        return;
    }
    set_burst(look, one, burst_s);
    const Quality *quality = &look->quality;
    const float trails = lerpf(TRAIL_LEAST, 1, quality_first_half(quality->of[QUALITY_BLUR]));
    const float shares = lerpf(STARS_LEAST, 1, quality->of[QUALITY_SMALL]);
    const int32_t stars = (int32_t)(shares * (float)kind->stars);
    const int32_t trail = (int32_t)(trails * (float)kind->trail + 0.5f);
    glUniform1i(place("uStars"), stars);
    glUniform1i(place("uTrail"), kind->trail);
    draw_letters(DRAWS_SMOKE, (int32_t)(shares * SMOKE_LETTERS));
    if (burst_s < FIREWORK_LAST_STAR * kind->burns_s + kind->trail_s) {
        draw_letters(DRAWS_STARS, stars * (1 + trail));
    }
}

void glr_fireworks_draw(const LookScene *look, uint32_t empty_vao) {
    const Fireworks *all = look->fireworks;
    if (all->count == 0 || (look->tricks_off & LOOK_FIREWORKS)) {
        return;
    }
    glr_program_use(PROGRAM_FIREWORKS, PASS_PICTURE);
    glBindVertexArray(empty_vao);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    set_lights(look);
    const uint32_t first = all->count > FIREWORKS_KEPT ? all->count - FIREWORKS_KEPT : 0;
    for (uint32_t i = first; i < all->count; i++) { /* the oldest lies behind: it is mostly smoke */
        draw_one(look, &all->all[i % FIREWORKS_KEPT]);
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}
