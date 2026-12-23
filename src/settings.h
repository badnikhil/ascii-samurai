/* settings: the key=value text file (settings.cfg). Every key has a default, so
 * the game runs without one. */
#ifndef SETTINGS_H
#define SETTINGS_H
#include <stdbool.h>
#include <stdint.h>

#include "grid.h"
#include "input.h"
#include "view_kind.h"

typedef struct {
    int32_t fb_w, fb_h;     /* framebuffer px: the laptop screen */
    int32_t cell_w, cell_h; /* world cell px; the figure grid is half of each */
    float cells_per_metre;  /* the one world-to-screen scale */
    bool fullscreen;
    ViewKind view;
    uint32_t seed;
    bool wind_arrows;       /* start with the wind debug layer shown; F2 switches it */
    bool wind_hold;         /* keep the mean wind at the next two instead of the changing weather */
    float wind_speed_mps;   /* at 10 m */
    float wind_heading_deg; /* where it blows to: 0 east, 90 north */
    bool combat;            /* optional later feature, off by default ("ask later") */
    InputConfig input;      /* key_<action> and pad_deadzone */
} Settings;

void settings_defaults(Settings *s);
MUST_CHECK bool settings_parse_line(Settings *s,
                                    const char *line); /* false on an unknown key or value */
/* a missing file gives the defaults and true; a bad key_ or pad_ line is a warning and its
 * default, still true */
MUST_CHECK bool settings_load(Settings *s, const char *path);
#endif
