/* glr_textures: what the shaders of the 3D picture read: the glyphs, the grain and the signs of the
 * ground, the land as it is now, and the pictures that they themselves draw (shadows, light). Each
 * has its own unit (glr_programs.h). */
#ifndef GLR_TEXTURES_H
#define GLR_TEXTURES_H
#include <stdbool.h>
#include <stdint.h>

#include "glr_programs.h"
#include "look_scene.h"

/* strewn.glsl: pictures of signs, two for each kind of ground */
#define STREWN_TEXELS 1024
#define STREWN_CELLS 64 /* each of the size of one sign */
#define COMBED_LAYER 18 /* the current of rivers, behind those of the signs */

typedef struct {
    int32_t width, height;        /* pixels of the picture */
    int32_t text_cols, text_rows; /* the grid of the HUD */
    int32_t samples;              /* of a pixel */
} GlrTextureSizes;

/* False with a message; glr_textures_shutdown frees what there is. */
MUST_CHECK bool glr_textures_init(const GlrTextureSizes *sizes);
/* The card draws the signs of the ground itself, once; it needs the programs. */
MUST_CHECK bool glr_textures_strew(GLuint empty_vao);
void glr_textures_shutdown(void);
GLuint glr_texture_of(LookUnit unit);
GLuint glr_far_shadow_spare(void);      /* a far shadow map that nobody reads yet */
void glr_textures_swap_far_shadow(void); /* it is read from now on, and the other is spare */
void glr_textures_bind(void); /* each on its unit */
void glr_textures_upload(const LookScene *look);
void glr_unit_activate(LookUnit unit);
#endif
