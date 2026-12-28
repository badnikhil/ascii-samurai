#include "glr_sky.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "glr_programs.h"
#include "glr_textures.h"

/* PERF: air and clouds are soft: one texel for so many pixels each way */
#define COARSE 4
#define AIR_W 128 /* half of it round the sun, half round the moon */
#define AIR_H 64
#define MIRROR_W 256 /* the whole sky, for water: way round and height */
#define MIRROR_H 64
#define MIRROR_PARTS 4 /* one of them in each picture: clouds move slowly */
#define CORNERS 6      /* of a letter */
#define METEOR_LETTERS 22
/* the dust of the Milky Way is drawn so many times more, each time turned on along it */
#define MORE_DUST 8
#define DUST_TURN_RAD 0.67f
/* the letters of the clouds, pixels in a picture 1080 high */
#define LETTER_W 10.0f
#define LETTER_H 17.0f

enum {
    STEP_AIR,
    STEP_CLOUDS,
    STEP_WHOLE,
    STEP_STARS,
    STEP_LETTERS,
    STEP_METEOR,
    STEP_PLAIN,
    STEP_MIRROR
};

typedef struct { /* one star on the card */
    float x, y, z, magnitude;
    uint8_t r, g, b, glyph;
} CardStar;

#define AIR_EVERY 4       /* pictures */
#define OTHER_HOUR 0.002f /* rad: the sun needs half a minute for it */

static struct {
    uint32_t pictures;
    Vec3 to_sun; /* when the air was drawn */
    GLenum unit;
    int32_t width, height;
    GLuint air, coarse, fbo[2], mirror_fbo, stars_vao, stars;
    bool has_stars, has_mirror; /* all parts of the mirror were drawn once */
    int32_t mirror_part;        /* the next one */
    bool was_lit;               /* by lightning, in the picture before: all of it is due */
    uint32_t seed;              /* of the stars that the card has */
} Y;

static GLuint target(GLuint fbo, int32_t width, int32_t height);
static bool is_air_due(const LookScene *look);
static void make_clouds(GLint step, GLuint picture_fbo);
static void tell(GLuint program, const LookScene *look);
static void tell_way(GLuint program, const char *name, Vec3 way, float w);
static void draw_stars(GLuint program, const LookSky *sky);
static void upload_stars(const Stars *stars);
static void stars_from(int32_t first);
static int32_t stars_to_draw(const LookSky *sky);
static void draw_letters(GLuint program);

bool glr_sky_init(int32_t unit, int32_t width, int32_t height) {
    Y.unit = GL_TEXTURE0 + (GLenum)unit;
    Y.width = width;
    Y.height = height;
    glActiveTexture(Y.unit);
    glGenFramebuffers(2, Y.fbo);
    Y.air = target(Y.fbo[0], AIR_W, AIR_H);
    bool is_whole = glr_fbo_is_whole("the air of the sky");
    Y.coarse = target(Y.fbo[1], width / COARSE, height / COARSE);
    is_whole &= glr_fbo_is_whole("the clouds");
    glGenFramebuffers(1, &Y.mirror_fbo);
    glr_unit_activate(UNIT_SKY);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R11F_G11F_B10F, MIRROR_W, MIRROR_H, 0, GL_RGB, GL_FLOAT,
                 NULL);
    glBindFramebuffer(GL_FRAMEBUFFER, Y.mirror_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           glr_texture_of(UNIT_SKY), 0);
    is_whole &= glr_fbo_is_whole("the sky in the water");
    glGenVertexArrays(1, &Y.stars_vao);
    glGenBuffers(1, &Y.stars);
    glBindVertexArray(Y.stars_vao);
    glBindBuffer(GL_ARRAY_BUFFER, Y.stars);
    stars_from(0);
    for (GLuint i = 0; i < 2; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
    return is_whole;
}

void glr_sky_shutdown(void) {
    const GLuint textures[] = { Y.air, Y.coarse };
    glDeleteTextures(2, textures);
    glDeleteFramebuffers(2, Y.fbo);
    glDeleteFramebuffers(1, &Y.mirror_fbo);
    glDeleteVertexArrays(1, &Y.stars_vao);
    glDeleteBuffers(1, &Y.stars);
    memset(&Y, 0, sizeof Y);
}

static GLuint target(GLuint fbo, int32_t width, int32_t height) {
    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, NULL);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    return texture;
}

void glr_sky_make(GLuint program, const LookScene *look) {
    glUseProgram(program);
    tell(program, look);
    const GLint step = glGetUniformLocation(program, "uStep");
    glActiveTexture(Y.unit);
    if (is_air_due(look)) {
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, Y.fbo[0]);
        glViewport(0, 0, AIR_W, AIR_H);
        glUniform1i(step, STEP_AIR);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glBindTexture(GL_TEXTURE_2D, Y.air);
    glBindFramebuffer(GL_FRAMEBUFFER, Y.mirror_fbo);
    glViewport(0, 0, MIRROR_W, MIRROR_H);
    glUniform1i(step, STEP_MIRROR);
    const bool is_lit = look->storm.in_cloud > 0;
    if (Y.has_mirror && !look->rings.is_new && !is_lit && !Y.was_lit) { /* it is new when the time has jumped */
        glEnable(GL_SCISSOR_TEST);
        glScissor(Y.mirror_part * MIRROR_W / MIRROR_PARTS, 0, MIRROR_W / MIRROR_PARTS, MIRROR_H);
        Y.mirror_part = (Y.mirror_part + 1) % MIRROR_PARTS;
    }
    Y.has_mirror = true;
    Y.was_lit = is_lit;
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_SCISSOR_TEST);
}

/* what the camera sees of air and clouds, coarse */
static void make_clouds(GLint step, GLuint picture_fbo) {
    glBindTexture(GL_TEXTURE_2D, Y.air);
    glBindFramebuffer(GL_FRAMEBUFFER, Y.fbo[1]);
    glViewport(0, 0, Y.width / COARSE, Y.height / COARSE);
    glUniform1i(step, STEP_CLOUDS);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindTexture(GL_TEXTURE_2D, Y.coarse);
    glBindFramebuffer(GL_FRAMEBUFFER, picture_fbo);
    glViewport(0, 0, Y.width, Y.height);
}

/* PERF: the clear air changes with the hour only */
static bool is_air_due(const LookScene *look) {
    const Vec3 to_sun = look->light.to_sun;
    if (Y.pictures++ % AIR_EVERY != 0 && vec3_len(vec3_sub(to_sun, Y.to_sun)) < OTHER_HOUR) {
        return false;
    }
    Y.to_sun = to_sun;
    return true;
}

void glr_sky_draw(GLuint program, const LookScene *look, GLuint picture_fbo) {
    glUseProgram(program);
    const GLint step = glGetUniformLocation(program, "uStep");
    if (look->tricks_off & LOOK_SKY) {
        glUniform1i(step, STEP_PLAIN);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        return;
    }
    tell(program, look);
    glActiveTexture(Y.unit);
    glDisable(GL_DEPTH_TEST);
    make_clouds(step, picture_fbo);
    glEnable(GL_DEPTH_TEST);
    glUniform1i(step, STEP_WHOLE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glDepthMask(GL_FALSE);
    const LookSky *sky = &look->heaven;
    if (sky->meteor.head > 0 && sky->meteor.head < 1 + METEOR_TAIL) {
        glUniform1i(step, STEP_METEOR);
        glDrawArraysInstanced(GL_TRIANGLES, 0, CORNERS, METEOR_LETTERS);
    }
    if (sky->clouds.share > 0.01f) {
        glUniform1i(step, STEP_LETTERS);
        draw_letters(program);
    }
    glUniform1i(step, STEP_STARS);
    draw_stars(program, sky);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

static void tell(GLuint program, const LookScene *look) {
    const LookSky *sky = &look->heaven;
    const LookClouds *clouds = &sky->clouds;
    tell_way(program, "uMoon", sky->to_moon, sky->moon_seen);
    glUniform3f(glGetUniformLocation(program, "uLevels"), sky->by_sun, sky->by_moon, sky->faintest);
    glUniform4f(glGetUniformLocation(program, "uCloudsAt"),
                fmodf(clouds->sky_m.x + look->origin.x, CLOUD_SKY_ROUND_M),
                fmodf(clouds->sky_m.y + look->origin.y, CLOUD_SKY_ROUND_M), CLOUD_BASE_M,
                CLOUD_SKY_ROUND_M);
    glUniform4f(glGetUniformLocation(program, "uDeck"), sky->closed, sky->deck_m.x, sky->deck_m.y,
                sky->lit_below);
    glUniform2f(glGetUniformLocation(program, "uCloudsGo"), clouds->mps.x, clouds->mps.y);
    const SkyTurn *turn = &sky->turn;
    glUniform3f(glGetUniformLocation(program, "uEast"), turn->east[0], turn->east[1],
                turn->east[2]);
    glUniform3f(glGetUniformLocation(program, "uNorth"), turn->north[0], turn->north[1],
                turn->north[2]);
    glUniform3f(glGetUniformLocation(program, "uUpward"), turn->up[0], turn->up[1], turn->up[2]);
    tell_way(program, "uMeteorFrom", sky->meteor.from, sky->meteor.head);
    tell_way(program, "uMeteorTo", sky->meteor.to, METEOR_TAIL);
}

static void tell_way(GLuint program, const char *name, Vec3 way, float w) {
    glUniform4f(glGetUniformLocation(program, name), way.x, way.y, way.z, w);
}

static void draw_stars(GLuint program, const LookSky *sky) {
    const int32_t count = stars_to_draw(sky);
    if (count == 0) {
        return;
    }
    if (!Y.has_stars || Y.seed != sky->stars->seed) {
        upload_stars(sky->stars);
    }
    glBindVertexArray(Y.stars_vao);
    const GLint again = glGetUniformLocation(program, "uAgain");
    for (int32_t i = 0; i < 2; i++) {
        glUniform1f(again, (float)i * PI_F);
        glDrawArraysInstanced(GL_TRIANGLES, 0, CORNERS, count);
    }
    if (count < STARS_TOTAL) {
        return;
    }
    glBindBuffer(GL_ARRAY_BUFFER, Y.stars);
    stars_from(STARS_NAKED_EYE);
    for (int32_t i = 1; i <= MORE_DUST; i++) {
        glUniform1f(again, (float)i * DUST_TURN_RAD);
        glDrawArraysInstanced(GL_TRIANGLES, 0, CORNERS, STARS_SPECKS);
    }
    stars_from(0);
}

/* the first star that the next picture takes; the buffer and the vertex array are bound */
static void stars_from(int32_t first) {
    const size_t at = (size_t)first * sizeof(CardStar);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(CardStar), (const void *)at);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_FALSE, sizeof(CardStar),
                          (const void *)(at + offsetof(CardStar, r)));
}

/* The brightest come first, and the dust of the Milky Way last. */
static int32_t stars_to_draw(const LookSky *sky) {
    if (sky->faintest > sky->stars->magnitude[STARS_NAKED_EYE]) {
        return STARS_TOTAL;
    }
    int32_t low = 0, high = STARS_NAKED_EYE;
    while (low < high) {
        const int32_t middle = (low + high) / 2;
        if (sky->stars->magnitude[middle] < sky->faintest) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return low;
}

static void upload_stars(const Stars *stars) {
    CardStar *all = malloc(STARS_TOTAL * sizeof *all);
    if (!all) { /* a night without stars; it is tried again */
        return;
    }
    for (int32_t i = 0; i < STARS_TOTAL; i++) {
        const Cell look = stars->look[i];
        all[i] = (CardStar){ stars->x[i], stars->y[i], stars->z[i], stars->magnitude[i],
                             look.r,      look.g,      look.b,      look.glyph };
    }
    glBindBuffer(GL_ARRAY_BUFFER, Y.stars);
    glBufferData(GL_ARRAY_BUFFER, STARS_TOTAL * (GLsizeiptr)sizeof *all, all, GL_STATIC_DRAW);
    free(all);
    Y.seed = stars->seed;
    Y.has_stars = true;
}

/* They stand on a net of heights and ways round, wide enough for the whole picture. */
static void draw_letters(GLuint program) {
    const float bigger = (float)Y.height / 1080;
    const int32_t cols = (int32_t)((float)Y.width / (LETTER_W * bigger)) + 24;
    const int32_t rows = (int32_t)((float)Y.height / (LETTER_H * bigger)) + 6;
    glUniform4f(glGetUniformLocation(program, "uNet"), LETTER_W * bigger, LETTER_H * bigger,
                (float)cols, (float)rows);
    glDrawArraysInstanced(GL_TRIANGLES, 0, CORNERS, cols * rows);
}

bool glr_sky_is_seen(const OrbitView *camera) {
    return camera->fwd.z + camera->half_view * fabsf(camera->up.z) > -0.02f;
}
