/* args: what the command line asks of a run. What is also a setting or a key of the player goes
 * straight into the Ui; the rest is kept here. */
#ifndef ARGS_H
#define ARGS_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "biomes.h"
#include "must_check.h"
#include "scene_list.h"
#include "showcase.h"
#include "take.h"
#include "ui.h"
#include "vec.h"

#define SETTINGS_PATH "settings.cfg"
#define MAX_DUMPS 16

typedef struct {
    bool headless;
    bool rate;             /* --rate: pictures a second as in a window, headless */
    bool costs;            /* --costs: of each layer of the picture, headless */
    bool debug;            /* the debug keys work */
    const SceneDef *scene; /* the island unless --scene names another */
    int32_t frames;
    int32_t almanac_day; /* --almanac: print that day's sun and moon and exit; 0 = not asked */
    int32_t start_day;   /* --start: the calendar day and hour the world begins at; 0 = not asked */
    double start_hour;
    bool has_place; /* --place: she starts there */
    PlaceKind place;
    bool is_at_fall; /* that place is the waterfall, which not every seed has */
    Vec2 off_place_m;
    bool has_rain; /* --rain: so much of it is held */
    float rain_mm_h;
    bool has_wind; /* --wind: it is held */
    Vec2 wind_mps;
    bool has_storm; /* --storm: a storm is held, with its lightning */
    bool has_snow; /* --snow: the same, and the cold */
    float snow_mm_h, snow_c;
    int32_t ndump, dump_frame[MAX_DUMPS];
    const char *dump_path[MAX_DUMPS];
    const char *record_path, *play_path; /* input scripts; at most one of the two */
    bool has_orbit;                      /* --orbit: the world view's camera, held where it is */
    float yaw_deg, pitch_deg, distance_m;
    float turn_deg_per_s; /* --turn: and it goes round her */
    uint64_t tricks_off;  /* --look-off */
    Showcase showcase;    /* --showcase: from this step on */
    float quality;        /* --quality: held at it, 0..1; below 0: not asked */
    float budget_ms;      /* --budget: quality keeps to it; 0: to the screen, headless not at all */
    const char *film_path; /* --film: every frame, one PPM after the other */
    const char *wav_path;  /* --wav: all that is heard */
    bool has_take;         /* --take: the game plays it by itself */
    Take take;
} Args;

/* `a` all 0 before. False: an argument is unknown or bad, or two of them exclude each other. */
MUST_CHECK bool args_parse(Args *a, Ui *ui, int argc, char **argv);
/* one of the arguments that take a value; false when the key is unknown or the value is bad */
MUST_CHECK bool args_parse_value(Args *a, Ui *ui, const char *key, const char *value);
void args_usage(FILE *out);
#endif
