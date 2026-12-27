#include "glr_land.h"

#include "glr_gl.h"

#define RING_SQUARES 64 /* as in land.glsl */
#define RINGS 7
#define RING_CELL_M 0.5f /* of the innermost ring */

static struct {
    GLuint vao, corners;
} L;

static void draw_rings(const LookScene *look, ProgramId program, LookPass pass);
static bool has_cracks(const LookScene *look);

void glr_land_init(void) {
    glGenVertexArrays(1, &L.vao);
    glBindVertexArray(L.vao);
    L.corners = glr_corners_make(RING_SQUARES * RING_SQUARES);
}

void glr_land_warm_up(void) {
    glBindVertexArray(L.vao);
    glViewport(0, 0, 0, 0);
    for (ProgramId id = PROGRAM_WILD_LAND; id <= PROGRAM_LAND_IN_SNOW; id++) {
        glr_program_use(id, PASS_PICTURE);
        glDrawElements(GL_TRIANGLES, CORNER_INDICES, GL_UNSIGNED_SHORT, NULL);
    }
}

void glr_land_shutdown(void) {
    glDeleteBuffers(1, &L.corners);
    glDeleteVertexArrays(1, &L.vao);
}

void glr_land_draw(const LookScene *look, LookPass pass) {
    glBindVertexArray(L.vao);
    /* where people keep the ground it is paved */
    if (pass != PASS_PICTURE || (look->dressed_by && !look->set.is_in_the_wild)) {
        draw_rings(look, pass == PASS_PICTURE ? PROGRAM_LAND : PROGRAM_LAND_SHADOW, pass);
        return;
    }
    draw_rings(look, PROGRAM_OPEN_WATER, pass);
    if (snow_lies(look->snow) && !(look->tricks_off & LOOK_SNOW)) {
        /* ponytail: its wet spots and cracks are not seen in a thaw; a program more if they are
         * missed */
        draw_rings(look, PROGRAM_LAND_IN_SNOW, pass);
        return;
    }
    /* PERF: every square by the shortest program that can */
    static const ProgramId DRY[] = { PROGRAM_PLAIN_LAND, PROGRAM_BANK_LAND, PROGRAM_WILD_LAND };
    static const ProgramId IN_RAIN[] = { PROGRAM_PLAIN_LAND_IN_RAIN, PROGRAM_BANK_LAND_IN_RAIN,
                                         PROGRAM_LAND_IN_RAIN };
    for (size_t i = 0; i < sizeof DRY / sizeof DRY[0]; i++) {
        draw_rings(look, look->is_wet ? IN_RAIN[i] : DRY[i], pass);
    }
    if (has_cracks(look)) {
        draw_rings(look, PROGRAM_CRACKED_LAND, pass);
    }
}

static void draw_rings(const LookScene *look, ProgramId program, LookPass pass) {
    glr_program_use(program, pass);
    const GLint ring_at = glr_program_place(program, "uRing");
    const Vec3 middle = pass == PASS_PICTURE ? look->camera.eye : look->her;
    for (int32_t ring = 0; ring < RINGS; ring++) {
        const float square_m = RING_CELL_M * (float)(1 << ring), snap_m = 2 * square_m;
        const Vec2 at = { roundf(middle.x / snap_m) * snap_m, roundf(middle.y / snap_m) * snap_m };
        glUniform4f(ring_at, at.x - look->origin.x, at.y - look->origin.y, square_m, ring > 0);
        glDrawElements(GL_TRIANGLES, RING_SQUARES * RING_SQUARES * CORNER_INDICES,
                       GL_UNSIGNED_SHORT, NULL);
        if (pass == PASS_SHADOW_NEAR || (pass == PASS_SHADOW_FAR && ring == 2)) {
            break;
        }
    }
}

static bool has_cracks(const LookScene *look) {
    bool has = false;
    for (int32_t i = 0; i < CRACKS_MAX; i++) {
        has |= look->cracks[i].z > 0;
    }
    return has;
}
