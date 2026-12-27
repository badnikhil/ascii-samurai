/* app: everything the game has open while it runs, and what one frame does with it, whether a
 * window or a headless run asks for it. The two loops are in main.c. */
#ifndef APP_H
#define APP_H
#include <stdbool.h>
#include <stdint.h>

#include "args.h"
#include "glr.h"
#include "hearing.h"
#include "house_sounds.h"
#include "hud.h"
#include "input.h"
#include "input_script.h"
#include "look_scene.h"
#include "must_check.h"
#include "nature.h"
#include "platform.h"
#include "scene.h"
#include "showcase.h"
#include "sound.h"
#include "ui.h"
#include "view.h"

typedef struct { /* what the last picture had of what is dear to draw and begins at once */
    uint32_t strikes; /* of lightning, so far */
    bool has_called_rain, has_grass_fire, has_burning_wood, has_burning_cloth;
} DearThings;

typedef struct {
    Ui ui; /* with the settings */
    Args args;
    Atlas world_atlas, fine_atlas, hero_atlas, hud_atlas;
    ViewOut out;
    Grid hud;
    Scene scene;
    InputState *input;
    TakeRun take;
    int32_t take_steps; /* how many of it have been made, the lead with them */
    InputScript script; /* the steps being recorded or played */
    HudStats stats;
    LookScene look; /* the picture of the world view */
    DearThings dear;
    Showcase showcase;
    uint64_t costs_off; /* LOOK_ bits that --costs leaves out of this picture */
    Hearing hearing;
    Nature nature;
    HouseSounds house_sounds;
    SoundStep heard; /* in the last step */
    bool is_hushed;  /* paused, or another window has the keyboard */
    Sound sound;     /* its mixing side belongs to the sound card's thread */
    double ms_step, ms_draw, ms_submit;
    double frame_start_s;
} App;

/* From `ui.settings` and `args`; all else 0 before. After a false return nothing is held. */
MUST_CHECK bool app_init(App *app);
void app_free(App *app);
MUST_CHECK bool app_open_renderer(App *app, WindowMode mode);

/* the steps of a window frame, or of a headless frame that plays a script */
void app_run_steps(App *app, int32_t steps);
/* the next step of --take; app_init has made those before its first picture */
void app_step_take(App *app);
/* a headless step without --play */
void app_step_built_in_script(App *app);
/* no step runs, or nobody looks: what goes on fades out */
void app_hush(App *app);

/* the world `alpha` of the way through the last step, the HUD and the menu, into the grids */
void app_draw(App *app, float alpha);
void app_draw_hud(App *app); /* the HUD alone */
/* the layers glr composites, bottom first: the world, the figures and the sky, then the HUD
 * overlay, which carries the pause menu too and darkens the world while it is open */
GlrFrame app_frame(const App *app);
void app_submit(App *app); /* to the graphics card */

/* one display frame's timings into the smoothed statistics; the frame time is wall time between
 * frames */
void app_record_frame_stats(App *app);
#endif
