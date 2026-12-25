#include "atlas.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "grid.h"

#define ATLAS_MAGIC "ATL1"
#define ATLAS_HEADER_WORDS 3
#define ATLAS_PATH_CHARS 64

static bool read_header(FILE *f, Atlas *a);

bool atlas_init(Atlas *a, int32_t cw, int32_t ch) {
    a->cw = cw;
    a->ch = ch;
    a->bits = calloc((size_t)GLYPH_COUNT * (size_t)cw * (size_t)ch, 1);
    if (!a->bits) {
        fprintf(stderr, "atlas: cannot allocate %dx%d\n", cw, ch);
    }
    return a->bits != NULL;
}

bool atlas_load(Atlas *a, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "atlas: missing %s (run: make atlas)\n", path);
        return false;
    }
    bool ok = read_header(f, a) && atlas_init(a, a->cw, a->ch);
    if (ok) {
        size_t n = (size_t)GLYPH_COUNT * (size_t)a->cw * (size_t)a->ch;
        ok = fread(a->bits, 1, n, f) == n;
    }
    fclose(f);
    if (!ok) {
        fprintf(stderr, "atlas: bad file %s\n", path);
    }
    return ok;
}

void atlas_path(int32_t cw, int32_t ch, char *out_path, size_t n) {
    snprintf(out_path, n, "assets/atlas_%dx%d.raw", cw, ch);
}

bool atlas_is_baked(int32_t cw, int32_t ch) {
    char path[ATLAS_PATH_CHARS];
    atlas_path(cw, ch, path, sizeof path);
    return access(path, R_OK) == 0;
}

void atlas_free(Atlas *a) {
    free(a->bits);
    a->bits = NULL;
}

static bool read_header(FILE *f, Atlas *a) {
    char magic[4];
    uint32_t header[ATLAS_HEADER_WORDS];
    bool ok = fread(magic, 1, sizeof magic, f) == sizeof magic &&
              memcmp(magic, ATLAS_MAGIC, sizeof magic) == 0;
    ok = ok && fread(header, sizeof header[0], ATLAS_HEADER_WORDS, f) == ATLAS_HEADER_WORDS;
    ok = ok && header[2] == GLYPH_COUNT && header[0] > 0 && header[1] > 0;
    if (ok) {
        a->cw = (int32_t)header[0];
        a->ch = (int32_t)header[1];
    }
    return ok;
}
