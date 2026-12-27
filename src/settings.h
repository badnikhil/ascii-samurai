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

#include "camera_breath.h"
#include "grid.h"
#include "hero_motion.h"
#include "input.h"
#include "look_tricks.h"
#include "night_mode.h"
#include "view_kind.h"

typedef struct {
    int32_t fb_w, fb_h;     /* framebuffer px: the laptop screen */
    int32_t cell_w, cell_h; /* world cell px; the figure grid is half of each */
    float cells_per_metre;  /* the one world-to-screen scale */
    int32_t look_ahead_pct; /* how far she stands back while running, % of the screen */
    bool fullscreen;
    ViewKind view;
    LookDetail detail;
    NightMode night;    /* how dark nights are shown */
    HeroPace hero_pace; /* her speeds on level ground */
    FlashPace flash;
    uint32_t seed;
    bool blow_dim, blow_slow; /* after a hard blow in the 3D view (look_blow.h) */
    bool depth_of_field, motion_blur; /* in the 3D view */
    bool soft_lightning; /* the same: one dim swell of light instead of the flash */
    bool hat;         /* she wears it in the 3D view */
    CameraBreathWish camera_breath; /* of the 3D view */
    int32_t rain_pct; /* how often it clouds over and rains, 100 = as in Kyoto */
    bool combat;      /* optional later feature, off by default ("ask later") */
    bool sound;
    int32_t volume_pct;
    InputConfig input; /* the key_<action> lines, which input.c reads, and pad_deadzone */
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
    char value[SETTING_VALUE_CHARS]; /* in a player's words: "on", "20 m across", "top-down" */
} SettingView;

#define SETTINGS_ROWS_MAX 64
typedef struct { /* a set of rows */
    bool has[SETTINGS_ROWS_MAX];
} SettingRows;

typedef struct {
    const char *bytes; /* any bytes, any line length; need not end in a NUL */
    size_t len;
    const char *name; /* goes before the line number in a warning; NULL = no location */
} SettingsText;

void settings_defaults(Settings *s);

/* Applies every key=value line over `s`. The last line of a key decides it: a
 * value the row allows is stored, anything else stores the default (out of
 * range is rejected, not clamped). Each problem is one line on `warnings`, up to a
 * limit (NULL = keep quiet); returns how many there were. */
int32_t settings_parse(Settings *s, SettingsText text, FILE *warnings);

/* settings_parse on a file. No file: nothing changes, no warning. */
int32_t settings_load(Settings *s, const char *path, FILE *warnings);

/* One key=value line, as an argument gives it. False when it was rejected: the
 * reason goes to stderr and the key takes its default. */
MUST_CHECK bool settings_parse_line(Settings *s, const char *line);

/* The whole file for these values: per key a "# label (allowed; default)"
 * comment, then key=value. settings_parse reads it back to the same values. */
MUST_CHECK bool settings_write(const Settings *s, FILE *out);

/* Puts the values of the `changed` rows into the file at `path` as it is now. Every other byte
 * stays: comments, keys that are not in the table, edits made by hand since the game started. A
 * key set twice keeps its first line, a missing one is added at the end. No file yet: a full one,
 * with the defaults in the other rows. It goes through a temporary file, so a failed save leaves
 * the old one as it was; a link in place of the file is replaced by a file. False on failure,
 * with the reason on `warnings` (NULL = keep quiet). */
MUST_CHECK bool settings_save(const Settings *s, const SettingRows *changed, const char *path,
                              FILE *warnings);

/* The rows, for a menu: 0 <= row < settings_row_count(). */
int32_t settings_row_count(void);
SettingView settings_view(const Settings *s, int32_t row);

/* Left (direction < 0) or right on a row: a switch flips, a word list moves to its neighbour
 * and wraps, a number moves to the next multiple of its menu step and stops at the end of its
 * range. A locked or file-only row does not move. Returns whether the value changed. */
bool settings_step(Settings *s, int32_t row, int32_t direction);
#endif
