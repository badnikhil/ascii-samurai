/* noise_scene: the owner's look at the math kit (`--scene noise`). The fBm
 * field itself is the picture: a density ramp seen from above, a height
 * profile seen from the side, panned with the walk keys far past the test
 * world's edge. The view and zoom keys keep working through the Scene it is
 * drawn for. Stands in until the scene registry exists. */
#ifndef NOISE_SCENE_H
#define NOISE_SCENE_H
#include <stdint.h>

#include "platform.h"
#include "scene.h"
#include "vec.h"
#include "view.h"

typedef struct {
    Vec2 focus, prev_focus; /* metres: the point at the screen centre, now and a step ago */
    float walked_m;
    uint32_t seed;
} NoiseScene;

void noise_scene_init(NoiseScene *n, uint32_t seed);
void noise_scene_step(NoiseScene *n, const Input *in); /* one SIM_DT_S of panning */
/* `lens` supplies the view kind and the zoom */
void noise_scene_draw(const NoiseScene *n, const Scene *lens, float alpha, ViewOut *out);
/* debug overlay: one text line with the position and the distance walked */
void noise_scene_draw_caption(const NoiseScene *n, Grid *g);
/* the field value (0..1) the scene shows at a world point */
float noise_scene_value(const NoiseScene *n, Vec2 at);
#endif
