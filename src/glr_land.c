#include "glr_land.h"

#include "glr_gl.h"

#define RING_SQUARES 64 /* as in land.glsl */
#define RINGS 7
#define RING_CELL_M 0.5f /* of the innermost ring */

static void draw_rings(const LookScene *look, ProgramId program, LookPass pass);
static bool has_cracks(const LookScene *look);

void glr_land_draw(const LookScene *look, LookPass pass, GLuint empty_vao) {
    glBindVertexArray(empty_vao);
    /* where people keep the ground it is paved */
    if (pass != PASS_PICTURE || (look->dressed_by && !look->set.is_in_the_wild)) {
        draw_rings(look, pass == PASS_PICTURE ? PROGRAM_LAND : PROGRAM_LAND_SHADOW, pass);
        return;
    }
    if (look->is_wet) {
        draw_rings(look, PROGRAM_LAND_IN_RAIN, pass);
    } else { /* PERF: every square by the shortest program that can */
        draw_rings(look, PROGRAM_PLAIN_LAND, pass);
        draw_rings(look, PROGRAM_BANK_LAND, pass);
        draw_rings(look, PROGRAM_WILD_LAND, pass);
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
        glDrawArrays(GL_TRIANGLES, 0, RING_SQUARES * RING_SQUARES * 6);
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
