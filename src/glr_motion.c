#include "glr_motion.h"

#include <math.h>
#include <string.h>

#include "glr_blow.h"
#include "glr_gl.h"
#include "glr_horse.h"
#include "glr_programs.h"
#include "glr_textures.h"
#include "glr_through.h"

#define SHUTTER_S (1.0f / 48) /* as in a film: open for half of each of its pictures */
#define MOST_SHUTTER 4.0f     /* pictures in a row: more would draw streaks out of tiny movements */
#define LONGEST_STREAK 0.10f  /* by the height of the picture */
/* A camera that was so long or so far away was put somewhere else: that is a cut, no movement. */
#define CUT_S 0.1f
#define CUT_M 10.0f

/* her way: that of people and the horse, in pixels since the picture before, how near they are, and 1 where bits of
 * earth fly before all of it.
 * streaks: of every pixel. fastest: the longest one near each tile of TILE_PX */
typedef enum { SHARP, HER_WAY, STREAKS, FASTEST, TEXTURE_COUNT } MotionTexture;

/* units that nobody reads any more in this picture: as in glr_lens.c */
static const LookUnit UNIT_OF[TEXTURE_COUNT] = { UNIT_GRAIN, UNIT_ROUGH, UNIT_LEAN, UNIT_WIND };
static const char *const SAMPLER_OF[TEXTURE_COUNT] = { "uSharp", "uHerWay", "uStreaks",
                                                       "uFastest" };

typedef struct {
    Mat4 to_screen;
    Vec3 origin, eye;
    float time_s;
} Moment;

static struct {
    GLuint texture[TEXTURE_COUNT], fbo[TEXTURE_COUNT], depth, empty_vao;
    int32_t width, height;
    Moment now, before; /* this picture and the one before */
} M;

static float shutter_share(const LookScene *look);
static void draw_people(const LookScene *look, const GlrPeople *people);
static void draw(ProgramId id, const LookScene *look);
static int32_t tiles(int32_t pixels);

bool glr_motion_init(int32_t width, int32_t height) {
    const struct {
        GLint kept, filter;
        int32_t width, height;
    } KIND[TEXTURE_COUNT] = {
        [SHARP] = { GL_SRGB8_ALPHA8, GL_LINEAR, width, height }, /* read back as light */
        [HER_WAY] = { GL_RGBA16F, GL_NEAREST, width, height },
        [STREAKS] = { GL_RGBA16F, GL_NEAREST, width, height },
        [FASTEST] = { GL_RG16F, GL_NEAREST, tiles(width), tiles(height) },
    };
    M.width = width;
    M.height = height;
    glGenVertexArrays(1, &M.empty_vao);
    glGenRenderbuffers(1, &M.depth);
    glBindRenderbuffer(GL_RENDERBUFFER, M.depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT32F, width, height);
    glGenFramebuffers(TEXTURE_COUNT, M.fbo);
    bool is_whole = true;
    for (int32_t i = 0; i < TEXTURE_COUNT; i++) {
        glr_unit_activate(UNIT_OF[i]);
        M.texture[i] =
            glr_target_texture(KIND[i].kept, KIND[i].width, KIND[i].height, KIND[i].filter);
        glBindFramebuffer(GL_FRAMEBUFFER, M.fbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, M.texture[i],
                               0);
        if (i == HER_WAY) {
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                                      M.depth);
        }
        is_whole &= glr_fbo_is_whole("motion blur");
    }
    return is_whole;
}

void glr_motion_shutdown(void) {
    glDeleteFramebuffers(TEXTURE_COUNT, M.fbo);
    glDeleteTextures(TEXTURE_COUNT, M.texture);
    glDeleteRenderbuffers(1, &M.depth);
    glDeleteVertexArrays(1, &M.empty_vao);
    memset(&M, 0, sizeof M);
}

bool glr_motion_begin(const LookScene *look) {
    M.before = M.now;
    M.now = (Moment){ look->to_screen, look->origin, look->camera.eye, look->time_s };
    return look->has_motion_blur && !(look->tricks_off & LOOK_MOTION) && shutter_share(look) > 0;
}

/* The shutter is open so much of the time since the picture before; 0: nothing is to be blurred. It
 * closes when pictures take too long, and while she is seen through a roof, as the lens does. */
static float shutter_share(const LookScene *look) {
    const float since_s = M.now.time_s - M.before.time_s;
    const bool is_cut = since_s <= 0 || since_s > CUT_S ||
                        vec3_len(vec3_sub(M.now.eye, M.before.eye)) > CUT_M;
    return is_cut ? 0
                  : fminf(SHUTTER_S / since_s, MOST_SHUTTER) * (1 - glr_through_figure()) *
                        quality_second_half(look->quality.of[QUALITY_BLUR]);
}

GlrTarget glr_motion_input(void) {
    return (GlrTarget){ M.fbo[SHARP], 0, 0, (float)M.width, (float)M.height };
}

void glr_motion_draw(const LookScene *look, const GlrPeople *people, GlrTarget target) {
    for (int32_t i = 0; i < TEXTURE_COUNT; i++) {
        glr_unit_activate(UNIT_OF[i]);
        glBindTexture(GL_TEXTURE_2D, M.texture[i]);
    }
    draw_people(look, people);
    glBindVertexArray(M.empty_vao);
    glBindFramebuffer(GL_FRAMEBUFFER, M.fbo[STREAKS]);
    draw(PROGRAM_MOTION_SPEED, look);
    glBindFramebuffer(GL_FRAMEBUFFER, M.fbo[FASTEST]);
    glViewport(0, 0, tiles(M.width), tiles(M.height));
    draw(PROGRAM_MOTION_FASTEST, look);
    glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffer);
    glViewport((GLint)target.x, (GLint)target.y, (GLsizei)target.w, (GLsizei)target.h);
    draw(PROGRAM_MOTION, look);
}

static void draw_people(const LookScene *look, const GlrPeople *people) {
    static const float STILL[4] = { 0, 0, 0, 0 };
    glBindFramebuffer(GL_FRAMEBUFFER, M.fbo[HER_WAY]);
    glViewport(0, 0, M.width, M.height);
    glClearBufferfv(GL_COLOR, 0, STILL);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glr_horse_draw_still(look);
    if (!look->horse.carries_her) { /* on the horse she draws no streak either */
        glUseProgram(glr_program(PROGRAM_HER_SPEED));
        glUniform4fv(glr_program_place(PROGRAM_HER_SPEED, "uScreenBefore"), 4, M.before.to_screen.m);
        glr_people_draw(look, people, PROGRAM_HER_SPEED, PASS_PICTURE);
    }
    glr_blow_draw(glr_program(PROGRAM_BLOW_STILL), look);
    glDisable(GL_DEPTH_TEST);
}

static void draw(ProgramId id, const LookScene *look) {
    const Vec3 moved = vec3_sub(M.now.origin, M.before.origin);
    glr_program_use(id, PASS_PICTURE);
    glUniform4f(glr_program_place(id, "uShutter"), shutter_share(look), 1 / SHUTTER_S,
                LONGEST_STREAK * (float)M.height, 0);
    glUniform4fv(glr_program_place(id, "uScreenBefore"), 4, M.before.to_screen.m);
    glUniform3f(glr_program_place(id, "uMovedOrigin"), moved.x, moved.y, moved.z);
    for (int32_t i = 0; i < TEXTURE_COUNT; i++) {
        glUniform1i(glr_program_place(id, SAMPLER_OF[i]), FIRST_UNIT + (GLint)UNIT_OF[i]);
    }
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

static int32_t tiles(int32_t pixels) {
    return (pixels + TILE_PX - 1) / TILE_PX;
}
