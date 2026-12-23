/* scene: one running game: the Sim that a SceneDef set up, the marker entity as the
 * sim's hero, the camera that follows it, and the keys that act on these in a step:
 * view and zoom, and the debug keys for the clock, the places and the scene itself.
 * The app and the tests both drive it. */
#ifndef SCENE_H
#define SCENE_H
#include <stdbool.h>
#include <stdint.h>

#include "eye.h"
#include "ground_debug.h"
#include "input.h"
#include "must_check.h"
#include "scene_list.h"
#include "sim.h"
#include "view.h"
#include "view_kind.h"

#define ZOOM_STEPS 3

typedef struct {
    const SceneDef *def; /* NULL: the default scene */
    SimConfig sim;
    ViewKind view;
    float cells_per_metre;
} SceneConfig;

typedef struct {
    const SceneDef *def;
    Sim sim;
    Camera camera;
    Eye eye;        /* adapts to the light, like the camera follows the marker */
    int32_t marker; /* entity index */
    ViewKind view;
    int32_t zoom; /* index into the zoom factors */
    float base_cells_per_metre;
    GroundDebug ground_debug; /* a layer of sim.ground: the marker's fading trail */
    bool show_ground_debug;
} Scene;

MUST_CHECK bool scene_init(Scene *s, const SceneConfig *config);
void scene_shutdown(Scene *s);
/* the view, zoom and debug keys, one sim step, the camera */
void scene_step(Scene *s, const Input *in);
/* what the settings say: the view, and the zoom that Z starts from. Called every frame; a zoom
 * that is new puts Z back to its first stage, so the picture shows what the setting says. */
void scene_set_display(Scene *s, ViewKind view, float cells_per_metre);
/* a display frame's share of the simulation: `steps` steps, each on its own Input from `input` */
void scene_run_steps(Scene *s, InputState *input, int32_t steps);
/* another day and time of day at once, with eyes used to its light */
void scene_start_at(Scene *s, int32_t day_of_year, double day_s);
/* how the eye sees the world's light in the scene's view */
GlrGrade scene_grade(const Scene *s, NightMode night);
void scene_draw(const Scene *s, float alpha, ViewOut *out);
/* the next step's input in a headless run: the scene's own script stands in for the keyboard */
void scene_script(const Scene *s, Input *in);
#endif
