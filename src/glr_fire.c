#include "glr_fire.h"

#include <string.h>

#include "glr_gl.h"
#include "glr_mesh.h"
#include "glr_programs.h"

#define PARTICLE_BYTES 32 /* place and what is left of its life; speed and what it is */
#define STEPS_MOST 6      /* in one picture: slower than 10 a second they fall behind */
#define WARM_STEPS 240    /* a fire that comes into sight has burnt that long, */
#define WARM_IN_ONE 4     /* PERF: and makes up for it so fast: all in one picture took 25 ms */
#define SPARKS_LAST_STEPS 180
#define EVERY_FIRE (-1)
#define ALL_PARTICLES (FIRE_PARTICLES + GRASS_SMOKE + GRASS_FLAME + GRASS_EMBER)
#define GRASS_SMOKE_STEPS 450 /* the longest life of its smoke */

static struct {
    /* the card reads the one and writes the other, by turns */
    GLuint buffer[2], step_vao[2], draw_vao[2];
    int32_t now;
    int32_t fire_count;  /* in the last picture */
    int32_t next_spark;  /* the next burst begins at this place */
    int32_t spark_steps; /* until the last spark is out */
    int32_t grass_steps; /* until the last smoke of a fire in the grass is gone */
    int32_t behind;      /* steps that new fires still have to make up for */
    int32_t new_from;    /* those are the ones from this on, or EVERY_FIRE */
    bool has_begun;
    Vec3 origin;         /* the places count from there */
} F;

static void set_places(GLuint vao, GLuint buffer, GLuint divisor);
static void set_fires(ProgramId id, const LookFires *fires);
static void set_spots(ProgramId id, const LookGrassFire *fire);
static int32_t set_bursts(const LookFires *fires);
static void note_new_fires(const LookFires *fires);
static void burn(int32_t last_step, int32_t steps, int32_t new_from);
static void step(void);

void glr_fire_init(void) {
    memset(&F, 0, sizeof F);
    glGenBuffers(2, F.buffer);
    glGenVertexArrays(2, F.step_vao);
    glGenVertexArrays(2, F.draw_vao);
    for (int32_t i = 0; i < 2; i++) {
        glBindBuffer(GL_ARRAY_BUFFER, F.buffer[i]);
        glBufferData(GL_ARRAY_BUFFER, ALL_PARTICLES * PARTICLE_BYTES, NULL, GL_DYNAMIC_COPY);
        set_places(F.step_vao[i], F.buffer[i], 0);
        set_places(F.draw_vao[i], F.buffer[i], 1);
    }
}

static void set_places(GLuint vao, GLuint buffer, GLuint divisor) {
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    for (GLuint i = 0; i < 2; i++) {
        glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, PARTICLE_BYTES,
                              (const void *)(size_t)(i * PARTICLE_BYTES / 2));
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, divisor);
    }
}

bool glr_fire_keeps(uint32_t step_program) {
    static const char *const KEPT[] = { "vAt", "vGoes" };
    glTransformFeedbackVaryings(step_program, 2, KEPT, GL_INTERLEAVED_ATTRIBS);
    glLinkProgram(step_program);
    GLint linked;
    glGetProgramiv(step_program, GL_LINK_STATUS, &linked);
    return linked;
}

static bool is_asleep(const LookScene *look) {
    return (look->tricks_off & LOOK_FIRE) || (look->fires.fire_count == 0 && F.spark_steps == 0 &&
                                             F.grass_steps == 0);
}

/* PERF: those of the grass only while it burns */
static int32_t particles_in_use(void) {
    return F.grass_steps > 0 ? ALL_PARTICLES : FIRE_PARTICLES;
}

void glr_fire_step(const LookScene *look) {
    const LookFires *fires = &look->fires;
    glr_program_use(PROGRAM_FIRE_STEP, PASS_PICTURE);
    const int32_t sparks = set_bursts(fires);
    F.spark_steps = sparks > 0 ? SPARKS_LAST_STEPS
                               : (int32_t)fmaxf((float)(F.spark_steps - fires->new_steps), 0);
    F.grass_steps = look->grass_fire.spot_count > 0
                        ? GRASS_SMOKE_STEPS
                        : (int32_t)fmaxf((float)(F.grass_steps - fires->new_steps), 0);
    note_new_fires(fires);
    if (is_asleep(look)) {
        return;
    }
    const Vec3 moved = vec3_sub(F.origin, look->origin);
    F.origin = look->origin;
    set_fires(PROGRAM_FIRE_STEP, fires);
    set_spots(PROGRAM_FIRE_STEP, &look->grass_fire);
    glUniform3f(glr_program_place(PROGRAM_FIRE_STEP, "uMoved"), moved.x, moved.y, moved.z);
    glEnable(GL_RASTERIZER_DISCARD);
    burn(fires->step, (int32_t)clampf((float)fires->new_steps, 0, STEPS_MOST), EVERY_FIRE);
    const bool at_once = F.new_from == EVERY_FIRE || F.behind < WARM_IN_ONE;
    const int32_t made_up = at_once ? F.behind : WARM_IN_ONE;
    burn(fires->step - F.behind + made_up, made_up, F.new_from);
    F.behind -= made_up;
    glDisable(GL_RASTERIZER_DISCARD);
    glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0);
}

/* In the first picture and after a leap in time all of them are new. */
static void note_new_fires(const LookFires *fires) {
    const bool is_leap = !F.has_begun || fires->new_steps < 0;
    if (is_leap || fires->fire_count > F.fire_count) {
        F.behind = WARM_STEPS;
        F.new_from = is_leap ? EVERY_FIRE : F.fire_count;
    }
    F.has_begun = true;
    F.fire_count = fires->fire_count;
}

/* so many steps, the last of them with that number. The sparks of now begin in the first. */
static void burn(int32_t last_step, int32_t steps, int32_t new_from) {
    glUniform1i(glr_program_place(PROGRAM_FIRE_STEP, "uNewFrom"), new_from);
    for (int32_t i = 0; i < steps; i++) {
        glUniform1i(glr_program_place(PROGRAM_FIRE_STEP, "uStep"), last_step - steps + 1 + i);
        step();
        if (i == 0) {
            glUniform3f(glr_program_place(PROGRAM_FIRE_STEP, "uMoved"), 0, 0, 0);
            glUniform1i(glr_program_place(PROGRAM_FIRE_STEP, "uBursts"), 0);
        }
    }
}

static void step(void) {
    glBindVertexArray(F.step_vao[F.now]);
    F.now = 1 - F.now;
    glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, F.buffer[F.now]);
    glBeginTransformFeedback(GL_POINTS);
    glDrawArrays(GL_POINTS, 0, particles_in_use());
    glEndTransformFeedback();
}

static void set_fires(ProgramId id, const LookFires *fires) {
    Vec4 at[FIRES_SHOWN] = { { 0, 0, 0, 0 } }, is[FIRES_SHOWN] = { { 0, 0, 0, 0 } };
    for (int32_t i = 0; i < fires->fire_count; i++) {
        const LookFire *fire = &fires->fire[i];
        at[i] = (Vec4){ fire->at.x, fire->at.y, fire->at.z, fire->wide_m };
        is[i] = (Vec4){ fire->burns, fire->steams, fire->roof_m, fire->bursts };
    }
    glUniform4fv(glr_program_place(id, "uFire"), FIRES_SHOWN, &at[0].x);
    glUniform4fv(glr_program_place(id, "uFireIs"), FIRES_SHOWN, &is[0].x);
}

static void set_spots(ProgramId id, const LookGrassFire *fire) {
    glUniform1i(glr_program_place(id, "uSpots"), fire->spot_count);
    if (fire->spot_count > 0) {
        glUniform4fv(glr_program_place(id, "uSpot"), fire->spot_count, &fire->spot_at[0].x);
        glUniform4fv(glr_program_place(id, "uSpotIs"), GRASS_SPOTS / 2, &fire->spot_is[0].x);
        glUniform1f(glr_program_place(id, "uSpotSteams"), fire->steams);
    }
}

/* returns how many sparks they have */
static int32_t set_bursts(const LookFires *fires) {
    Vec4 at[FIRE_BURSTS], mps[FIRE_BURSTS];
    int32_t sparks = 0;
    for (int32_t i = 0; i < fires->burst_count; i++) {
        const LookBurst *burst = &fires->burst[i];
        if (F.next_spark + burst->count > FIRE_SPARK) {
            F.next_spark = 0;
        }
        at[i] = (Vec4){ burst->at.x, burst->at.y, burst->at.z, (float)F.next_spark };
        mps[i] = (Vec4){ burst->mps.x, burst->mps.y, burst->mps.z,
                         (float)(burst->is_wood ? -burst->count : burst->count) };
        F.next_spark += burst->count;
        sparks += burst->count;
    }
    glUniform1i(glr_program_place(PROGRAM_FIRE_STEP, "uBursts"), fires->burst_count);
    if (sparks > 0) {
        glUniform4fv(glr_program_place(PROGRAM_FIRE_STEP, "uBurstAt"), fires->burst_count,
                     &at[0].x);
        glUniform4fv(glr_program_place(PROGRAM_FIRE_STEP, "uBurstMps"), fires->burst_count,
                     &mps[0].x);
    }
    return sparks;
}

void glr_fire_draw(const LookScene *look) {
    if (is_asleep(look)) {
        return;
    }
    glr_program_use(PROGRAM_FIRE, PASS_PICTURE);
    set_fires(PROGRAM_FIRE, &look->fires);
    set_spots(PROGRAM_FIRE, &look->grass_fire);
    glUniform1f(glr_program_place(PROGRAM_FIRE, "uBack"), look->back_s);
    glBindVertexArray(F.draw_vao[F.now]);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); /* light adds, smoke covers */
    glDrawArraysInstanced(GL_TRIANGLES, 0, VERTICES_PER_LETTER, particles_in_use());
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void glr_fire_shutdown(void) {
    glDeleteBuffers(2, F.buffer);
    glDeleteVertexArrays(2, F.step_vao);
    glDeleteVertexArrays(2, F.draw_vao);
    memset(&F, 0, sizeof F);
}
