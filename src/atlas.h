/* atlas: the baked glyphs of one cell size as pixels in memory. */
#ifndef ATLAS_H
#define ATLAS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "must_check.h"

typedef struct {
    int32_t cw, ch;
    uint8_t *bits; /* GLYPH_COUNT glyphs of cw*ch bytes, 0 or 255 */
} Atlas;

MUST_CHECK bool atlas_init(Atlas *a, int32_t cw, int32_t ch); /* all glyphs blank */
MUST_CHECK bool atlas_load(Atlas *a, const char *path);
void atlas_path(int32_t cw, int32_t ch, char *out_path,
                size_t n);                   /* "assets/atlas_<cw>x<ch>.raw" */
bool atlas_is_baked(int32_t cw, int32_t ch); /* is there a file for this cell size? */
void atlas_free(Atlas *a);
#endif
