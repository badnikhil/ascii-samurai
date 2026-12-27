/* glr_glyph_source: the shader of the glyph pass, written for the layers that a frame has. */
#ifndef GLR_GLYPH_SOURCE_H
#define GLR_GLYPH_SOURCE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "glr.h"

#define GLYPH_SOURCE_CHARS 16384

/* False, with a message, when it does not fit into the `n` bytes. */
MUST_CHECK bool glr_glyph_source(char *out_src, size_t n, const GlrFrame *layout);
/* the first layer with the same atlas: they share its texture, and one of the few samplers */
int32_t glr_atlas_layer(const GlrFrame *layout, int32_t index);
#endif
