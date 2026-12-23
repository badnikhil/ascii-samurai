/* settings: the key=value text file (settings.cfg). Every key has a default, so
 * the game runs without one. */
#ifndef SETTINGS_H
#define SETTINGS_H
#include <stdbool.h>
#include <stdint.h>

#include "grid.h"
#include "input.h"
#include "night_mode.h"
#include "view_kind.h"

typedef struct {
    int32_t fb_w, fb_h;     /* framebuffer px: the laptop screen */
    int32_t cell_w, cell_h; /* world cell px; the figure grid is half of each */
    float cells_per_metre;  /* the one world-to-screen scale */
    bool fullscreen;
    ViewKind view;
    NightMode night; /* how dark nights are shown */
    uint32_t seed;
    bool combat;       /* optional later feature, off by default ("ask later") */
    InputConfig input; /* key_<action> and pad_deadzone */
} Settings;

void settings_defaults(Settings *s);
MUST_CHECK bool settings_parse_line(Settings *s,
                                    const char *line); /* false on an unknown key or value */
/* a missing file gives the defaults and true; a bad key_ or pad_ line is a warning and its
 * default, still true */
MUST_CHECK bool settings_load(Settings *s, const char *path);
#endif
