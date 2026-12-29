#include "glr_snow.h"

#include <math.h>
#include <string.h>

#include "hash.h"
#include "physics_constants.h"

#define FLAKES_MOST 16000.0f    /* by eye: round her, in the full picture */
#define NEAR_FLAKES_MOST 260.0f /* and between her and the eye */
#define THICK_MM_H 4.0f
#define MORE_FLAKES_POWER 0.45f /* by eye */
#define SEEN_FROM_MM_H 0.01f
#define PRINTS_SEEN_M 45.0f
#define FROM_ABOVE 0.6f
#define LEVEL_LEAST 0.35f
#define CORNERS 6
#define LUMP_CORNERS 36
#define LUMP_TURNS_RAD_S 3.0f /* TASTE */
#define BREATH_SIGNS 170
#define STEAMS_BELOW_C 9.0f /* breath is seen from about here on, */
#define STEAMS_WITHIN_C 7.0f /* and so many degrees colder fully */
#define SHED_SIGNS 320
#define SHAKES_SEEN_MM_S 0.01f

#define DUMP_SIGNS 900
#define DUMP_WIDE_M 0.55f
#define DUMP_LIVES_S 5.0f /* from a high crown it takes two to the ground */

#define CLOD_PRINTS 24 /* the newest prints have their clods round them */
#define CLOD_SIGNS 26
#define CLODS_FROM_M 0.03f /* shallower snow throws none */

typedef enum { FLAKES, NEAR_FLAKES, BREATH, SHED, DUMP, CLODS, HORSE_BREATH } Part; /* uKind in snowfall.glsl */

typedef struct {
    float x, y, z, heading_rad; /* from the origin */
    float deep_m, own, back_m, front_m;
} PrintSeen;

typedef struct {
    float at[4], half[4], way[2];
} LumpSeen; /* as in snow_lump.glsl */

typedef enum { HOLE_INSIDE, HOLE_LID, HOLE_LIP } HolePart; /* uPart in footprints.glsl */

static void upload_prints(const LookScene *look);
static void set_hers(GLuint program, const LookScene *look, float much);
static void draw_part(GLuint program, Part part, float count);
static void draw_horse_breath(GLuint program, const LookScene *look, float steams);
static void draw_dumps(GLuint program, const LookScene *look);
static void draw_puffs(GLuint program, const LookScene *look);
static void draw_folk_breath(GLuint program, const LookScene *look, float steams);
static void draw_clods(GLuint program, const LookScene *look);

static struct {
    GLuint vao, prints_vao, prints, lumps_vao, lumps;
    GLsizei prints_seen;
} S;

void glr_snow_init(void) {
    glGenVertexArrays(1, &S.vao);
    glGenVertexArrays(1, &S.prints_vao);
    glGenBuffers(1, &S.prints);
    glBindVertexArray(S.prints_vao);
    glBindBuffer(GL_ARRAY_BUFFER, S.prints);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(PrintSeen), NULL);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(PrintSeen),
                          (const void *)(4 * sizeof(float)));
    for (GLuint i = 0; i < 2; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
    glGenVertexArrays(1, &S.lumps_vao);
    glGenBuffers(1, &S.lumps);
    glBindVertexArray(S.lumps_vao);
    glBindBuffer(GL_ARRAY_BUFFER, S.lumps);
    for (GLuint i = 0; i < 3; i++) {
        glVertexAttribPointer(i, i < 2 ? 4 : 2, GL_FLOAT, GL_FALSE, sizeof(LumpSeen),
                              (const void *)(4 * i * sizeof(float)));
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
    glBindVertexArray(0);
}

void glr_snow_shutdown(void) {
    glDeleteVertexArrays(1, &S.lumps_vao);
    glDeleteBuffers(1, &S.lumps);
    glDeleteVertexArrays(1, &S.vao);
    glDeleteVertexArrays(1, &S.prints_vao);
    glDeleteBuffers(1, &S.prints);
    memset(&S, 0, sizeof S);
}

/* Her feet are drawn before the land, and it would cover them where they stand in it. So the
 * inside of each hole is drawn first, behind her foot, and then its lid writes the depth of the
 * surface: the land behind it fails the depth test there. */
void glr_snow_draw_holes(GLuint program, const LookScene *look) {
    upload_prints(look);
    if (S.prints_seen == 0) {
        return;
    }
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "uPart"), HOLE_INSIDE);
    glDrawArraysInstanced(GL_TRIANGLES, 0, CORNERS, S.prints_seen);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glUniform1i(glGetUniformLocation(program, "uPart"), HOLE_LID);
    glDrawArraysInstanced(GL_TRIANGLES, 0, CORNERS, S.prints_seen);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

/* They multiply what is there: a lip is only more or less of whatever light it is. */
void glr_snow_draw_lips(GLuint program, const LookScene *look) {
    if (S.prints_seen == 0 || (look->tricks_off & LOOK_SNOW)) {
        return;
    }
    glBindVertexArray(S.prints_vao);
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "uPart"), HOLE_LIP);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ZERO, GL_SRC_COLOR);
    glDepthMask(GL_FALSE);
    glDrawArraysInstanced(GL_TRIANGLES, 0, CORNERS, S.prints_seen);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

static void upload_prints(const LookScene *look) {
    static PrintSeen seen[SNOW_PRINTS];
    const Snow *snow = look->snow;
    S.prints_seen = 0;
    if (!snow_lies(snow) || snow->trodden == 0 || (look->tricks_off & LOOK_SNOW)) {
        return;
    }
    const uint32_t kept = snow->trodden < SNOW_PRINTS ? snow->trodden : SNOW_PRINTS;
    for (uint32_t i = 0; i < kept; i++) {
        const SnowPrint *print = &snow->prints[i];
        const float deep_m = snow_print_deep_m(snow, print);
        const Vec3 at = vec3_sub(print->at, look->origin);
        if (deep_m > 0 && fabsf(at.x) < PRINTS_SEEN_M && fabsf(at.y) < PRINTS_SEEN_M) {
            seen[S.prints_seen++] =
                (PrintSeen){ at.x,   at.y,     at.z,          print->heading_rad,
                             deep_m, (float)i, print->back_m, print->front_m };
        }
    }
    glBindVertexArray(S.prints_vao);
    glBindBuffer(GL_ARRAY_BUFFER, S.prints);
    glBufferData(GL_ARRAY_BUFFER, S.prints_seen * (GLsizeiptr)sizeof *seen, seen, GL_STREAM_DRAW);
}

void glr_snow_draw_fall(GLuint program, const LookScene *look, float share) {
    const Snow *snow = look->snow;
    if (look->tricks_off & LOOK_SNOW) {
        return;
    }
    const float much = snow->rate_mm_h < SEEN_FROM_MM_H
                           ? 0
                           : share * fminf(powf(snow->rate_mm_h / THICK_MM_H, MORE_FLAKES_POWER), 1.6f);
    const float steams = clampf((STEAMS_BELOW_C - look->air_c) / STEAMS_WITHIN_C, 0, 1);
    glBindVertexArray(S.vao);
    glUseProgram(program);
    const Vec3 about = vec3_sub(look->about, look->origin);
    glUniform3f(glGetUniformLocation(program, "uAbout"), about.x, about.y, about.z);
    /* as in glr_rain.c: a level look goes through more of them, and they are nearer to the lens */
    const float level = clampf(-look->camera.fwd.z / FROM_ABOVE, LEVEL_LEAST, 1);
    draw_part(program, FLAKES, FLAKES_MOST * much * level);
    draw_part(program, NEAR_FLAKES, NEAR_FLAKES_MOST * much * level * level);
    set_hers(program, look, steams);
    draw_part(program, BREATH, look->has_her && steams > 0 ? BREATH_SIGNS : 0);
    set_hers(program, look, fminf(0.6f * snow->shakes_mm_s, 1));
    draw_part(program, SHED, snow->shakes_mm_s > SHAKES_SEEN_MM_S ? SHED_SIGNS : 0);
    draw_dumps(program, look);
    draw_puffs(program, look);
    draw_clods(program, look);
    draw_folk_breath(program, look, steams);
    draw_horse_breath(program, look, steams);
}

static void draw_folk_breath(GLuint program, const LookScene *look, float steams) {
    for (int32_t i = 0; i < look->breath_count && steams > 0; i++) {
        const LookBreath *who = &look->breaths[i];
        glUniform1f(glGetUniformLocation(program, "uPhase"), fmodf(0.37f * (float)i, 1));
        glUniform3f(glGetUniformLocation(program, "uAbout"), who->mouth.x, who->mouth.y,
                    who->mouth.z);
        glUniform3f(glGetUniformLocation(program, "uDump"), who->ahead.x, who->ahead.y,
                    who->ahead.z);
        glUniform4f(glGetUniformLocation(program, "uHers"), who->mps.x, who->mps.y, who->mps.z,
                    steams);
        draw_part(program, HORSE_BREATH, BREATH_SIGNS);
    }
    glUniform1f(glGetUniformLocation(program, "uPhase"), 0);
}

static void draw_horse_breath(GLuint program, const LookScene *look, float steams) {
    const LookHorse *horse = &look->horse;
    if (!horse->is_seen || steams <= 0) {
        return;
    }
    const Vec3 from = horse->nostrils, blows = horse->blows, goes = horse->mps;
    glUniform3f(glGetUniformLocation(program, "uAbout"), from.x, from.y, from.z);
    glUniform3f(glGetUniformLocation(program, "uDump"), blows.x, blows.y, blows.z);
    glUniform4f(glGetUniformLocation(program, "uHers"), goes.x, goes.y, goes.z, steams);
    draw_part(program, HORSE_BREATH, 2 * BREATH_SIGNS);
}

/* what her feet push out before them, and what falls off them on their way out */
static void draw_clods(GLuint program, const LookScene *look) {
    const Snow *snow = look->snow;
    for (uint32_t i = 0; snow_lies(snow) && i < CLOD_PRINTS && i < snow->trodden; i++) {
        const uint32_t number = (snow->trodden - 1 - i) % SNOW_PRINTS;
        const SnowPrint *print = &snow->prints[number];
        const float deep_m = snow_print_deep_m(snow, print);
        if (print->came == 0 || deep_m < CLODS_FROM_M) {
            continue;
        }
        const Vec3 at = vec3_sub(print->at, look->origin);
        const float came_s = (float)(snow->treads - print->came) * SIM_DT_S - look->back_s;
        const float left_s =
            print->left ? (float)(snow->treads - print->left) * SIM_DT_S - look->back_s : -1;
        glUniform4f(glGetUniformLocation(program, "uHers"), at.x, at.y, print->front_m, came_s);
        glUniform3f(glGetUniformLocation(program, "uDump"), print->heading_rad, left_s,
                    (float)number);
        draw_part(program, CLODS, CLOD_SIGNS);
    }
}

/* what has slid off the bamboo a moment ago */
static void draw_dumps(GLuint program, const LookScene *look) {
    const BambooSnow *on = look->bamboo_snow;
    glUniform4f(glGetUniformLocation(program, "uFlies"), 0, 0, 0, DUMP_WIDE_M);
    glUniform1f(glGetUniformLocation(program, "uBursts"), 0);
    for (uint32_t i = 0; i < BAMBOO_DUMPS && i < on->dumped; i++) {
        const BambooDump *dump = &on->dumps[i];
        const float age_s = (float)(on->step - dump->step) * SIM_DT_S - look->back_s;
        const Vec3 at = vec3_sub(dump->at, look->origin);
        if (age_s >= 0 && age_s < DUMP_LIVES_S) {
            glUniform4f(glGetUniformLocation(program, "uHers"), at.x, at.y, at.z, age_s);
            glUniform3f(glGetUniformLocation(program, "uDump"), dump->ground_m - look->origin.z,
                        dump->share, 0);
            draw_part(program, DUMP, DUMP_SIGNS * dump->share);
        }
    }
}

/* and off trees and roofs */
static void draw_puffs(GLuint program, const LookScene *look) {
    const SnowAir *air = look->snow_air;
    for (uint32_t i = 0; i < snow_air_kept(air->puffed, SNOW_PUFFS); i++) {
        const SnowPuff *puff = &air->puffs[i];
        const float age_s = (float)(air->step - puff->step) * SIM_DT_S - look->back_s;
        const Vec3 at = vec3_sub(puff->at, look->origin);
        if (age_s >= 0 && age_s < DUMP_LIVES_S) {
            glUniform4f(glGetUniformLocation(program, "uHers"), at.x, at.y, at.z, age_s);
            glUniform4f(glGetUniformLocation(program, "uFlies"), puff->mps.x, puff->mps.y,
                        puff->mps.z, puff->wide_m);
            glUniform1f(glGetUniformLocation(program, "uBursts"), puff->bursts);
            glUniform3f(glGetUniformLocation(program, "uDump"), puff->ground_m - look->origin.z,
                        puff->share, (float)(1 + i));
            draw_part(program, DUMP, DUMP_SIGNS * puff->share);
        }
    }
}

/* each turns over about its own long side, the way it goes */
void glr_snow_draw_lumps(GLuint program, const LookScene *look) {
    static LumpSeen seen[SNOW_LUMPS];
    const SnowAir *air = look->snow_air;
    GLsizei count = 0;
    for (uint32_t i = 0; i < snow_air_kept(air->broke, SNOW_LUMPS); i++) {
        const SnowLump *lump = &air->lumps[i];
        const float t = (float)(air->step - lump->step) * SIM_DT_S - look->back_s;
        if (t < 0 || lump->is_down) {
            continue;
        }
        const Vec3 at = vec3_sub(lump->at, look->origin), goes = lump->mps;
        const float level_mps = fmaxf(hypotf(goes.x, goes.y), 1e-3f);
        const float turn = atan2f(goes.z, level_mps) - LUMP_TURNS_RAD_S * t *
                                                           (0.4f + unit_from_u32(lump->seed));
        seen[count++] =
            (LumpSeen){ { at.x + goes.x * t, at.y + goes.y * t,
                          at.z + goes.z * t - 0.5f * GRAVITY_MPS2 * t * t, turn },
                        { lump->half_m.x, lump->half_m.y, lump->half_m.z,
                          unit_from_u32(lump->seed) },
                        { goes.x / level_mps, goes.y / level_mps } };
    }
    if (count == 0 || (look->tricks_off & LOOK_SNOW)) {
        return;
    }
    glBindVertexArray(S.lumps_vao);
    glBindBuffer(GL_ARRAY_BUFFER, S.lumps);
    glBufferData(GL_ARRAY_BUFFER, count * (GLsizeiptr)sizeof *seen, seen, GL_STREAM_DRAW);
    glUseProgram(program);
    glDrawArraysInstanced(GL_TRIANGLES, 0, LUMP_CORNERS, count);
}

static void set_hers(GLuint program, const LookScene *look, float much) {
    glUniform4f(glGetUniformLocation(program, "uHers"), look->her_mps.x, look->her_mps.y,
                look->her_mps.z, much);
}

static void draw_part(GLuint program, Part part, float count) {
    if (count >= 1) {
        glUniform1i(glGetUniformLocation(program, "uKind"), part);
        glDrawArraysInstanced(GL_TRIANGLES, 0, CORNERS, (GLsizei)count);
    }
}
