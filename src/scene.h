/* scene: one running game: the Sim that a SceneDef set up, the marker entity as the
 * sim's hero, the camera that follows it, and the keys that act on these in a step:
 * view, zoom and map, and the debug keys for the clock, the places and the scene itself.
 * The app and the tests both drive it. */
#ifndef SCENE_H
#define SCENE_H
#include <stdbool.h>
#include <stdint.h>

#include "camera.h"
#include "camera_breath.h"
#include "eye.h"
#include "input.h"
#include "leaves.h"
#include "look_blow.h"
#include "must_check.h"
#include "orbit.h"
#include "scene_list.h"
#include "sim.h"
#include "view.h"
#include "view_kind.h"

#define ZOOM_STEPS 3

typedef struct {
    const SceneDef *def; /* NULL: scene_at(0) */
    SimConfig sim;       /* its ground is the one the SceneDef names */
    ViewKind view;
    float cells_per_metre;
} SceneConfig;

typedef struct {
    const SceneDef *def;
    Sim sim;
    CameraRig camera;
    Eye eye;        /* adapts to the light, like the camera follows the marker */
    int32_t marker; /* entity index */
    ViewKind view;
    int32_t zoom;          /* index into the zoom factors */
    uint32_t debug_layers; /* the SceneDef's, and whatever else is asked for */
    bool map;              /* the whole ground from above instead of the view around her */
    float base_cells_per_metre;
    Orbit orbit; /* the camera of the world view */
    CameraBreath breath;
    Orbit orbit_before; /* she set to work: from there it came */
    bool is_at_work;
    Vec2 aim_given, aim_ground; /* on the screen, and what that was over the ground just then */
    float aims_s;    /* archery_view: so long the camera is still its own */
    bool was_aiming;
    Blow blow;   /* and what it shows of her cuts */
    Leaves *leaves; /* owned; they move only while the world view is shown */
    bool lacks_world_view;
    /* the pace of the clock without the look at the sky, and the one that this look has set */
    float usual_time_scale, slowed_time_scale;
    bool chose_distance; /* he turned the wheel: nothing moves the camera away from there */
} Scene;

MUST_CHECK bool scene_init(Scene *s, const SceneConfig *config);
void scene_shutdown(Scene *s);
/* the view, zoom and debug keys, one sim step, the camera */
void scene_step(Scene *s, const Input *in);
/* what the picture shows from now on. Called every frame; a zoom other than the present one is
 * also the new default stage of Z. */
void scene_set_display(Scene *s, ViewKind view, float cells_per_metre);
/* for a card that cannot draw the world view: whoever asks for it gets the one from above */
void scene_give_up_world_view(Scene *s);
/* how far back from the middle the hero stands while she runs; none in a new scene */
void scene_set_look_ahead(Scene *s, int32_t percent_of_screen);
/* how the camera of the world view comes nearer and goes back by itself; not in a new scene */
void scene_set_camera_breath(Scene *s, CameraBreathWish wish);
/* a display frame's share of the simulation: `steps` steps, each on its own Input from `input` */
void scene_run_steps(Scene *s, InputState *input, int32_t steps);
/* another day and time of day at once, with eyes used to its light */
void scene_start_at(Scene *s, int32_t day_of_year, double day_s);
/* she stands so far east and north of the middle of a place; false: the ground is not the island */
MUST_CHECK bool scene_go_to(Scene *s, PlaceKind place, Vec2 off_m);
/* the same from the shore of the waterfall's pool; false: this ground has no waterfall */
MUST_CHECK bool scene_go_to_fall(Scene *s, Vec2 off_m);
/* so much snow, as water, at that temperature; it lies already */
void scene_hold_snow(Scene *s, float rate_mm_h, float temp_c);
void scene_hold_rain(Scene *s, float rate_mm_h); /* there at once; 0: a clear sky */
void scene_hold_storm(Scene *s);                 /* the same: a thunderstorm */
/* how the eye sees the world's light in the scene's view */
GlrGrade scene_grade(const Scene *s, NightMode night);
void scene_draw(const Scene *s, float alpha, ViewOut *out);
/* where a place of the ground is on the map, in parts of the screen from its top left corner */
Vec2 scene_map_point(const Scene *s, const ViewOut *out, Vec2 at_m);
/* is the picture a LookScene, not the grids that scene_draw fills? */
bool scene_is_world_view(const Scene *s);
/* the way over the ground that goes to the right on the screen, a unit vector */
Vec2 scene_screen_right(const Scene *s);
/* the next step's input in a headless run: the scene's own script stands in for the keyboard */
void scene_script(const Scene *s, Input *in);
#endif
