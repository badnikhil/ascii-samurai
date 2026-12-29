#include "glr_village.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "look_lamps.h"

#define VERTICES_PER_FACE 6
#define VERTICES_PER_LETTER 6
#define ABOVE_PART 7 /* the places of aAbovePart and aBelowPart in village.glsl */
#define BELOW_PART 8
#define CHARRED 9 /* aCharred */
#define BURNT 10  /* aBurnt */
#define ROUND_FACES 4096
#define SAME_LAMP_M 0.5f /* PERF: a lamp of a fire wanders: so far the same faces do for it */
#define PUFFS 1900 /* letters over each roof, as in smoke.glsl */

typedef struct { /* copies of the faces that a lamp may reach */
    GLuint vao, faces;
    int32_t count;
    uint32_t changes;
    Vec3 at; /* the lamp, in the world */
} Round;

typedef struct {
    GLuint vao, buffer;
    int32_t count;
} PartsOnCard;

static struct {
    Round round[LAMPS_WITH_SHADOW];
    GLuint closed_vao, cut_vao, faces, smoke_vao;
    PartsOnCard houses, things; /* of VillageLook.parts: the houses on fire, and the rest */
    uint32_t houses_made;       /* the houses that the card has */
    GLuint screens; /* the block of screens.glsl */
    uint32_t changes; /* the faces that the card has */
} V;

static void read_from(GLuint vao, GLuint faces, GLsizei stride, int32_t first);
static void use_program(const VillageLook *village, Vec3 origin, LookPass pass);
static void load_parts(PartsOnCard *to, const FacePart *parts, int32_t count);
static void draw_faces(const VillageLook *village, bool has_built);
static void all_is_there(void);
static void draw_built(const VillageLook *village);
static void draw_parts(void);
static void gather_round(Round *round, const VillageLook *village, Vec3 at);
static bool is_near(const VillageLook *village, Vec3 origin);

void glr_village_init(void) {
    memset(&V, 0, sizeof V);
    glGenVertexArrays(1, &V.smoke_vao);
    glGenVertexArrays(1, &V.closed_vao);
    glGenVertexArrays(1, &V.cut_vao);
    glGenBuffers(1, &V.faces);
    glGenVertexArrays(1, &V.houses.vao);
    glGenBuffers(1, &V.houses.buffer);
    glGenVertexArrays(1, &V.things.vao);
    glGenBuffers(1, &V.things.buffer);
    glGenBuffers(1, &V.screens);
    for (int32_t i = 0; i < LAMPS_WITH_SHADOW; i++) {
        glGenVertexArrays(1, &V.round[i].vao);
        glGenBuffers(1, &V.round[i].faces);
    }
}

/* what a vertex array reads from: the faces, so many bytes apart, from number `first` on */
static void read_from(GLuint vao, GLuint faces, GLsizei stride, int32_t first) {
    const size_t start = (size_t)first * (size_t)stride;
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, faces);
    for (GLuint i = 0; i < 4; i++) {
        glVertexAttribPointer(
            i, 3, GL_FLOAT, GL_FALSE, stride,
            (const void *)(start + offsetof(VillageFace, corner) + i * sizeof(Vec3)));
    }
    glVertexAttribIPointer(4, 2, GL_UNSIGNED_SHORT, stride,
                           (const void *)(start + offsetof(VillageFace, cols)));
    glVertexAttribIPointer(5, 4, GL_UNSIGNED_BYTE, stride,
                           (const void *)(start + offsetof(VillageFace, stuff)));
    glVertexAttribIPointer(6, 1, GL_UNSIGNED_INT, stride,
                           (const void *)(start + offsetof(VillageFace, seed)));
    for (GLuint i = 0; i < 7; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
}

void glr_village_shutdown(void) {
    glDeleteBuffers(1, &V.faces);
    glDeleteVertexArrays(1, &V.houses.vao);
    glDeleteBuffers(1, &V.houses.buffer);
    glDeleteVertexArrays(1, &V.things.vao);
    glDeleteBuffers(1, &V.things.buffer);
    glDeleteBuffers(1, &V.screens);
    for (int32_t i = 0; i < LAMPS_WITH_SHADOW; i++) {
        glDeleteVertexArrays(1, &V.round[i].vao);
        glDeleteBuffers(1, &V.round[i].faces);
    }
    glDeleteVertexArrays(1, &V.closed_vao);
    glDeleteVertexArrays(1, &V.cut_vao);
    glDeleteVertexArrays(1, &V.smoke_vao);
    memset(&V, 0, sizeof V);
}

void glr_village_draw(const VillageLook *village, Vec3 origin, LookPass pass) {
    use_program(village, origin, pass);
    const bool has_built = is_near(village, origin);
    if (pass == PASS_PICTURE) { /* PERF: how far off all is first: then only what is in front is
                                   lit, of a burning roof with its many layers too */
        const GLint only_depth = glr_program_place(PROGRAM_VILLAGE, "uOnlyDepth");
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glUniform1i(only_depth, true);
        draw_faces(village, has_built);
        glUniform1i(only_depth, false);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }
    draw_faces(village, has_built);
}

void glr_village_show_slabs(const SnowRoofs *roofs, Vec3 origin) {
    float slabs[ROOF_SLABS][8];
    const GLsizei count = (GLsizei)snow_air_kept(roofs->slid, ROOF_SLABS);
    for (GLsizei i = 0; i < count; i++) {
        const RoofSlab *slab = &roofs->slabs[i];
        const RoofLotPlace *at = &slab->place;
        const float level = at->deep_m / snow_slab_slope_m(slab);
        const float row[8] = { at->eave_m.x - origin.x, at->eave_m.y - origin.y,
                               at->along.x,             at->along.y,
                               slab->side == 0 ? at->half_m : -at->half_m,
                               at->deep_m,              slab->down_m * level,
                               slab->bare };
        memcpy(slabs[i], row, sizeof row);
    }
    glUseProgram(glr_program(PROGRAM_VILLAGE));
    glUniform1i(glr_program_place(PROGRAM_VILLAGE, "uSlabCount"), count);
    if (count > 0) {
        glUniform4fv(glr_program_place(PROGRAM_VILLAGE, "uSlabs"), 2 * count, slabs[0]);
    }
}

static void draw_faces(const VillageLook *village, bool has_built) {
    if (has_built) {
        draw_built(village);
    }
    if (village->part_count > 0) { /* also of trees, where no village is */
        glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE); /* fire eats holes into them */
        draw_parts();
        glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    }
}

static void use_program(const VillageLook *village, Vec3 origin, LookPass pass) {
    const Vec3 from = vec3_sub(village->at, origin);
    const ProgramId id = pass == PASS_PICTURE ? PROGRAM_VILLAGE : PROGRAM_VILLAGE_SHADOW;
    glr_program_use(id, pass);
    glUniform3f(glr_program_place(id, "uFrom"), from.x, from.y, from.z);
}

void glr_village_upload(const VillageLook *village) {
    const size_t of_screens = offsetof(LookScreens, count);
    glBindBuffer(GL_UNIFORM_BUFFER, V.screens);
    glBufferData(GL_UNIFORM_BUFFER, (GLsizeiptr)of_screens, &village->screens, GL_STREAM_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, SCREENS_BINDING, V.screens);
    if (V.changes != village->changes && village->face_count > 0) {
        V.changes = village->changes;
        glBindBuffer(GL_ARRAY_BUFFER, V.faces);
        glBufferData(GL_ARRAY_BUFFER, village->face_count * (GLsizeiptr)sizeof(VillageFace),
                     village->faces, GL_STATIC_DRAW);
        read_from(V.closed_vao, V.faces, sizeof(VillageFace), 0);
        read_from(V.cut_vao, V.faces, sizeof(VillageFace),
                  village->face_count - village->cut_count);
    }
    const int32_t houses = village->house_part_count;
    if (V.houses_made != village->houses_made) {
        V.houses_made = village->houses_made;
        load_parts(&V.houses, village->parts, houses);
    }
    V.houses.count = houses; /* another village has none yet */
    load_parts(&V.things, village->parts + houses, village->part_count - houses);
}

/* of faces that are no parts */
static void all_is_there(void) {
    glVertexAttrib4f(ABOVE_PART, 0, 0, 1, 0);
    glVertexAttrib4f(BELOW_PART, 0, 1, 1, 1);
    glVertexAttrib4f(CHARRED, 0, 0, 0, 1);
    glVertexAttrib4f(BURNT, 0, 0, 0, 0);
}

static void draw_built(const VillageLook *village) {
    const int32_t closed = village->face_count - village->cut_count;
    all_is_there();
    glBindVertexArray(V.closed_vao);
    glDrawArraysInstanced(GL_TRIANGLES, 0, VERTICES_PER_FACE, closed);
    glBindVertexArray(V.cut_vao);
    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glDrawArraysInstanced(GL_TRIANGLES, 0, VERTICES_PER_FACE, village->cut_count);
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
}

static void load_parts(PartsOnCard *to, const FacePart *parts, int32_t count) {
    to->count = count;
    if (count == 0) {
        return;
    }
    glBindBuffer(GL_ARRAY_BUFFER, to->buffer);
    glBufferData(GL_ARRAY_BUFFER, count * (GLsizeiptr)sizeof(FacePart), parts, GL_STREAM_DRAW);
    read_from(to->vao, to->buffer, sizeof(FacePart), 0);
    for (GLuint i = 0; i < 2; i++) {
        glVertexAttribPointer(ABOVE_PART + i, 4, GL_FLOAT, GL_FALSE, sizeof(FacePart),
                              (const void *)(offsetof(FacePart, part) + i * 2 * sizeof(Vec2)));
        glEnableVertexAttribArray(ABOVE_PART + i);
        glVertexAttribDivisor(ABOVE_PART + i, 1);
    }
    glVertexAttribPointer(CHARRED, 2, GL_FLOAT, GL_FALSE, sizeof(FacePart),
                          (const void *)offsetof(FacePart, charred));
    glEnableVertexAttribArray(CHARRED);
    glVertexAttribDivisor(CHARRED, 1);
    glVertexAttribPointer(BURNT, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(FacePart),
                          (const void *)offsetof(FacePart, burnt));
    glEnableVertexAttribArray(BURNT);
    glVertexAttribDivisor(BURNT, 1);
}

static void draw_parts(void) {
    const PartsOnCard *const both[] = { &V.houses, &V.things };
    for (int32_t i = 0; i < 2; i++) {
        glBindVertexArray(both[i]->vao);
        glDrawArraysInstanced(GL_TRIANGLES, 0, VERTICES_PER_FACE, both[i]->count);
    }
}

void glr_village_draw_round(const VillageLook *village, Vec3 origin, int32_t light, Vec3 at,
                            GLint from_at) {
    if (!is_near(village, origin)) {
        return;
    }
    Round *round = &V.round[light];
    const Vec3 in_world = vec3_add(at, origin), from = vec3_sub(village->at, origin);
    if (round->changes != village->changes ||
        vec3_len(vec3_sub(in_world, round->at)) > SAME_LAMP_M) {
        gather_round(round, village, in_world);
    }
    glUniform3f(from_at, from.x, from.y, from.z);
    all_is_there();
    glBindVertexArray(round->vao);
    glDrawArraysInstanced(GL_TRIANGLES, 0, VERTICES_PER_FACE, round->count);
    if (village->screens.count > 0 && village->part_count > 0) {
        draw_parts();
    }
}

static void gather_round(Round *round, const VillageLook *village, Vec3 at) {
    static VillageFace near[ROUND_FACES];
    const Vec3 lamp = vec3_sub(at, village->at);
    round->count = 0;
    round->changes = village->changes;
    round->at = at;
    for (int32_t i = 0; i < village->face_count - village->cut_count; i++) {
        const VillageFace *face = &village->faces[i];
        if (face->stuff != FACE_LANTERN && round->count < ROUND_FACES &&
            vec3_len(vec3_sub(face->corner[0], lamp)) < LAMP_REACH_M + SAME_LAMP_M) {
            near[round->count++] = *face;
        }
    }
    glBindBuffer(GL_ARRAY_BUFFER, round->faces);
    glBufferData(GL_ARRAY_BUFFER, round->count * (GLsizeiptr)sizeof(VillageFace), near,
                 GL_STATIC_DRAW);
    read_from(round->vao, round->faces, sizeof(VillageFace), 0);
}

void glr_village_draw_smoke(const VillageLook *village, Vec3 origin, GLint smoke_at) {
    if (!is_near(village, origin)) {
        return;
    }
    glBindVertexArray(V.smoke_vao);
    for (int32_t i = 0; i < village->smoke_count; i++) {
        const Vec4 smoke = village->smokes[i];
        const Vec3 at =
            vec3_sub(vec3_add(village->at, (Vec3){ smoke.x, smoke.y, smoke.z }), origin);
        glUniform4f(smoke_at, at.x, at.y, at.z, smoke.w);
        glDrawArrays(GL_TRIANGLES, 0, PUFFS * VERTICES_PER_LETTER);
    }
}

static bool is_near(const VillageLook *village, Vec3 origin) {
    return village->face_count > 0 &&
           hypotf(village->at.x - origin.x, village->at.y - origin.y) < GLR_VILLAGE_FAR_M;
}
