#include "glr_bounce.h"

#include <math.h>
#include <string.h>

#include "glr_programs.h"
#include "glr_textures.h"

#define COARSER 5         /* pixels of the picture to one place that is asked for, each way */
#define LAYERS_UNDER 6.0f /* of the grid, below her feet */
/* PERF: so many layers of the grid are drawn anew in one picture, the next ones in the next */
#define LAYERS_DUE_MOST 16
#define LAYERS_DUE_LEAST 4

static struct {
    GLuint grid;
    GLuint layer; /* a new layer, before it is copied into the grid */
    GLuint fresh; /* before it is smoothed */
    GLuint layer_fbo, fresh_fbo, light_fbo;
    int32_t width, height;
    Vec3 corner;                    /* of the grid, in cells of the world */
    Vec3 corner_was[BOUNCE_LAYERS]; /* when each layer was drawn */
    int32_t next_layer;
    bool is_filled; /* the grid, in the picture before: it is the turn of the rays */
    bool is_ready;  /* the rays went through all of the grid at least once */
} B;

static void fill_grid(const LookScene *look);
static void send_rays(void);
static void draw_layer(int32_t layer);
static bool target_init(GLuint texture, GLuint *fbo, int32_t width, int32_t height);
static void linear(GLenum kind, GLint wrap);

bool glr_bounce_init(int32_t width, int32_t height) {
    memset(&B, 0, sizeof B);
    B.width = width / COARSER;
    B.height = height / COARSER;
    for (int32_t i = 0; i < BOUNCE_LAYERS; i++) {
        B.corner_was[i].x = -INFINITY; /* nothing of it is known yet */
    }
    glGenTextures(1, &B.grid);
    glr_unit_activate(UNIT_LIGHT_GRID);
    glBindTexture(GL_TEXTURE_3D, B.grid);
    linear(GL_TEXTURE_3D, GL_REPEAT);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA16F, BOUNCE_CELLS, BOUNCE_CELLS, BOUNCE_LAYERS, 0,
                 GL_RGBA, GL_FLOAT, NULL);
    glGenTextures(1, &B.fresh);
    glGenTextures(1, &B.layer);
    glr_unit_activate(UNIT_BOUNCE);
    return target_init(B.layer, &B.layer_fbo, BOUNCE_CELLS, BOUNCE_CELLS) &&
           target_init(B.fresh, &B.fresh_fbo, B.width, B.height) &&
           target_init(glr_texture_of(UNIT_BOUNCE), &B.light_fbo, B.width, B.height);
}

static bool target_init(GLuint texture, GLuint *fbo, int32_t width, int32_t height) {
    glBindTexture(GL_TEXTURE_2D, texture);
    linear(GL_TEXTURE_2D, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, NULL);
    glGenFramebuffers(1, fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, *fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    static const float DARK[4] = { 0, 0, 0, 0 };
    glClearBufferfv(GL_COLOR, 0, DARK);
    return glr_fbo_is_whole("bounced light");
}

static void linear(GLenum kind, GLint wrap) {
    glTexParameteri(kind, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(kind, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(kind, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(kind, GL_TEXTURE_WRAP_T, wrap);
    glTexParameteri(kind, GL_TEXTURE_WRAP_R, wrap);
}

void glr_bounce_shutdown(void) {
    const GLuint fbos[] = { B.layer_fbo, B.fresh_fbo, B.light_fbo };
    glDeleteFramebuffers(3, fbos);
    const GLuint textures[] = { B.grid, B.layer, B.fresh };
    glDeleteTextures(3, textures);
}

static bool is_off(const LookScene *look) {
    return (look->tricks_off & LOOK_BOUNCE) && (look->tricks_off & LOOK_SKYLIGHT);
}

bool glr_bounce_waits(const LookScene *look) {
    return !is_off(look) && !B.is_ready;
}

void glr_bounce_draw(const LookScene *look) {
    if (is_off(look)) {
        return;
    }
    glr_unit_activate(UNIT_LIGHT_GRID);
    glBindTexture(GL_TEXTURE_3D, B.grid);
    /* PERF: in turns: the light is a mean of many pictures anyway */
    if (B.is_filled) {
        send_rays();
        B.is_ready = !isinf(B.corner_was[BOUNCE_LAYERS - 1].x); /* the last to be filled */
    } else {
        fill_grid(look);
    }
    B.is_filled = !B.is_filled;
}

static void send_rays(void) {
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

/* Some layers of the grid, out of what they were and the picture. */
static void fill_grid(const LookScene *look) {
    B.corner = (Vec3){ floorf(look->her.x / BOUNCE_CELL_M) - BOUNCE_CELLS / 2,
                       floorf(look->her.y / BOUNCE_CELL_M) - BOUNCE_CELLS / 2,
                       floorf(look->her.z / BOUNCE_CELL_M) - LAYERS_UNDER };
    const float work = quality_first_half(look->quality.of[QUALITY_BLUR]);
    const int32_t due =
        LAYERS_DUE_LEAST + (int32_t)(work * (LAYERS_DUE_MOST - LAYERS_DUE_LEAST) + 0.5f);
    glBindFramebuffer(GL_FRAMEBUFFER, B.layer_fbo);
    glViewport(0, 0, BOUNCE_CELLS, BOUNCE_CELLS);
    glr_program_use(PROGRAM_BOUNCE_GRID, PASS_PICTURE);
    glUniform3f(glr_program_place(PROGRAM_BOUNCE_GRID, "uCorner"), B.corner.x, B.corner.y,
                B.corner.z);
    glUniform1f(glr_program_place(PROGRAM_BOUNCE_GRID, "uWaited"), (float)BOUNCE_LAYERS / due);
    for (int32_t i = 0; i < due; i++) {
        draw_layer(B.next_layer);
        B.next_layer = (B.next_layer + 1) % BOUNCE_LAYERS;
    }
}

static void draw_layer(int32_t layer) {
    Vec3 *was = &B.corner_was[layer];
    glUniform3f(glr_program_place(PROGRAM_BOUNCE_GRID, "uLastCorner"), was->x, was->y, was->z);
    glUniform1f(glr_program_place(PROGRAM_BOUNCE_GRID, "uLayer"), (float)layer);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glCopyTexSubImage3D(GL_TEXTURE_3D, 0, 0, 0, layer, 0, 0, BOUNCE_CELLS, BOUNCE_CELLS);
    *was = B.corner;
}
