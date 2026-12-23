/* scene: one running game: the Sim that a SceneDef set up, the marker entity as the
 * sim's hero, the camera that follows it, and the keys that act on these in a step:
 * view and zoom, and the debug keys for the clock, the places and the scene itself.
 * The app and the tests both drive it. */
#ifndef SCENE_H
#define SCENE_H
#include <stdbool.h>
#include <stdint.h>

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
    int32_t marker; /* entity index */
    ViewKind view;
    int32_t zoom; /* index into the zoom factors */
    float base_cells_per_metre;
} Scene;

MUST_CHECK bool scene_init(Scene *s, const SceneConfig *config);
void scene_shutdown(Scene *s);
/* the view, zoom and debug keys, one sim step, the camera */
void scene_step(Scene *s, const Input *in);
/* a display frame's share of the simulation: `steps` steps, each on its own Input from `input` */
void scene_run_steps(Scene *s, InputState *input, int32_t steps);
void scene_draw(const Scene *s, float alpha, ViewOut *out);
/* the next step's input in a headless run: the scene's own script stands in for the keyboard */
void scene_script(const Scene *s, Input *in);
#endif
