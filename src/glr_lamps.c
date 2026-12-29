#include "glr_lamps.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "glr_programs.h"
#include "glr_village.h"

#define FACES 6
#define LAYERS (LAMPS_WITH_SHADOW * FACES)
#define BLOCK_BINDING 1
#define HER_MIDDLE_M 0.9f
#define HER_REACH_M 1.7f /* round her middle, with the sword held out */
#define HER_SHADOW_M                                                                \
    5.0f /* farther from a lamp hers is too faint; she has four times the triangles \
          * of the house */
#define HER_FADES_M 1.0f /* and over so much of the way it grows pale */
#define FIRE_TURNS 3     /* when time is short a fire has its shadows made so seldom */
#define FLAPS_TURNS 3    /* of a door that is torn: its paper stirs a little */
#define MOVED_M 4e-3f    /* a lantern that sways: the edge of a shadow is softer than that */
#define LETTER_LAMPS 8   /* attribute of things.glsl */
#define GROUND_M 32      /* a side of the ground whose light is worked out once, round her */
#define GROUND_TEXELS (GROUND_M * 16)
#define SQRT_2 1.41421356f
#define SWINGS_M 0.6f /* no lantern gets farther from its place in a storm */

typedef struct { /* lamps.glsl: Lamps; fours only, so C lays it out as std140 does */
    Vec4 state[LOOK_LAMPS], hook[LOOK_LAMPS];
    Vec4 now[LAMPS_SHINING], rest[LAMPS_SHINING];
    Vec4 inside[LAMPS_WITH_SHADOW], door[LAMPS_WITH_SHADOW];
    Vec4 across[LAMPS_WITH_SHADOW], up[LAMPS_WITH_SHADOW], ahead[LAMPS_WITH_SHADOW];
    float halo[LAMPS_SHINING];
    Vec4 ground;
    int32_t count[4];
} LampBlock;

typedef struct { /* what the pictures of one light were made of */
    int32_t lamp;
    void (*dressed_by)(LookSet *set);
    Vec3 at_m; /* in the world */
    float door_open_m;
    bool is_drawn, has_her[FACES];
    int32_t first[FACES + 1]; /* what of the set each face sees, in the light's own list */
} Drawn;

static struct {
    GLuint fbo, depth, ground_fbo, ground, block, lists[LAMPS_WITH_SHADOW];
    uint32_t *list; /* where one is put together: indices of triangles */
    int32_t list_max;
    int32_t unit, texels;
    Drawn drawn[LAMPS_WITH_SHADOW];
    int32_t pictures; /* so far */
} L;

static bool ground_light_init(void);
static bool is_any_lit(const LookScene *look);
static bool waits_its_turn(const LookScene *look, const LampLight *light, int32_t face);
static void draw_light(const LookScene *look, int32_t i, const LampCasters *casters);
static void draw_part(GLuint program, const LampMesh *mesh);
static void draw_village(const LookScene *look, int32_t i, int32_t face);
static bool note_moved(Drawn *drawn, const LookScene *look, const LampLight *light);
static void list_faces(int32_t i, const LampLight *light, const LampMesh *set);
static Vec3 seen_on(const LampLight *light, int32_t face, Vec3 at, bool at_rest);
static bool sees_triangle(const Vec3 seen[3], float room_m);
static bool face_sees_her(const LampLight *light, int32_t face, Vec3 her);
static void place_mesh(GLuint program, const LampMesh *mesh);
static Vec4 with_w(Vec3 v, float w);

bool glr_lamps_init(int32_t unit, int32_t texels) {
    memset(&L, 0, sizeof L);
    L.unit = unit;
    L.texels = texels;
    glGenTextures(1, &L.depth);
    glGenFramebuffers(1, &L.fbo);
    glGenBuffers(1, &L.block);
    glGenBuffers(LAMPS_WITH_SHADOW, L.lists);
    glActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    glBindTexture(GL_TEXTURE_2D_ARRAY, L.depth);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, texels, texels, LAYERS, 0,
                 GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glBindFramebuffer(GL_FRAMEBUFFER, L.fbo);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, L.depth, 0, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (!glr_fbo_is_whole("lamps")) {
        return false;
    }
    return ground_light_init();
}

static bool ground_light_init(void) {
    glGenTextures(1, &L.ground);
    glGenFramebuffers(1, &L.ground_fbo);
    glActiveTexture(GL_TEXTURE0 + (GLenum)L.unit + 1);
    glBindTexture(GL_TEXTURE_2D, L.ground);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, GROUND_TEXELS, GROUND_TEXELS, 0, GL_RG, GL_FLOAT,
                 NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, L.ground_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, L.ground, 0);
    return glr_fbo_is_whole("light on the ground");
}

void glr_lamps_shutdown(void) {
    if (!L.fbo) {
        return;
    }
    glDeleteFramebuffers(1, &L.fbo);
    glDeleteFramebuffers(1, &L.ground_fbo);
    glDeleteTextures(1, &L.depth);
    glDeleteTextures(1, &L.ground);
    glDeleteBuffers(1, &L.block);
    glDeleteBuffers(LAMPS_WITH_SHADOW, L.lists);
    free(L.list);
    memset(&L, 0, sizeof L);
}

bool glr_lamps_bind_block(GLuint program) {
    glUniform1i(glGetUniformLocation(program, "uLampDepth"), L.unit);
    glUniform1i(glGetUniformLocation(program, "uLampGround"), L.unit + 1);
    const GLuint block = glGetUniformBlockIndex(program, "Lamps");
    if (block == GL_INVALID_INDEX) { /* a program without lamps */
        return true;
    }
    glUniformBlockBinding(program, block, BLOCK_BINDING);
    GLint size = 0;
    glGetActiveUniformBlockiv(program, block, GL_UNIFORM_BLOCK_DATA_SIZE, &size);
    if (size != (GLint)sizeof(LampBlock)) {
        fprintf(stderr, "look: Lamps has %d bytes in lamps.glsl and %d in glr_lamps.c\n", size,
                (int)sizeof(LampBlock));
        return false;
    }
    return true;
}

void glr_lamps_upload(const LookScene *look) {
    const LookLamps *lamps = &look->lamps;
    LampBlock block = { 0 };
    memcpy(block.state, lamps->state, sizeof block.state);
    const Vec3 set_at = vec3_sub(look->set.at, look->origin);
    for (int32_t i = 0; i < look->set.lamp_count; i++) {
        const Vec4 lamp = look->set.lamps[i];
        block.hook[i] = (Vec4){ set_at.x + lamp.x, set_at.y + lamp.y, lamps->state[i].z, 0 };
    }
    for (int32_t i = 0; i < LAMPS_SHINING; i++) {
        const LampLight *light = &lamps->lights[i];
        block.now[i] = with_w(light->at, light->now);
        block.rest[i] = with_w(light->rest, light->steady);
        block.halo[i] = light->halo;
        if (light->steady > 0) {
            block.count[0] = i + 1;
            block.count[1] |= light->is_fire << i;
        }
        if (i < LAMPS_WITH_SHADOW) {
            block.inside[i] = with_w(light->inside, look->tricks_off & LOOK_SHADOW ? 0 : light->shadow);
            block.door[i] =
                (Vec4){ light->squares.x, light->squares.y, light->door_near_m,
                        (float)(light->is_in_room + light->is_hearth + 2 * light->is_in_house) };
            block.across[i] = light->to_door[0];
            block.up[i] = light->to_door[1];
            block.ahead[i] = light->to_door[2];
        }
    }
    /* from a whole metre, as the origin is: so its texels lie still on the land */
    block.ground =
        (Vec4){ floorf(look->her.x - look->origin.x) - GROUND_M / 2,
                floorf(look->her.y - look->origin.y) - GROUND_M / 2, GROUND_M, look->lamps.haze };
    glBindBuffer(GL_UNIFORM_BUFFER, L.block);
    glBufferData(GL_UNIFORM_BUFFER, sizeof block, &block, GL_STREAM_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, BLOCK_BINDING, L.block);
    glActiveTexture(GL_TEXTURE0 + (GLenum)L.unit);
    glBindTexture(GL_TEXTURE_2D_ARRAY, L.depth);
    glActiveTexture(GL_TEXTURE0 + (GLenum)L.unit + 1);
    glBindTexture(GL_TEXTURE_2D, L.ground);
}

static Vec4 with_w(Vec3 v, float w) {
    return (Vec4){ v.x, v.y, v.z, w };
}

void glr_lamps_draw(const LookScene *look, const LampCasters *casters) {
    glBindFramebuffer(GL_FRAMEBUFFER, L.fbo);
    glViewport(0, 0, L.texels, L.texels);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2);
    L.pictures++;
    for (int32_t i = 0; i < LAMPS_WITH_SHADOW; i++) {
        const LampLight *light = &look->lamps.lights[i];
        if (light->lamp >= 0 && light->now > 0 && light->shadow > 0) {
            draw_light(look, i, casters);
        }
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
}

/* PERF: a fire never stands still, and its six lamps were made anew for every picture. In three
 * pictures a flame moves a centimetre. By turns go the sides of each lamp and not whole lamps, or
 * one picture of three would have most of the work. */
static bool waits_its_turn(const LookScene *look, const LampLight *light, int32_t face) {
    const float saves = 1 - look->quality.of[QUALITY_TRACED];
    const int32_t turns = 1 + (int32_t)(saves * (FIRE_TURNS - 1) + 0.5f);
    return light->is_fire && (L.pictures + face) % turns != 0;
}

static bool is_any_lit(const LookScene *look) {
    bool shines = false;
    for (int32_t i = 0; i < LAMPS_SHINING; i++) {
        shines |= look->lamps.lights[i].steady > 0;
    }
    return shines;
}

bool glr_lamps_keep_letters(GLuint program) {
    static const char *const KEPT = "vLamps";
    glTransformFeedbackVaryings(program, 1, &KEPT, GL_INTERLEAVED_ATTRIBS);
    glLinkProgram(program);
    GLint linked;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    return linked;
}

void glr_lamps_light_letters(const LookScene *look, GLuint program, GLuint vao, GLuint out,
                             int32_t count, Vec3 from) {
    glBindVertexArray(vao);
    glDisableVertexAttribArray(LETTER_LAMPS); /* then it is dark: the value of no array */
    glVertexAttrib4f(LETTER_LAMPS, 0, 0, 0, 1);
    if (count == 0 || !is_any_lit(look)) {
        return;
    }
    glUseProgram(program);
    glUniform3f(glGetUniformLocation(program, "uFrom"), from.x, from.y, from.z);
    glBindBuffer(GL_ARRAY_BUFFER, out);
    glBufferData(GL_ARRAY_BUFFER, count * (GLsizeiptr)sizeof(Vec2), NULL, GL_STREAM_COPY);
    glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, out);
    glEnable(GL_RASTERIZER_DISCARD);
    glBeginTransformFeedback(GL_POINTS);
    glDrawArraysInstanced(GL_POINTS, 0, 1, count);
    glEndTransformFeedback();
    glDisable(GL_RASTERIZER_DISCARD);
    glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0);
    glVertexAttribPointer(LETTER_LAMPS, 2, GL_FLOAT, GL_FALSE, 0, NULL);
    glVertexAttribDivisor(LETTER_LAMPS, 1);
    glEnableVertexAttribArray(LETTER_LAMPS);
}

void glr_lamps_draw_ground(const LookScene *look, GLuint program) {
    glBindFramebuffer(GL_FRAMEBUFFER, L.ground_fbo); /* lets go of the shadows: they are read now */
    if (!is_any_lit(look)) {                         /* nobody looks at it then: lamp_on_land */
        return;
    }
    glUseProgram(program);
    glViewport(0, 0, GROUND_TEXELS, GROUND_TEXELS);
    glDisable(GL_DEPTH_TEST);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glEnable(GL_DEPTH_TEST);
}

static void draw_light(const LookScene *look, int32_t i, const LampCasters *casters) {
    const GLuint program = glr_program(PROGRAM_LAMP_SHADOW);
    const LampMesh *set = &casters->set;
    const LampLight *light = &look->lamps.lights[i];
    const bool is_door = light->door_near_m > 0;
    Drawn *drawn = &L.drawn[i];
    const bool is_known = drawn->is_drawn && drawn->lamp == light->lamp;
    if (!drawn->is_drawn || drawn->lamp != light->lamp || drawn->dressed_by != look->dressed_by) {
        list_faces(i, light, set);
    }
    const bool stirs = light->is_in_house &&
                       (look->village.screens.is_moving || L.pictures % FLAPS_TURNS == 0);
    const bool is_new = note_moved(drawn, look, light) || stirs || light->is_fire;
    const float her_shadow_m = HER_SHADOW_M * look_lamp_reach_m(light->steady) / LAMP_REACH_M;
    const Vec3 her_middle =
        vec3_add(vec3_sub(look->her, look->origin), (Vec3){ 0, 0, HER_MIDDLE_M });
    for (int32_t face = 0; face < (is_door ? 1 : FACES); face++) {
        if (is_known && waits_its_turn(look, light, face)) {
            continue;
        }
        const Vec3 from = is_door ? light->inside : light->at;
        const float there =
            clampf((her_shadow_m - vec3_len(vec3_sub(her_middle, from))) / HER_FADES_M, 0, 1);
        const bool sees_her =
            look->has_her && there > 0 && (is_door || face_sees_her(light, face, her_middle));
        if (!is_new && !sees_her && !drawn->has_her[face]) {
            continue;
        }
        drawn->has_her[face] = sees_her;
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, L.depth, 0,
                                  i * FACES + face);
        glClear(GL_DEPTH_BUFFER_BIT);
        if (light->is_fire || light->is_in_house) {
            draw_village(look, i, face);
        }
        glUseProgram(program);
        glUniform1i(glGetUniformLocation(program, "uLight"), i);
        glUniform1i(glGetUniformLocation(program, "uFace"), is_door ? -1 : face);
        glUniform1f(glGetUniformLocation(program, "uThere"), 1);
        place_mesh(program, set);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, L.lists[i]); /* the vertex array keeps this one */
        glDrawElements(GL_TRIANGLES, drawn->first[face + 1] - drawn->first[face], GL_UNSIGNED_INT,
                       (const void *)((size_t)drawn->first[face] * sizeof *L.list));
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, set->indices);
        draw_part(program, &casters->stands);
        if (light->is_in_house && casters->folk.count > 0) {
            draw_part(program, &casters->folk);
        }
        if (sees_her) {
            glUniform1f(glGetUniformLocation(program, "uThere"), there);
            draw_part(program, &casters->her);
        }
    }
}

static void draw_part(GLuint program, const LampMesh *mesh) {
    place_mesh(program, mesh);
    glDrawElements(GL_TRIANGLES, mesh->count, GL_UNSIGNED_INT,
                   (const void *)((size_t)mesh->first * sizeof(uint32_t)));
}

static void draw_village(const LookScene *look, int32_t i, int32_t face) {
    const GLuint program = glr_program(PROGRAM_LAMP_SHADOW_VILLAGE);
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "uLight"), i);
    glUniform1i(glGetUniformLocation(program, "uFace"), face);
    glUniform1f(glGetUniformLocation(program, "uThere"), 1);
    glr_village_draw_round(&look->village, look->origin, i, look->lamps.lights[i].rest,
                           glGetUniformLocation(program, "uFrom"));
}

/* Sorts the triangles of the set by the faces that see them, once for a lamp. */
static void list_faces(int32_t i, const LampLight *light, const LampMesh *set) {
    const SolidMesh *mesh = set->mesh;
    const bool is_door = light->door_near_m > 0;
    Drawn *drawn = &L.drawn[i];
    memset(drawn->first, 0, sizeof drawn->first);
    if (L.list_max < mesh->index_count * FACES) {
        uint32_t *more = realloc(L.list, (size_t)mesh->index_count * FACES * sizeof *more);
        if (!more) {
            return; /* it shines without shadows */
        }
        L.list = more;
        L.list_max = mesh->index_count * FACES;
    }
    int32_t count = 0;
    for (int32_t face = 0; face < FACES; face++) {
        drawn->first[face] = count;
        for (int32_t t = 0; t < mesh->index_count && (face == 0 || !is_door); t += 3) {
            Vec3 seen[3];
            for (int32_t c = 0; c < 3; c++) {
                const Vec3 at = vec3_add(mesh->vertices[mesh->indices[t + c]].pos, set->from);
                seen[c] = seen_on(light, face, at, true);
            }
            if (sees_triangle(seen, is_door ? 0 : SWINGS_M)) {
                memcpy(&L.list[count], &mesh->indices[t], 3 * sizeof *L.list);
                count += 3;
            }
        }
    }
    drawn->first[FACES] = count;
    glBindVertexArray(0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, L.lists[i]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)count * sizeof *L.list), L.list,
                 GL_STATIC_DRAW);
}

/* aside, up, ahead: as on_face and on_door in lamps.glsl */
static Vec3 seen_on(const LampLight *light, int32_t face, Vec3 at, bool at_rest) {
    if (light->door_near_m > 0) {
        const Vec4 *to = light->to_door;
        return (Vec3){ to[0].x * at.x + to[0].y * at.y + to[0].z * at.z + to[0].w,
                       to[1].x * at.x + to[1].y * at.y + to[1].z * at.z + to[1].w,
                       to[2].x * at.x + to[2].y * at.y + to[2].z * at.z + to[2].w };
    }
    const Vec3 way = vec3_sub(at, at_rest ? light->rest : light->at);
    const float to = face % 2 == 0 ? 1.0f : -1.0f;
    return face < 2   ? (Vec3){ way.y, way.z, way.x * to }
           : face < 4 ? (Vec3){ way.x, way.z, way.y * to }
                      : (Vec3){ way.x, way.y, way.z * to };
}

/* no, if all of it lies beyond one side of the pyramid; room_m: so far the lamp may move */
static bool sees_triangle(const Vec3 seen[3], float room_m) {
    const float room = room_m * 2 + 0.01f;
    int32_t beyond[6] = { 0 };
    for (int32_t c = 0; c < 3; c++) {
        const float wide = seen[c].z * 1.03f + room; /* a little more than LAMP_WIDER */
        beyond[0] += seen[c].x > wide;
        beyond[1] += -seen[c].x > wide;
        beyond[2] += seen[c].y > wide;
        beyond[3] += -seen[c].y > wide;
        beyond[4] += seen[c].z < -room;
        beyond[5] += seen[c].z > LAMP_REACH_M + room;
    }
    for (int32_t i = 0; i < 6; i++) {
        if (beyond[i] == 3) {
            return false;
        }
    }
    return true;
}

/* Whether the pictures are out of date; if so they are noted as drawn. */
static bool note_moved(Drawn *drawn, const LookScene *look, const LampLight *light) {
    const Vec3 at_m = vec3_add(light->at, look->origin);
    if (drawn->is_drawn && drawn->lamp == light->lamp && drawn->dressed_by == look->dressed_by &&
        vec3_len(vec3_sub(at_m, drawn->at_m)) < MOVED_M &&
        fabsf(look->lamps.door_open_m - drawn->door_open_m) < MOVED_M) {
        return false;
    }
    drawn->lamp = light->lamp;
    drawn->dressed_by = look->dressed_by;
    drawn->at_m = at_m;
    drawn->door_open_m = look->lamps.door_open_m;
    drawn->is_drawn = true;
    return true;
}

/* a quarter of the way round, seen as a pyramid */
static bool face_sees_her(const LampLight *light, int32_t face, Vec3 her) {
    const Vec3 seen = seen_on(light, face, her, false);
    const float room = seen.z + HER_REACH_M * SQRT_2;
    return seen.z > -HER_REACH_M && fabsf(seen.x) < room && fabsf(seen.y) < room;
}

static void place_mesh(GLuint program, const LampMesh *mesh) {
    glUniform3f(glGetUniformLocation(program, "uFrom"), mesh->from.x, mesh->from.y, mesh->from.z);
    glBindVertexArray(mesh->vao);
}
