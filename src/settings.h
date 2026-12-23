/* settings: settings.cfg, a key=value text file. One table in settings.c names
 * every key with its type, default, allowed values and label; defaults, the
 * parser, its warnings and the saved file all follow from that table, so a new
 * setting is one field here and one row there. Whatever the file holds, every
 * field ends up with a value its row allows: a bad line costs one warning,
 * never the start-up. */
#ifndef SETTINGS_H
#define SETTINGS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "grid.h"
#include "view_kind.h"

typedef struct {
    int32_t fb_w, fb_h;     /* framebuffer px: the laptop screen */
    int32_t cell_w, cell_h; /* world cell px; the figure grid is half of each */
    float cells_per_metre;  /* the one world-to-screen scale */
    bool fullscreen;
    ViewKind view;
    uint32_t seed;
    bool combat; /* optional later feature, off by default ("ask later") */
} Settings;

typedef struct {
    const char *bytes; /* any bytes, any line length; need not end in a NUL */
    size_t len;
    const char *name; /* goes before the line number in a warning; NULL = no location */
} SettingsText;

void settings_defaults(Settings *s);

/* Applies every key=value line over `s`. The last line of a key decides it: a
 * value the row allows is stored, anything else stores the default (out of
 * range is rejected, not clamped). Each problem is one line on `warnings`
 * (NULL = keep quiet); returns how many there were. */
int32_t settings_parse(Settings *s, SettingsText text, FILE *warnings);

/* settings_parse on a file. No file: nothing changes, no warning. */
int32_t settings_load(Settings *s, const char *path, FILE *warnings);

/* One key=value line, as an argument gives it. False when it was rejected: the
 * reason goes to stderr and the key takes its default. */
MUST_CHECK bool settings_parse_line(Settings *s, const char *line);

/* The whole file for these values: per key a "# label (allowed; default)"
 * comment, then key=value. settings_parse reads it back to the same values. */
MUST_CHECK bool settings_write(const Settings *s, FILE *out);

/* settings_write into `path` through a temporary file, so a failed save leaves
 * the old file as it was. Lines the table has no key for are not carried over.
 * False on failure, with the reason on `warnings` (NULL = keep quiet). */
MUST_CHECK bool settings_save(const Settings *s, const char *path, FILE *warnings);
#endif
