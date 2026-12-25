#include "glr_bamboo.h"

#include <stddef.h>

#include "glr_gl.h"

#define STEM_JOINTS 14 /* as in bamboo.glsl */
#define TWIGS 40       /* and as many leaves as fit on them, as in bamboo.glsl */
#define LEAVES (TWIGS * 2 * 7)
#define TWIG_PARTS 2
#define LITTER 120
#define CORNERS 6
#define BAMBOO_ALL_LEAVES_M 20.0f  /* seen from farther a culm has fewer and larger ones */
#define BAMBOO_SHADOW_LEAVES 0.35f /* the share that throws a shadow */

typedef enum {               /* as uPart in bamboo.glsl */
               BAMBOO_STEMS, /* closed dark bodies with their signs */
               BAMBOO_LEAVES,
               BAMBOO_TWIGS, /* each out of a joint of its culm, with two fans of leaves */
               BAMBOO_LITTER /* fallen leaves and sheaths; blended, after the land */
} BambooPart;

/* how many a culm has, as a share, and how much larger each is */
typedef struct {
    float share, larger;
} BambooLeafage;

static struct {
    GLuint vao, instances;
} B;

static void draw_part(GLuint program, BambooPart part, LookCulms culms, BambooLeafage leafage);
static BambooLeafage leafage_of(const LookScene *look, LookPass pass, float share_of_leaves);

void glr_bamboo_init(void) {
    glGenVertexArrays(1, &B.vao);
    glGenBuffers(1, &B.instances);
}

void glr_bamboo_shutdown(void) {
    glDeleteVertexArrays(1, &B.vao);
    glDeleteBuffers(1, &B.instances);
    B.vao = B.instances = 0;
}

void glr_bamboo_fallen(const LookBamboo *look) {
    static const uint8_t NONE = 0;
    const bool grows = look->fallen != NULL;
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, grows ? look->fallen_cols : 1,
                 grows ? look->fallen_rows : 1, 0, GL_RED, GL_UNSIGNED_BYTE,
                 grows ? look->fallen : &NONE);
}

void glr_bamboo_upload(const LookBamboo *look) {
    glBindBuffer(GL_ARRAY_BUFFER, B.instances);
    const LookCulms last = look->group[BAMBOO_GROUPS - 1];
    glBufferData(GL_ARRAY_BUFFER, (last.first + last.count) * (GLsizeiptr)sizeof(LookCulm),
                 look->culms, GL_STREAM_DRAW);
}

static void point_at(int32_t first) {
    const GLsizei culm = sizeof(LookCulm);
    const size_t from = (size_t)first * sizeof(LookCulm);
#define FIELD(member) (const void *)(from + offsetof(LookCulm, member))
    glBindVertexArray(B.vao);
    glBindBuffer(GL_ARRAY_BUFFER, B.instances);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, culm, FIELD(foot));
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, culm, FIELD(lean));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, culm, FIELD(radius_m));
    glVertexAttribIPointer(3, 1, GL_UNSIGNED_INT, culm, FIELD(seed));
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, culm, FIELD(has_leaves));
#undef FIELD
    for (GLuint i = 0; i < 5; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
}

void glr_bamboo_draw(const LookScene *look, LookPass pass, float share_of_leaves) {
    static const BambooGroup GROUP[] = { BAMBOO_IN_SIGHT, BAMBOO_SHADES_NEAR, BAMBOO_SHADES_FAR };
    const LookCulms culms = look->bamboo.group[GROUP[pass]];
    const BambooLeafage leafage = leafage_of(look, pass, share_of_leaves);
    glr_program_use(PROGRAM_BAMBOO, pass);
    draw_part(glr_program(PROGRAM_BAMBOO), BAMBOO_STEMS, culms, leafage);
    draw_part(glr_program(PROGRAM_BAMBOO), BAMBOO_LEAVES, culms, leafage);
    if (pass == PASS_PICTURE) { /* too thin to throw a shadow */
        draw_part(glr_program(PROGRAM_BAMBOO), BAMBOO_TWIGS, culms, leafage);
    }
}

void glr_bamboo_draw_litter(const LookScene *look, float share_of_leaves) {
    const LookCulms culms = look->bamboo.group[BAMBOO_IN_SIGHT];
    const BambooLeafage leafage = leafage_of(look, PASS_PICTURE, share_of_leaves);
    glr_program_use(PROGRAM_BAMBOO, PASS_PICTURE);
    draw_part(glr_program(PROGRAM_BAMBOO), BAMBOO_LITTER, culms, leafage);
}

/* From far off fewer and larger leaves: as many signs in the picture, and as much roof. */
static BambooLeafage leafage_of(const LookScene *look, LookPass pass, float share_of_leaves) {
    if (pass == PASS_SHADOW_NEAR) { /* seen sharply: each its own shadow */
        return (BambooLeafage){ 1, 1 };
    }
    if (pass != PASS_PICTURE) {
        return (BambooLeafage){ BAMBOO_SHADOW_LEAVES, 1.7f };
    }
    const float far_m = vec3_len(vec3_sub(look->camera.eye, look->her));
    const float share = clampf(BAMBOO_ALL_LEAVES_M / far_m, 0.6f, 1) * share_of_leaves;
    return (BambooLeafage){ share, 1 / sqrtf(share) };
}

static void draw_part(GLuint program, BambooPart part, LookCulms culms, BambooLeafage leafage) {
    if (culms.count == 0) {
        return;
    }
    point_at(culms.first);
    const float leaves = (part == BAMBOO_LITTER ? LITTER : LEAVES) * leafage.share;
    glUniform1i(glGetUniformLocation(program, "uPart"), part);
    glUniform2f(glGetUniformLocation(program, "uLeaves"), leaves, leafage.larger);
    switch (part) {
    case BAMBOO_STEMS:
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 2 * STEM_JOINTS, culms.count);
        break;
    case BAMBOO_LEAVES:
    case BAMBOO_LITTER:
        glDrawArraysInstanced(GL_TRIANGLES, 0, ((int32_t)leaves + 1) * CORNERS, culms.count);
        break;
    case BAMBOO_TWIGS:
        glDrawArraysInstanced(GL_TRIANGLES, 0, TWIGS * TWIG_PARTS * CORNERS, culms.count);
        break;
    }
}
