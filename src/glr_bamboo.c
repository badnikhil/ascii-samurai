#include "glr_bamboo.h"

#include <stddef.h>
#include <string.h>

#include "glr_gl.h"

#define STEM_JOINTS 14 /* as in bamboo.glsl */
#define TWIGS 40       /* and as many leaves as fit on them, as in bamboo.glsl */
#define LEAVES (TWIGS * 2 * 7)
#define TWIG_PARTS 2
#define LITTER 120
#define BAMBOO_ALL_LEAVES_M 20.0f  /* seen from farther a culm has fewer and larger ones */
#define BAMBOO_SHADOW_LEAVES 0.35f /* the share that throws a shadow */

typedef enum {               /* as uPart in bamboo.glsl */
               BAMBOO_STEMS, /* closed dark bodies with their signs */
               BAMBOO_LEAVES,
               BAMBOO_TWIGS, /* each out of a joint of its culm, with two fans of leaves */
               BAMBOO_LITTER, /* fallen leaves and sheaths; blended, after the land */
               BAMBOO_FACES   /* where it was cut */
} BambooLayer;

/* those that a pass draws */
static const BambooGroup GROUP[] = { BAMBOO_IN_SIGHT, BAMBOO_SHADES_NEAR, BAMBOO_SHADES_FAR };

/* how many a culm has, as a share, and how much larger each is */
typedef struct {
    float share, larger;
} BambooLeafage;

static struct {
    GLuint vao, instances;
    GLuint piece_vao, pieces; /* what blades made of them */
    GLuint corners;           /* of squares: leaves, twigs, faces */
} B;

static void draw_culms(const LookScene *look, LookPass pass, float share_of_leaves,
                       LookCulms culms);
static void draw_pieces(const LookBamboo *look, LookPass pass, BambooLeafage leafage);
static void draw_part(ProgramId id, BambooLayer part, int32_t count, BambooLeafage leafage);
static void draw_squares(int32_t squares, int32_t count);
static BambooLeafage leafage_of(const LookScene *look, LookPass pass, float share_of_leaves);

void glr_bamboo_init(void) {
    glGenVertexArrays(1, &B.vao);
    glGenBuffers(1, &B.instances);
    glGenVertexArrays(1, &B.piece_vao);
    glGenBuffers(1, &B.pieces);
    glBindVertexArray(B.vao);
    B.corners = glr_corners_make(LEAVES + 1);
    glBindVertexArray(B.piece_vao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, B.corners);
}

void glr_bamboo_shutdown(void) {
    glDeleteVertexArrays(1, &B.vao);
    glDeleteBuffers(1, &B.instances);
    glDeleteVertexArrays(1, &B.piece_vao);
    glDeleteBuffers(1, &B.pieces);
    glDeleteBuffers(1, &B.corners);
    memset(&B, 0, sizeof B);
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
    glBindBuffer(GL_ARRAY_BUFFER, B.pieces);
    glBufferData(GL_ARRAY_BUFFER, look->piece_count * (GLsizeiptr)sizeof(LookCutCulm), look->pieces,
                 GL_STREAM_DRAW);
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

static void point_at_pieces(int32_t first) {
    const GLsizei piece = sizeof(LookCutCulm);
    const size_t from = (size_t)first * sizeof(LookCutCulm);
#define FIELD(member) (const void *)(from + offsetof(LookCutCulm, member))
    glBindVertexArray(B.piece_vao);
    glBindBuffer(GL_ARRAY_BUFFER, B.pieces);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, piece, FIELD(foot));
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, piece, FIELD(lean));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, piece, FIELD(radius_m));
    glVertexAttribIPointer(3, 1, GL_UNSIGNED_INT, piece, FIELD(seed));
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, piece, FIELD(has_leaves));
    for (GLuint n = 0; n < BAMBOO_PART_NODES; n++) {
        glVertexAttribPointer(5 + n, 4, GL_FLOAT, GL_FALSE, piece, FIELD(node[n]));
    }
    glVertexAttribPointer(5 + BAMBOO_PART_NODES, 3, GL_FLOAT, GL_FALSE, piece, FIELD(low_mps));
    glVertexAttribPointer(6 + BAMBOO_PART_NODES, 3, GL_FLOAT, GL_FALSE, piece, FIELD(high_mps));
#undef FIELD
    for (GLuint i = 0; i < 7 + BAMBOO_PART_NODES; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
}

void glr_bamboo_draw(const LookScene *look, LookPass pass, float share_of_leaves) {
    const LookCulms culms = look->bamboo.group[GROUP[pass]];
    draw_culms(look, pass, share_of_leaves, culms);
    draw_pieces(&look->bamboo, pass, leafage_of(look, pass, share_of_leaves));
}

void glr_bamboo_draw_half(const LookScene *look, LookPass pass, float share_of_leaves,
                          int32_t half) {
    const LookCulms all = look->bamboo.group[GROUP[pass]];
    const int32_t first = all.count / 2;
    const LookCulms culms = half == 0 ? (LookCulms){ all.first, first }
                                      : (LookCulms){ all.first + first, all.count - first };
    draw_culms(look, pass, share_of_leaves, culms);
    if (half == 1) {
        draw_pieces(&look->bamboo, pass, leafage_of(look, pass, share_of_leaves));
    }
}

static void draw_culms(const LookScene *look, LookPass pass, float share_of_leaves,
                       LookCulms culms) {
    const BambooLeafage leafage = leafage_of(look, pass, share_of_leaves);
    glr_program_use(PROGRAM_BAMBOO, pass);
    point_at(culms.first);
    draw_part(PROGRAM_BAMBOO, BAMBOO_STEMS, culms.count, leafage);
    draw_part(PROGRAM_BAMBOO, BAMBOO_LEAVES, culms.count, leafage);
    if (pass == PASS_PICTURE) { /* too thin to throw a shadow */
        draw_part(PROGRAM_BAMBOO, BAMBOO_TWIGS, culms.count, leafage);
    }
}

/* the stumps have no leaves */
static void draw_pieces(const LookBamboo *look, LookPass pass, BambooLeafage leafage) {
    const int32_t parts = look->piece_count - look->stump_count;
    if (look->piece_count == 0) {
        return;
    }
    glr_program_use(PROGRAM_BAMBOO_CUT, pass);
    point_at_pieces(0);
    draw_part(PROGRAM_BAMBOO_CUT, BAMBOO_STEMS, look->piece_count, leafage);
    if (pass == PASS_PICTURE) {
        draw_part(PROGRAM_BAMBOO_CUT, BAMBOO_FACES, look->piece_count, leafage);
    }
    point_at_pieces(look->stump_count);
    draw_part(PROGRAM_BAMBOO_CUT, BAMBOO_LEAVES, parts, leafage);
    if (pass == PASS_PICTURE) {
        draw_part(PROGRAM_BAMBOO_CUT, BAMBOO_TWIGS, parts, leafage);
    }
}

void glr_bamboo_draw_litter(const LookScene *look, float share_of_leaves) {
    const LookCulms culms = look->bamboo.group[BAMBOO_IN_SIGHT];
    const BambooLeafage leafage = leafage_of(look, PASS_PICTURE, share_of_leaves);
    glr_program_use(PROGRAM_BAMBOO, PASS_PICTURE);
    point_at(culms.first);
    draw_part(PROGRAM_BAMBOO, BAMBOO_LITTER, culms.count, leafage);
    if (look->bamboo.stump_count > 0) {
        glr_program_use(PROGRAM_BAMBOO_CUT, PASS_PICTURE);
        point_at_pieces(0);
        draw_part(PROGRAM_BAMBOO_CUT, BAMBOO_LITTER, look->bamboo.stump_count, leafage);
    }
}

/* From far off fewer and larger leaves: as many signs in the picture, and as much roof. */
static BambooLeafage leafage_of(const LookScene *look, LookPass pass, float share_of_leaves) {
    if (pass == PASS_SHADOW_NEAR) { /* seen sharply: each its own shadow */
        return (BambooLeafage){ 1, 1 };
    }
    if (pass != PASS_PICTURE) {
        return (BambooLeafage){ BAMBOO_SHADOW_LEAVES, 1.7f };
    }
    const float far_m = vec3_len(vec3_sub(look->camera.eye, look->about));
    const float share = clampf(BAMBOO_ALL_LEAVES_M / far_m, 0.6f, 1) * share_of_leaves;
    return (BambooLeafage){ share, 1 / sqrtf(share) };
}

/* of `count` culms from where it points at; their program is in use */
static void draw_part(ProgramId id, BambooLayer part, int32_t count, BambooLeafage leafage) {
    if (count == 0) {
        return;
    }
    const GLuint program = glr_program(id);
    const float leaves = (part == BAMBOO_LITTER ? LITTER : LEAVES) * leafage.share;
    glUniform1i(glGetUniformLocation(program, "uPart"), part);
    glUniform2f(glGetUniformLocation(program, "uLeaves"), leaves, leafage.larger);
    switch (part) {
    case BAMBOO_STEMS:
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 2 * STEM_JOINTS, count);
        break;
    case BAMBOO_LEAVES:
    case BAMBOO_LITTER:
        draw_squares((int32_t)leaves + 1, count);
        break;
    case BAMBOO_TWIGS: draw_squares(TWIGS * TWIG_PARTS, count); break;
    case BAMBOO_FACES: draw_squares(2, count); break;
    }
}

static void draw_squares(int32_t squares, int32_t count) {
    glDrawElementsInstanced(GL_TRIANGLES, squares * CORNER_INDICES, GL_UNSIGNED_SHORT, NULL, count);
}
