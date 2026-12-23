/* scene_panel: what the F1 panel says about the running scene, in the panel's terms. The
 * timings, the renderer and the frame period come from the app. */
#ifndef SCENE_PANEL_H
#define SCENE_PANEL_H
#include "grid.h"
#include "hud.h"
#include "scene.h"

/* fills in the view, the camera, the world, the calendar and the sky */
void scene_panel_info(const Scene *s, HudInfo *info);
/* the two lines that name the debug keys and this scene's places and own keys */
void scene_panel_keys(const SceneDef *def, HudInfo *info);
/* the ground grid's state, under the full panel */
void scene_panel_ground_lines(const Scene *s, Grid *hud);
/* the wind at the hero in figures, along the top edge */
void scene_panel_wind_line(const Scene *s, Grid *hud);
#endif
