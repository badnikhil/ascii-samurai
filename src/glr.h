/* glr: the OpenGL renderer. A core-profile context (4.3 wanted, 3.3 accepted), GL functions loaded
 * by name through the platform, and one full-screen glyph pass over an ordered list of cell layers
 * (grid + atlas + scroll each, bottom first; an overlay layer darkens the world behind its text
 * and its GLYPH_PLATE cells). Later passes (light, shadow, reflection, grading) are more
 * full-screen programs over cell-resolution textures; the CPU never writes pixels in the window
 * path. */
#ifndef GLR_H
#define GLR_H
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "grid.h"
#include "look_tricks.h"
#include "rgbf.h"
#include "shadow.h"
#include "sky_air.h"
#include "vec.h"

#define GLR_MAX_LAYERS 6 /* in use: world, figures, hero, sky, panel */

typedef struct {
    int32_t cw, ch;
    uint8_t *bits; /* GLYPH_COUNT glyphs of cw*ch bytes, 0 or 255 */
} Atlas;

typedef struct {
    const Grid *grid;
    const Atlas *atlas; /* its cell size is the layer's cell size */
    Vec2 scroll_cells;  /* sub-cell scroll, fraction of this layer's cell */
    bool overlay;       /* every cell but GLYPH_NONE sits on a plate that darkens what is below */
    float dim_below;    /* 0..1: how much darker the layers below this one get, all over */
    bool sky;           /* a sky grid (grid.h): light added to the air, hidden by every
                           pixel of ink and every CELL_SOLID cell of the layers pushed before it */
} GlrLayer;

/* The light on the world: a layer's colour counts as the surface under white light, is multiplied
 * by `light` and rolled off towards white, which 8 reaches. Overlay layers and
 * CELL_EMISSIVE cells are not lit. */
typedef struct {
    Rgbf light;   /* linear; 1 shows a dim surface as its cell says */
    Rgbf air;     /* linear: where there is no ink and nothing CELL_SOLID; times SkyAir.light */
    Rgbf matter;  /* linear: around the ink of a CELL_SOLID cell */
    float colour; /* 1 = colours as they are, 0 = what the eye's rods see: blue-grey */
    Rgbf shade;   /* the part of `light` and `matter` left where the sun or the moon is hidden */
} GlrGrade;

typedef struct { /* what one glr_draw composites, bottom layer first */
    GlrLayer layers[GLR_MAX_LAYERS];
    int32_t count;
    bool lit; /* false: the cells' own colours on black, `grade` is not read */
    GlrGrade grade;
    const SkyAir *air; /* for the sky layer; NULL: grade.air everywhere */
    /* of the first three layers: the world, the figures and the hero; NULL: none */
    const Shadows *shadows;
    const struct LookScene *look; /* the 3D picture: then only the top layer is drawn, over it */
} GlrFrame;

static inline void glr_frame_push(GlrFrame *f, const Grid *grid, const Atlas *atlas, Vec2 scroll,
                                  bool overlay) {
    assert(f->count < GLR_MAX_LAYERS); /* one left out would be a picture without its menu */
    f->layers[f->count++] = (GlrLayer){ grid, atlas, scroll, overlay, 0, false };
}

typedef struct {
    int32_t fb_w, fb_h; /* the framebuffer the pass renders at */
    bool offscreen;     /* render into an FBO for glr_read_ppm instead of the window */
    LookDetail detail;  /* of the 3D picture */
} GlrConfig;

typedef void *(*GlrProcLoader)(const char *name);

MUST_CHECK bool atlas_init(Atlas *a, int32_t cw, int32_t ch); /* all glyphs blank */
MUST_CHECK bool atlas_load(Atlas *a, const char *path);
void atlas_path(int32_t cw, int32_t ch, char *out_path,
                size_t n);                   /* "assets/atlas_<cw>x<ch>.raw" */
bool atlas_is_baked(int32_t cw, int32_t ch); /* is there a file for this cell size? */
void atlas_free(Atlas *a);

/* the layout (grid sizes, atlases, count) is fixed at init; glr_draw reads the same frame's cells
 * each time */
MUST_CHECK bool glr_init(GlrProcLoader load, GlrConfig config, const GlrFrame *layout);
/* False when the 3D view does not work on this card or a file of it is missing: GlrFrame.look must
 * be NULL then. */
bool glr_has_look(void);
void glr_set_window(int32_t win_w, int32_t win_h); /* letterbox the fb into the drawable */
void glr_draw(const GlrFrame *frame);
MUST_CHECK bool glr_read_ppm(const char *path); /* the last offscreen frame */
const char *glr_renderer_short(void);           /* for the HUD: name only */
const char *glr_gl_version(void);               /* "4.6" */
float glr_gpu_ms(void);                         /* last available draw time */
void glr_finish(void);                          /* wait for the GPU (bench only) */
/* a still of the last offscreen frame, appended to a stream: one PPM after the other is a film */
MUST_CHECK bool glr_write_ppm(FILE *f);
void glr_shutdown(void);
#endif
