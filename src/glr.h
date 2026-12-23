/* glr: the OpenGL renderer. A core-profile context (4.3 wanted, 3.3 accepted), GL functions loaded by name
 * through the platform, the pre-baked atlases as R8 textures, the two cell grids as RGBA8 textures, and the
 * pipeline as a list of full-screen passes over cell-resolution textures. Today the list holds one pass, the
 * glyph stamp; light, shadow, reflection and grading passes slot in behind it. The CPU never writes pixels. */
#ifndef GLR_H
#define GLR_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "grid.h"
#include "vec.h"

typedef struct { int32_t cw, ch; uint8_t *bits; } Atlas;   /* GLYPH_COUNT glyphs of cw*ch bytes, 0 or 255 */
typedef struct { const Atlas *world, *fine; } AtlasPair;
typedef struct {
    int32_t fb_w, fb_h;                 /* the framebuffer the passes render at */
    int32_t cols, rows;                 /* world grid; the fine grid is FINE_SCALE x */
    int32_t fine_cols, fine_rows;
    bool offscreen;                     /* render into an FBO for glr_read_ppm instead of the window */
} GlrConfig;
typedef void *(*GlrProcLoader)(const char *name);

MUST_CHECK bool atlas_init(Atlas *a, int32_t cw, int32_t ch);             /* all glyphs blank */
MUST_CHECK bool atlas_load(Atlas *a, const char *path);
void atlas_path(int32_t cw, int32_t ch, char *out_path, size_t n);        /* "assets/atlas_<cw>x<ch>.raw" */
void atlas_free(Atlas *a);

MUST_CHECK bool glr_init(GlrProcLoader load, GlrConfig config, AtlasPair atlases);
void glr_set_window(int32_t win_w, int32_t win_h);                       /* letterbox the fb into the drawable */
void glr_draw(const Grid *world, const Grid *fine, Vec2 scroll_cells);   /* scroll: fraction of a world cell */
MUST_CHECK bool glr_read_ppm(const char *path);                          /* the last offscreen frame */
const char *glr_renderer(void);
float glr_gpu_ms(void);                                                  /* GPU time of the previous draw */
void glr_shutdown(void);
#endif
