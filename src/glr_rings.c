#include "glr_rings.h"

#include <math.h>
#include <string.h>

#include "glr_programs.h"
#include "glr_textures.h"

#define SIDE_M ((float)RINGS_M)
#define TEXEL_M ((float)RINGS_TEXEL_M)
#define STEP_S (1 / 120.0f)
#define STEPS_MOST 4  /* in one picture: slower than 30 a second the waves are late */
#define REACH_M 5.5f  /* water farther from her than this has no rings */
#define DIES_IN_S 15  /* after the last drop nothing of it is left */

static struct {
    GLuint texture[2], fbo[2];
    int32_t now; /* which of them holds the field */
    float owed_s, quiet_s;
    bool is_empty;
} W;

static void clear(void);
static bool is_asleep(const LookScene *look);
static void step(const LookScene *look, int32_t drops);

bool glr_rings_init(void) {
    memset(&W, 0, sizeof W);
    glGenTextures(2, W.texture);
    glGenFramebuffers(2, W.fbo);
    glr_unit_activate(UNIT_RINGS);
    bool is_whole = true;
    for (int32_t i = 0; i < 2; i++) {
        glBindTexture(GL_TEXTURE_2D, W.texture[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, RINGS_TEXELS, RINGS_TEXELS, 0, GL_RG, GL_FLOAT,
                     NULL);
        glBindFramebuffer(GL_FRAMEBUFFER, W.fbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, W.texture[i],
                               0);
        is_whole = is_whole && glr_fbo_is_whole("rings");
    }
    clear();
    return is_whole;
}

void glr_rings_shutdown(void) {
    glDeleteFramebuffers(2, W.fbo);
    glDeleteTextures(2, W.texture);
}

static void clear(void) {
    static const float FLAT[4] = { 0, 0, 0, 0 };
    for (int32_t i = 0; i < 2; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, W.fbo[i]);
        glClearBufferfv(GL_COLOR, 0, FLAT);
    }
    W.owed_s = 0;
    W.quiet_s = DIES_IN_S;
    W.is_empty = true;
}

Vec4 glr_rings_place(const LookScene *look) {
    return (Vec4){ fmodf(look->origin.x, SIDE_M) / SIDE_M, fmodf(look->origin.y, SIDE_M) / SIDE_M,
                   !W.is_empty && !(look->tricks_off & LOOK_RINGS), look->moon_wide };
}

/* dry land all round, or nothing has moved the water for long */
static bool is_asleep(const LookScene *look) {
    const Vec2 her = { look->her.x, look->her.y };
    return (look->tricks_off & LOOK_RINGS) || W.quiet_s >= DIES_IN_S ||
           !(look->set.pond.z > 0 || look->has_puddles ||
             look_land_has_water_within(&look->land, her, REACH_M));
}

void glr_rings_step(const LookScene *look) {
    const LookRings *rings = &look->rings;
    W.quiet_s = rings->count > 0 ? 0 : W.quiet_s + rings->since_s;
    if (rings->is_new || is_asleep(look)) {
        if (!W.is_empty) {
            clear();
        }
    } else {
        W.is_empty = false;
        W.owed_s = fminf(W.owed_s + rings->since_s, STEPS_MOST * STEP_S);
        glDisable(GL_DEPTH_TEST);
        glViewport(0, 0, RINGS_TEXELS, RINGS_TEXELS);
        glr_program_use(PROGRAM_RINGS, PASS_PICTURE);
        glr_unit_activate(UNIT_RINGS);
        for (int32_t drops = rings->count; W.owed_s >= STEP_S || drops > 0; drops = 0) {
            step(look, drops);
            W.owed_s = fmaxf(W.owed_s - STEP_S, 0);
        }
        glEnable(GL_DEPTH_TEST);
    }
    glr_unit_activate(UNIT_RINGS);
    glBindTexture(GL_TEXTURE_2D, W.texture[W.now]);
}

static void step(const LookScene *look, int32_t drops) {
    const float x = roundf((look->rings.centre.x - SIDE_M / 2) / TEXEL_M);
    const float y = roundf((look->rings.centre.y - SIDE_M / 2) / TEXEL_M);
    glBindTexture(GL_TEXTURE_2D, W.texture[W.now]);
    W.now = 1 - W.now;
    glBindFramebuffer(GL_FRAMEBUFFER, W.fbo[W.now]);
    glUniform2f(glr_program_place(PROGRAM_RINGS, "uCorner"), x, y);
    glUniform2f(glr_program_place(PROGRAM_RINGS, "uCornerAt"), x * TEXEL_M - look->origin.x,
                y * TEXEL_M - look->origin.y);
    glUniform1i(glr_program_place(PROGRAM_RINGS, "uCount"), drops);
    if (drops > 0) {
        glUniform4fv(glr_program_place(PROGRAM_RINGS, "uDrops"), drops, &look->rings.drops[0].x);
    }
    glDrawArrays(GL_TRIANGLES, 0, 3);
}
