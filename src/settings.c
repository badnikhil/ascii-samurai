#include "settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINE_MAX_CHARS 128
#define COMMENT_CHAR '#'
#define WIND_SPEED_MAX_MPS 40.0f /* a typhoon */

static void trim_end(char *s);
static bool apply_key(Settings *s, const char *key, const char *value);
static bool parse_view(Settings *s, const char *value);
static bool parse_in_range(const char *value, float lo, float hi, float *out);

void settings_defaults(Settings *s) {
    *s = (Settings){ .fb_w = 1920,
                     .fb_h = 1080,
                     .cell_w = 6,
                     .cell_h = 12,
                     .cells_per_metre = 16.0f,
                     .fullscreen = true,
                     .view = VIEW_TOPDOWN,
                     .seed = 7,
                     .wind_arrows = false,
                     .wind_hold = false,
                     .wind_speed_mps = 6.0f,
                     .wind_heading_deg = 20.0f,
                     .combat = false };
    input_config_defaults(&s->input);
}

bool settings_parse_line(Settings *s, const char *line) {
    char buf[LINE_MAX_CHARS];
    snprintf(buf, sizeof buf, "%s", line);
    trim_end(buf);
    if (!buf[0] || buf[0] == COMMENT_CHAR) {
        return true;
    }
    char *equals = strchr(buf, '=');
    if (!equals) {
        return false;
    }
    *equals = 0;
    return apply_key(s, buf, equals + 1);
}

bool settings_load(Settings *s, const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) {
        return true;
    }
    char line[LINE_MAX_CHARS];
    bool ok = true;
    int32_t line_no = 0;
    while (fgets(line, sizeof line, f)) {
        line_no++;
        if (settings_parse_line(s, line)) {
            continue;
        }
        if (input_config_owns(line)) { /* a bad key line never stops the game from starting */
            fprintf(stderr, "%s:%d: warning: bad key setting, the default is used: %s", path,
                    line_no, line);
        } else {
            fprintf(stderr, "%s:%d: bad setting: %s", path, line_no, line);
            ok = false;
        }
    }
    fclose(f);
    return ok;
}

static void trim_end(char *s) {
    char *end = s + strlen(s);
    while (end > s && strchr(" \t\r\n", end[-1])) {
        *--end = 0;
    }
}

static bool apply_key(Settings *s, const char *key, const char *value) {
    if (!strcmp(key, "fb_width")) {
        s->fb_w = atoi(value);
    } else if (!strcmp(key, "fb_height")) {
        s->fb_h = atoi(value);
    } else if (!strcmp(key, "cell_width")) {
        s->cell_w = atoi(value);
    } else if (!strcmp(key, "cell_height")) {
        s->cell_h = atoi(value);
    } else if (!strcmp(key, "cells_per_metre")) {
        s->cells_per_metre = (float)atof(value);
    } else if (!strcmp(key, "fullscreen")) {
        s->fullscreen = atoi(value) != 0;
    } else if (!strcmp(key, "seed")) {
        s->seed = (uint32_t)atoi(value);
    } else if (!strcmp(key, "wind_arrows")) {
        s->wind_arrows = atoi(value) != 0;
    } else if (!strcmp(key, "wind_hold")) {
        s->wind_hold = atoi(value) != 0;
    } else if (!strcmp(key, "wind_speed_mps")) {
        return parse_in_range(value, 0, WIND_SPEED_MAX_MPS, &s->wind_speed_mps);
    } else if (!strcmp(key, "wind_heading_deg")) {
        return parse_in_range(value, -360, 360, &s->wind_heading_deg);
    } else if (!strcmp(key, "combat")) {
        s->combat = atoi(value) != 0;
    } else if (!strcmp(key, "view")) {
        return parse_view(s, value);
    } else {
        return input_config_parse(&s->input, key, value);
    }
    return true;
}

static bool parse_view(Settings *s, const char *value) {
    if (!strcmp(value, "topdown")) {
        s->view = VIEW_TOPDOWN;
    } else if (!strcmp(value, "side")) {
        s->view = VIEW_SIDE;
    } else {
        return false;
    }
    return true;
}

/* false, and *out as it was, for text that is not a number from lo to hi */
static bool parse_in_range(const char *value, float lo, float hi, float *out) {
    char *end;
    float number = strtof(value, &end);
    if (end == value || *end != '\0' || !(number >= lo && number <= hi)) {
        return false;
    }
    *out = number;
    return true;
}
