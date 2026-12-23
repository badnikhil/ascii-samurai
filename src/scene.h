/* scene: the engine-core test scene (the checker ground, on which it raises one
 * hill, and the marker entity as the sim's hero), the camera that follows the
 * marker, the view and zoom keys, the ground grid's debug layer, and a scripted
 * input for headless runs. The app and the tests both drive it. */
#ifndef SCENE_H
#define SCENE_H
#include <stdbool.h>
#include <stdint.h>

#include "camera.h"
#include "ground_debug.h"
#include "input.h"
#include "must_check.h"
#include "sim.h"
#include "view.h"
#include "view_kind.h"

#define ZOOM_STEPS 3

typedef struct {
    Sim sim;
    CameraRig camera;
    int32_t marker; /* entity index */
    ViewKind view;
    int32_t zoom; /* index into the zoom factors */
    float base_cells_per_metre;
    GroundDebug ground_debug; /* a layer of sim.ground: the marker's fading trail */
    bool show_ground_debug;
} Scene;

MUST_CHECK bool scene_init(Scene *s, const SimConfig *config, ViewKind view, float cells_per_metre);
void scene_shutdown(Scene *s);
void scene_step(Scene *s, const Input *in); /* the view and zoom keys, one sim step, the camera */
/* what the settings say: the view, and the zoom that Z starts from. Called every frame; a zoom
 * that is new puts Z back to its first stage, so the picture shows what the setting says. */
void scene_set_display(Scene *s, ViewKind view, float cells_per_metre);
/* a display frame's share of the simulation: `steps` steps, each on its own Input from `input` */
void scene_run_steps(Scene *s, InputState *input, int32_t steps);
/* what the camera sees at alpha, on a screen of this world grid */
Camera scene_camera(const Scene *s, float alpha, const Grid *world_grid);
void scene_draw(const Scene *s, float alpha, ViewOut *out);
void scene_script(Input *in, uint32_t step); /* headless stand-in for the keyboard */
#endif
