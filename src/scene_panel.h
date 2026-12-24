/* scene_panel: what the F1 panel says about the running scene, in the panel's terms. The
 * timings, the renderer and the frame period come from the app. */
#ifndef SCENE_PANEL_H
#define SCENE_PANEL_H
#include "hud.h"
#include "scene.h"

/* fills in the view, the camera, the world, the calendar and the sky */
void scene_panel_info(const Scene *s, HudInfo *info);
/* the two lines that name the debug keys and this scene's places and own keys */
void scene_panel_keys(const SceneDef *def, HudInfo *info);
/* the wind at the hero in figures, along the top edge */
void scene_panel_wind_line(const Scene *s, Grid *hud);
/* over the map of an island: a number at each of its places, and what they and the colours mean */
void scene_panel_map(const Scene *s, const ViewOut *out, Grid *hud);
/* the state of the air and what comes next, at the same place */
void scene_panel_weather_line(const Scene *s, Grid *hud);
#endif
