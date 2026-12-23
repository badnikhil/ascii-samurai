/* scene: the engine-core test scene (the checker ground with one hill and the
 * marker entity), the camera that follows the marker, the input mapping, and a
 * scripted input for headless runs. The app and the self-test both drive it. */
#ifndef SCENE_H
#define SCENE_H
#include <stdint.h>

#include "platform.h"
#include "view.h"
#include "view_kind.h"
#include "world.h"

#define SIM_HZ 60
#define SIM_DT_S (1.0f / SIM_HZ)
#define ZOOM_STEPS 3

typedef struct {
    World world;
    Camera camera;
    int32_t marker; /* entity index */
    ViewKind view;
    int32_t zoom; /* index into the zoom factors */
    float base_cells_per_metre;
    const GroundDebug *ground_debug; /* borrowed; NULL = the ground debug layer is not drawn */
} Scene;

void scene_init(Scene *s, uint32_t seed, ViewKind view, float cells_per_metre);
void scene_apply_input(Scene *s, const Input *in); /* walking, jumping, the view and zoom keys */
void scene_step(Scene *s);                         /* one SIM_DT_S step */
void scene_draw(const Scene *s, float alpha, ViewOut *out);
void scene_script(Input *in, uint32_t step); /* headless stand-in for the keyboard */
#endif
