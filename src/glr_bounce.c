#include "glr_bounce.h"

#include <math.h>
#include <string.h>

#include "glr_programs.h"
#include "glr_textures.h"

#define COARSER 5         /* pixels of the picture to one place that is asked for, each way */
#define LAYERS_UNDER 6.0f /* of the grid, below her feet */

static struct {
    GLuint grid[2]; /* as it is, and the one that the next is drawn into */
    GLuint fresh;   /* before it is smoothed */
    GLuint grid_fbo, fresh_fbo, light_fbo;
    int32_t width, height;
    Vec3 corner; /* of grid[0], in cells of the world */
    bool is_grid_due;
} B;

static void fill_grid(const LookScene *look);
static void linear(GLenum kind, GLint wrap);

bool glr_bounce_init(int32_t width, int32_t height) {
    memset(&B, 0, sizeof B);
    B.width = width / COARSER;
    B.height = height / COARSER;
    B.corner.x = -INFINITY; /* nothing of it is known yet */
    glGenTextures(2, B.grid);
    glr_unit_activate(UNIT_LIGHT_GRID);
    for (int32_t i = 0; i < 2; i++) {
        glBindTexture(GL_TEXTURE_3D, B.grid[i]);
        linear(GL_TEXTURE_3D, GL_REPEAT);
        glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA16F, BOUNCE_CELLS, BOUNCE_CELLS, BOUNCE_LAYERS, 0,
                     GL_RGBA, GL_FLOAT, NULL);
    }
    glGenTextures(1, &B.fresh);
    const GLuint flat[2] = { B.fresh, glr_texture_of(UNIT_BOUNCE) };
    GLuint *const fbo[2] = { &B.fresh_fbo, &B.light_fbo };
    glr_unit_activate(UNIT_BOUNCE);
    bool is_whole = true;
    for (int32_t i = 0; i < 2; i++) {
        glBindTexture(GL_TEXTURE_2D, flat[i]);
        linear(GL_TEXTURE_2D, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, B.width, B.height, 0, GL_RGBA, GL_FLOAT, NULL);
        glGenFramebuffers(1, fbo[i]);
        glBindFramebuffer(GL_FRAMEBUFFER, *fbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, flat[i], 0);
        is_whole = is_whole && glr_fbo_is_whole("bounced light");
        static const float DARK[4] = { 0, 0, 0, 0 };
        glClearBufferfv(GL_COLOR, 0, DARK);
    }
    glGenFramebuffers(1, &B.grid_fbo);
    return is_whole;
}

static void linear(GLenum kind, GLint wrap) {
    glTexParameteri(kind, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(kind, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(kind, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(kind, GL_TEXTURE_WRAP_T, wrap);
    glTexParameteri(kind, GL_TEXTURE_WRAP_R, wrap);
}

void glr_bounce_shutdown(void) {
    const GLuint fbos[] = { B.grid_fbo, B.fresh_fbo, B.light_fbo };
    glDeleteFramebuffers(3, fbos);
    glDeleteTextures(2, B.grid);
    glDeleteTextures(1, &B.fresh);
}

void glr_bounce_draw(const LookScene *look) {
    if ((look->tricks_off & LOOK_BOUNCE) && (look->tricks_off & LOOK_SKYLIGHT)) {
        return;
    }
    glr_unit_activate(UNIT_LIGHT_GRID);
    B.is_grid_due = !B.is_grid_due;
    if (B.is_grid_due) { /* PERF: in every other picture */
        fill_grid(look);
    }
    glBindTexture(GL_TEXTURE_3D, B.grid[0]);
    glViewport(0, 0, B.width, B.height);
    glBindFramebuffer(GL_FRAMEBUFFER, B.fresh_fbo);
    glr_program_use(PROGRAM_BOUNCE_GATHER, PASS_PICTURE);
    glUniform3f(glr_program_place(PROGRAM_BOUNCE_GATHER, "uCorner"), B.corner.x, B.corner.y,
                B.corner.z);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glr_unit_activate(UNIT_GLOW);
    glBindTexture(GL_TEXTURE_2D, B.fresh);
    glBindFramebuffer(GL_FRAMEBUFFER, B.light_fbo);
    glr_program_use(PROGRAM_BOUNCE_SMOOTH, PASS_PICTURE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

/* The next grid out of the last one and the picture. */
static void fill_grid(const LookScene *look) {
    const Vec3 last = B.corner;
    B.corner = (Vec3){ floorf(look->her.x / BOUNCE_CELL_M) - BOUNCE_CELLS / 2,
                       floorf(look->her.y / BOUNCE_CELL_M) - BOUNCE_CELLS / 2,
                       floorf(look->her.z / BOUNCE_CELL_M) - LAYERS_UNDER };
    glBindTexture(GL_TEXTURE_3D, B.grid[0]);
    glBindFramebuffer(GL_FRAMEBUFFER, B.grid_fbo);
    glViewport(0, 0, BOUNCE_CELLS, BOUNCE_CELLS);
    glr_program_use(PROGRAM_BOUNCE_GRID, PASS_PICTURE);
    glUniform3f(glr_program_place(PROGRAM_BOUNCE_GRID, "uCorner"), B.corner.x, B.corner.y,
                B.corner.z);
    glUniform3f(glr_program_place(PROGRAM_BOUNCE_GRID, "uLastCorner"), last.x, last.y, last.z);
    const GLint layer_at = glr_program_place(PROGRAM_BOUNCE_GRID, "uLayer");
    for (int32_t layer = 0; layer < BOUNCE_LAYERS; layer++) {
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, B.grid[1], 0, layer);
        glUniform1f(layer_at, (float)layer);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    const GLuint next = B.grid[1];
    B.grid[1] = B.grid[0];
    B.grid[0] = next;
}
