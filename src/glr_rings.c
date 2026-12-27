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

static struct {
    GLuint texture[2], fbo[2];
    int32_t now; /* which of them holds the field */
    int32_t x, y; /* the corner of the box it lies in, texels of the world */
    float owed_s;
    GLuint vao, drops;
    bool is_empty;
} W;

static void clear(void);
static bool is_asleep(const LookScene *look);
static void add_drops(const LookRings *rings);
static void step(const LookScene *look, float carried_s);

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
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, RINGS_TEXELS, RINGS_TEXELS, 0, GL_RGBA, GL_FLOAT,
                     NULL);
        glBindFramebuffer(GL_FRAMEBUFFER, W.fbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, W.texture[i],
                               0);
        is_whole = is_whole && glr_fbo_is_whole("rings");
    }
    glGenVertexArrays(1, &W.vao);
    glGenBuffers(1, &W.drops);
    glBindVertexArray(W.vao);
    glBindBuffer(GL_ARRAY_BUFFER, W.drops);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(Vec4), NULL);
    glEnableVertexAttribArray(0);
    glVertexAttribDivisor(0, 4);
    clear();
    return is_whole;
}

void glr_rings_shutdown(void) {
    glDeleteFramebuffers(2, W.fbo);
    glDeleteTextures(2, W.texture);
    glDeleteBuffers(1, &W.drops);
    glDeleteVertexArrays(1, &W.vao);
}

static void clear(void) {
    static const float FLAT[4] = { 0, 0, 0, 0 };
    for (int32_t i = 0; i < 2; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, W.fbo[i]);
        glClearBufferfv(GL_COLOR, 0, FLAT);
    }
    W.owed_s = 0;
    W.is_empty = true;
}

Vec4 glr_rings_place(const LookScene *look) {
    return (Vec4){ fmodf(look->origin.x, SIDE_M) / SIDE_M, fmodf(look->origin.y, SIDE_M) / SIDE_M,
                   !W.is_empty && !(look->tricks_off & LOOK_RINGS), look->moon_wide };
}

/* dry land all round */
static bool is_asleep(const LookScene *look) {
    const Vec2 her = { look->her.x, look->her.y };
    return (look->tricks_off & LOOK_RINGS) ||
           !(look->set.pond.z > 0 || look->has_puddles ||
             look_land_has_water_within(&look->land, her, REACH_M));
}

void glr_rings_step(const LookScene *look) {
    const LookRings *rings = &look->rings;
    if (rings->is_new || is_asleep(look)) {
        if (!W.is_empty) {
            clear();
        }
    } else {
        W.is_empty = false;
        W.owed_s = fminf(W.owed_s + rings->since_s, STEPS_MOST * STEP_S);
        glDisable(GL_DEPTH_TEST);
        glViewport(0, 0, RINGS_TEXELS, RINGS_TEXELS);
        glr_unit_activate(UNIT_RINGS);
        glBindVertexArray(W.vao);
        float went_s = 0;
        for (; W.owed_s >= STEP_S; W.owed_s -= STEP_S) {
            step(look, 0);
            went_s += STEP_S;
        }
        if (went_s > 0 && look->has_fresh) {
            step(look, went_s);
        }
        add_drops(rings);
        glEnable(GL_DEPTH_TEST);
    }
    glr_unit_activate(UNIT_RINGS);
    glBindTexture(GL_TEXTURE_2D, W.texture[W.now]);
}

static void add_drops(const LookRings *rings) {
    if (rings->count == 0) {
        return;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, W.fbo[W.now]);
    glBindTexture(GL_TEXTURE_2D, 0); /* it is drawn into */
    glBindBuffer(GL_ARRAY_BUFFER, W.drops);
    glBufferData(GL_ARRAY_BUFFER, rings->count * (GLsizeiptr)sizeof(Vec4), rings->drops,
                 GL_STREAM_DRAW);
    glr_program_use(PROGRAM_RINGS_DROP, PASS_PICTURE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, 4 * rings->count);
    glDisable(GL_BLEND);
}

/* carried_s: over 0, no step of the waves: a river carries them along. In one step with the waves the
 * two would feed each other. */
static void step(const LookScene *look, float carried_s) {
    const int32_t x = (int32_t)roundf((look->rings.centre.x - SIDE_M / 2) / TEXEL_M);
    const int32_t y = (int32_t)roundf((look->rings.centre.y - SIDE_M / 2) / TEXEL_M);
    Vec4 rocks[KOI_ROCKS];
    for (int32_t i = 0; i < KOI_ROCKS; i++) {
        const Vec3 rock = look->rings.rocks[i];
        rocks[i] = (Vec4){ rock.x - look->origin.x, rock.y - look->origin.y, rock.z, 0 };
    }
    glr_program_use(PROGRAM_RINGS, PASS_PICTURE);
    glBindTexture(GL_TEXTURE_2D, W.texture[W.now]);
    W.now = 1 - W.now;
    glBindFramebuffer(GL_FRAMEBUFFER, W.fbo[W.now]);
    glUniform2f(glr_program_place(PROGRAM_RINGS, "uCorner"), (float)x, (float)y);
    glUniform2f(glr_program_place(PROGRAM_RINGS, "uCornerWas"), (float)W.x, (float)W.y);
    glUniform2f(glr_program_place(PROGRAM_RINGS, "uCornerAt"), (float)x * TEXEL_M - look->origin.x,
                (float)y * TEXEL_M - look->origin.y);
    glUniform1f(glr_program_place(PROGRAM_RINGS, "uCarried"), carried_s);
    glUniform4fv(glr_program_place(PROGRAM_RINGS, "uRocks"), KOI_ROCKS, &rocks[0].x);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    W.x = x;
    W.y = y;
}
