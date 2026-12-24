#include "glr_lamps.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define FACES 6
#define LAYERS (LOOK_LIGHTS_FULL * FACES)
#define BLOCK_BINDING 1
#define HER_MIDDLE_M 0.9f
#define HER_REACH_M 1.7f /* round her middle, with the sword held out */
#define MOVED_M 1e-4f    /* rounding, where she walks and the origin with her; the wind moves more */
#define SQRT_2 1.41421356f

typedef struct { /* lamps.glsl: Lamps; fours only, so C lays it out as std140 does */
    Vec4 state[LOOK_LAMPS];
    Vec4 now[LOOK_LIGHTS], rest[LOOK_LIGHTS];
    Vec4 inside[LOOK_LIGHTS_FULL], door[LOOK_LIGHTS_FULL];
    Vec4 across[LOOK_LIGHTS_FULL], up[LOOK_LIGHTS_FULL], ahead[LOOK_LIGHTS_FULL];
    int32_t count[4];
} LampBlock;

typedef struct { /* what the pictures of one light were made of */
    int32_t lamp;
    void (*dressed_by)(LookSet *set);
    Vec3 at_m; /* in the world */
    bool is_drawn, has_her[FACES];
} Drawn;

static struct {
    GLuint fbo, depth, block;
    int32_t unit, texels;
    Drawn drawn[LOOK_LIGHTS_FULL];
} L;

static void draw_light(const LookScene *look, int32_t i, GLuint program, const LampMesh *set,
                       const LampMesh *her);
static bool note_moved(Drawn *drawn, const LookScene *look, const LampLight *light);
static bool face_sees_her(const LampLight *light, int32_t face, Vec3 her);
static void draw_mesh(GLuint program, const LampMesh *mesh);
static Vec4 with_w(Vec3 v, float w);

bool glr_lamps_init(int32_t unit, int32_t texels) {
    memset(&L, 0, sizeof L);
    L.unit = unit;
    L.texels = texels;
    glGenTextures(1, &L.depth);
    glGenFramebuffers(1, &L.fbo);
    glGenBuffers(1, &L.block);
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
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        fprintf(stderr, "look: this card has no framebuffer for the lamps\n");
        return false;
    }
    return true;
}

void glr_lamps_shutdown(void) {
    if (!L.fbo) {
        return;
    }
    glDeleteFramebuffers(1, &L.fbo);
    glDeleteTextures(1, &L.depth);
    glDeleteBuffers(1, &L.block);
    memset(&L, 0, sizeof L);
}

bool glr_lamps_bind_block(GLuint program) {
    glUniform1i(glGetUniformLocation(program, "uLampDepth"), L.unit);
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
    for (int32_t i = 0; i < LOOK_LIGHTS; i++) {
        const LampLight *light = &lamps->lights[i];
        block.now[i] = with_w(light->at, light->now);
        block.rest[i] = with_w(light->rest, light->steady);
        if (light->steady > 0) {
            block.count[0] = i + 1;
        }
        if (i < LOOK_LIGHTS_FULL) {
            block.inside[i] = with_w(light->inside, light->shadow);
            block.door[i] =
                (Vec4){ light->squares.x, light->squares.y, light->door_near_m, 0 };
            block.across[i] = light->to_door[0];
            block.up[i] = light->to_door[1];
            block.ahead[i] = light->to_door[2];
        }
    }
    glBindBuffer(GL_UNIFORM_BUFFER, L.block);
    glBufferData(GL_UNIFORM_BUFFER, sizeof block, &block, GL_STREAM_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, BLOCK_BINDING, L.block);
    glActiveTexture(GL_TEXTURE0 + (GLenum)L.unit);
    glBindTexture(GL_TEXTURE_2D_ARRAY, L.depth);
}

static Vec4 with_w(Vec3 v, float w) {
    return (Vec4){ v.x, v.y, v.z, w };
}

void glr_lamps_draw(const LookScene *look, GLuint program, const LampMesh *set,
                    const LampMesh *her) {
    glUseProgram(program);
    glBindFramebuffer(GL_FRAMEBUFFER, L.fbo);
    glViewport(0, 0, L.texels, L.texels);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2);
    for (int32_t i = 0; i < LOOK_LIGHTS_FULL; i++) {
        const LampLight *light = &look->lamps.lights[i];
        if (light->lamp >= 0 && light->now > 0 && light->shadow > 0) {
            draw_light(look, i, program, set, her);
        }
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
}

static void draw_light(const LookScene *look, int32_t i, GLuint program, const LampMesh *set,
                       const LampMesh *her) {
    const LampLight *light = &look->lamps.lights[i];
    const bool is_door = light->door_near_m > 0;
    Drawn *drawn = &L.drawn[i];
    const bool is_new = note_moved(drawn, look, light);
    const Vec3 her_middle =
        vec3_add(vec3_sub(look->her, look->origin), (Vec3){ 0, 0, HER_MIDDLE_M });
    glUniform1i(glGetUniformLocation(program, "uLight"), i);
    for (int32_t face = 0; face < (is_door ? 1 : FACES); face++) {
        const Vec3 from = is_door ? light->inside : light->at;
        const bool is_near = look->has_her && vec3_len(vec3_sub(her_middle, from)) <
                                                  LAMP_REACH_M + HER_REACH_M;
        const bool sees_her = is_near && (is_door || face_sees_her(light, face, her_middle));
        if (!is_new && !sees_her && !drawn->has_her[face]) {
            continue;
        }
        drawn->has_her[face] = sees_her;
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, L.depth, 0,
                                  i * FACES + face);
        glClear(GL_DEPTH_BUFFER_BIT);
        glUniform1i(glGetUniformLocation(program, "uFace"), is_door ? -1 : face);
        draw_mesh(program, set);
        if (sees_her) {
            draw_mesh(program, her);
        }
    }
}

/* Whether the pictures are out of date; if so they are noted as drawn.
 * ponytail: a lantern that swings has all its six pictures drawn anew each time, with the whole
 * set; when sets grow past some 100 000 triangles, draw only what is within LAMP_REACH_M. */
static bool note_moved(Drawn *drawn, const LookScene *look, const LampLight *light) {
    const Vec3 at_m = vec3_add(light->at, look->origin);
    if (drawn->is_drawn && drawn->lamp == light->lamp && drawn->dressed_by == look->dressed_by &&
        vec3_len(vec3_sub(at_m, drawn->at_m)) < MOVED_M) {
        return false;
    }
    *drawn = (Drawn){ .lamp = light->lamp,
                      .dressed_by = look->dressed_by,
                      .at_m = at_m,
                      .is_drawn = true };
    return true;
}

/* as on_face in lamps.glsl: a quarter of the way round, seen as a pyramid */
static bool face_sees_her(const LampLight *light, int32_t face, Vec3 her) {
    const Vec3 way = vec3_sub(her, light->at);
    const float to = face % 2 == 0 ? 1.0f : -1.0f;
    const Vec3 seen = face < 2   ? (Vec3){ way.y, way.z, way.x * to }
                      : face < 4 ? (Vec3){ way.x, way.z, way.y * to }
                                 : (Vec3){ way.x, way.y, way.z * to };
    const float room = seen.z + HER_REACH_M * SQRT_2;
    return seen.z > -HER_REACH_M && fabsf(seen.x) < room && fabsf(seen.y) < room;
}

static void draw_mesh(GLuint program, const LampMesh *mesh) {
    glUniform3f(glGetUniformLocation(program, "uFrom"), mesh->from.x, mesh->from.y, mesh->from.z);
    glBindVertexArray(mesh->vao);
    glDrawElements(GL_TRIANGLES, mesh->index_count, GL_UNSIGNED_INT, NULL);
}
