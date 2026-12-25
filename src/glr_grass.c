#include "glr_grass.h"

#include <string.h>

#include "glr_clippings.h"
#include "glr_gl.h"
#include "glr_programs.h"

#define CORNERS 4 /* of a blade; grass.glsl counts them by this too */
#define INDICES_PER_BLADE 6
#define BLADES_ON_A_TILE 1300.0f /* at full cover */
#define LYING_ON_A_TILE 1.25f    /* so many times as many where they lie */
#define BLADES_MAX 1625          /* the two multiplied; their corners fit 16 bits */
#define ALL_BLADES_M 8.0f        /* a picture higher than this has fewer and broader ones */

static struct {
    GLuint vao, tiles, corners;
} G;

static void corners_init(void);

void glr_grass_init(void) {
    glGenVertexArrays(1, &G.vao);
    glGenBuffers(1, &G.tiles);
    glBindVertexArray(G.vao);
    glBindBuffer(GL_ARRAY_BUFFER, G.tiles);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(LookTile), NULL);
    glEnableVertexAttribArray(0);
    glVertexAttribDivisor(0, 1);
    corners_init();
}

void glr_grass_shutdown(void) {
    glDeleteBuffers(1, &G.tiles);
    glDeleteBuffers(1, &G.corners);
    glDeleteVertexArrays(1, &G.vao);
    memset(&G, 0, sizeof G);
}

void glr_grass_upload(const LookScene *look) {
    glBindBuffer(GL_ARRAY_BUFFER, G.tiles);
    glBufferData(GL_ARRAY_BUFFER, look->tile_count * (GLsizeiptr)sizeof(LookTile), look->tiles,
                 GL_STREAM_DRAW);
}

void glr_grass_draw(const LookScene *look, float share_of_blades, float bigger) {
    const float far_m = vec3_len(vec3_sub(look->camera.eye, look->her));
    const float picture_m = 2 * ORBIT_HALF_VIEW * far_m;
    const float share = fminf(ALL_BLADES_M / picture_m, 1);
    const int32_t blades = (int32_t)(BLADES_ON_A_TILE * share * share_of_blades);
    glr_program_use(PROGRAM_GRASS, PASS_PICTURE);
    glBindVertexArray(G.vao);
    glUniform1f(glr_program_place(PROGRAM_GRASS, "uBigger"), bigger / sqrtf(share));
    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glUniform1i(glr_program_place(PROGRAM_GRASS, "uUpright"), blades);
    const int32_t all = (int32_t)(LYING_ON_A_TILE * (float)blades);
    glDrawElementsInstanced(GL_TRIANGLES, all * INDICES_PER_BLADE, GL_UNSIGNED_SHORT, NULL,
                            look->tile_count);
    glr_program_use(PROGRAM_CLIPPINGS, PASS_PICTURE);
    glr_clippings_draw(&look->clippings);
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
}

/* The two triangles of a blade share two corners: so each of the four is worked out once. */
static void corners_init(void) {
    static const uint16_t ORDER[INDICES_PER_BLADE] = { 0, 1, 2, 0, 2, 3 };
    static uint16_t corners[BLADES_MAX * INDICES_PER_BLADE];
    for (int32_t i = 0; i < BLADES_MAX * INDICES_PER_BLADE; i++) {
        corners[i] = (uint16_t)(i / INDICES_PER_BLADE * CORNERS + ORDER[i % INDICES_PER_BLADE]);
    }
    glGenBuffers(1, &G.corners);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, G.corners);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof corners, corners, GL_STATIC_DRAW);
}
