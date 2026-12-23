/* camera: how the picture follows the hero. The rig holds where she stands on the screen, not
 * where the camera is: at rest on her spot, a little behind it while she runs, so more of what
 * lies ahead shows. The view's Camera is worked out from her position in every display frame,
 * so she never shakes against the screen. The simulation knows nothing of it. */
#ifndef CAMERA_H
#define CAMERA_H
#include <stdint.h>

#include "hero_motion.h"
#include "terrain.h"
#include "vec.h"
#include "view.h"
#include "world.h"

#define CAMERA_LOOK_AHEAD_SPEED_MPS HERO_RUN_MPS /* at this speed the look-ahead is full */
#define CAMERA_ZOOM_GLIDE_S 0.3f

typedef struct { /* the state of one step; a display frame lies between two of them */
    Vec2 slip_m; /* how far she has outrun the camera, metres right and up the screen */
    Vec2 lead;   /* where she stands because of the look-ahead, -1..1 of its full reach */
    float
        lift; /* part of the screen's height she is above her row: left over from the other view */
    float ground_m; /* the smoothed height of the ground, metres */
    float cells_per_metre;
} CameraPose;

typedef struct {
    CameraPose now, prev, rate; /* rate: per second; its cells_per_metre is not used */
    Vec2 vel_mps;               /* hers in the last step, east and north */
    ViewKind view;              /* the last step's */
    float cells_per_metre;      /* the zoom chosen; now.cells_per_metre glides there */
    float zoom_from;            /* where the glide began */
    int32_t zoom_steps_left;    /* 0 = no glide */
    float look_ahead;           /* its full reach, as a part of the screen's width and height */
} CameraRig;

typedef struct { /* one picture to be taken */
    ViewKind view;
    float alpha;                  /* between the previous step and this one */
    Vec3 hero;                    /* her feet, already interpolated, metres */
    float screen_w_c, screen_h_c; /* the screen in columns; its height counts in them too */
} CameraShot;

/* a new scene, or she was put somewhere else: at rest on ground of this height, at the zoom
 * chosen. look_ahead stays. */
void camera_come_to_rest(CameraRig *c, ViewKind view, float ground_m);
void camera_glide_to_zoom(CameraRig *c, float cells_per_metre);
/* no glide: for the settings, which change while no step runs */
void camera_cut_to(CameraRig *c, ViewKind view, float cells_per_metre);
/* after the simulation's step. A new view keeps her where she is on the screen, then glides. */
void camera_step(CameraRig *c, ViewKind view, const Terrain *terrain, const Entity *hero);
Camera camera_view(const CameraRig *c, const CameraShot *shot);
/* the same picture at the zoom the glide ends at; without a glide, camera_view's */
Camera camera_view_after_zoom(const CameraRig *c, const CameraShot *shot);
#endif
