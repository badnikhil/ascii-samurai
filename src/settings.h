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

#define SETTING_VALUE_CHARS 64 /* a value as text, with its NUL */

/* How the pause menu treats a row. */
typedef enum {
    SETTING_FILE_ONLY, /* not in the menu: changed in settings.cfg only */
    SETTING_LIVE,      /* in the menu; a change shows at once */
    SETTING_RESTART,   /* in the menu; a change takes effect at the next start */
    SETTING_LOCKED     /* in the menu, but cannot be changed yet */
} SettingMenu;

typedef struct { /* one row as a menu shows it */
    const char *key, *label;
    SettingMenu menu;
    char value[SETTING_VALUE_CHARS];
} SettingView;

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

/* The rows, for a menu: 0 <= row < settings_row_count(). */
int32_t settings_row_count(void);
SettingView settings_view(const Settings *s, int32_t row);

/* Left (direction < 0) or right on a row: a switch flips, a word list moves to its neighbour
 * and wraps, a number moves to the next multiple of its menu step and stops at the end of its
 * range. A locked or file-only row does not move. Returns whether the value changed. */
bool settings_step(Settings *s, int32_t row, int32_t direction);
#endif
