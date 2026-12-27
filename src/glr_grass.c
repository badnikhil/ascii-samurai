#include "glr_grass.h"

#include <string.h>

#include "glr_clippings.h"
#include "glr_gl.h"
#include "glr_programs.h"

#define BLADES_ON_A_TILE 1300.0f /* at full cover */
#define LYING_ON_A_TILE 1.25f    /* so many times as many where they lie */
#define BLADES_MAX 1625          /* the two multiplied; their corners fit 16 bits */
#define ALL_BLADES_M 8.0f        /* a picture higher than this has fewer and broader ones */

static struct {
    GLuint vao, tiles, corners;
} G;

static void draw_tiles(int32_t first, int32_t count, int32_t blades);

void glr_grass_init(void) {
    glGenVertexArrays(1, &G.vao);
    glGenBuffers(1, &G.tiles);
    glBindVertexArray(G.vao);
    glBindBuffer(GL_ARRAY_BUFFER, G.tiles);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(LookTile), NULL);
    glEnableVertexAttribArray(0);
    glVertexAttribDivisor(0, 1);
    G.corners = glr_corners_make(BLADES_MAX);
}

/* the first so many blades of each */
static void draw_tiles(int32_t first, int32_t count, int32_t blades) {
    glBindBuffer(GL_ARRAY_BUFFER, G.tiles);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(LookTile),
                          (const void *)((size_t)first * sizeof(LookTile)));
    glDrawElementsInstanced(GL_TRIANGLES, blades * CORNER_INDICES, GL_UNSIGNED_SHORT, NULL, count);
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
    const float far_m = vec3_len(vec3_sub(look->camera.eye, look->about));
    const float picture_m = 2 * look->camera.half_view * far_m;
    const float share = fminf(ALL_BLADES_M / picture_m, 1);
    const int32_t blades = (int32_t)(BLADES_ON_A_TILE * share * share_of_blades);
    glr_program_use(PROGRAM_GRASS, PASS_PICTURE);
    glBindVertexArray(G.vao);
    glUniform1f(glr_program_place(PROGRAM_GRASS, "uBigger"), bigger / sqrtf(share));
    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glUniform1i(glr_program_place(PROGRAM_GRASS, "uUpright"), blades);
    const int32_t all = (int32_t)(LYING_ON_A_TILE * (float)blades);
    draw_tiles(0, look->near_tiles, all);
    const float saved = 1 - look->quality.of[QUALITY_FAR];
    const float kept = (1 - (float)GRASS_FAR_SAVES * saved) * (1 + (float)GRASS_FADES);
    draw_tiles(look->near_tiles, look->tile_count - look->near_tiles,
               kept < 1 ? (int32_t)ceilf(kept * (float)blades) : all);
    glr_program_use(PROGRAM_CLIPPINGS, PASS_PICTURE);
    glr_clippings_draw(&look->clippings);
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
}
