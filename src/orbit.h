/* orbit: the camera of the world view. It stands high above her with a long lens and always looks
 * the same way, down and a little east of north, so that neither the horizon nor the sky is ever in
 * the picture. It glides after her, and can come nearer or go away. It is stepped with the
 * simulation and drawn between two steps. */
#ifndef ORBIT_H
#define ORBIT_H
#include <stdbool.h>

#include "colliders.h"
#include "mat4.h"
#include "terrain.h"
#include "vec.h"

#define ORBIT_HALF_VIEW 0.16f /* tangent of half the angle of view, top to bottom: 18 degrees */
#define ORBIT_NEAR_M 0.15f
#define ORBIT_FAR_M 3000.0f
#define ORBIT_DISTANCES 2 /* the stages of the zoom key */

typedef struct { /* a camera that is put somewhere and minds nobody, for a take */
    bool stands;
    Vec3 eye, to; /* metres in the world */
    float half_view; /* its lens: as ORBIT_HALF_VIEW */
    float focus_m;   /* so far off all is sharp; 0: she is */
} OrbitTripod;

typedef struct {
    OrbitTripod tripod, tripod_prev; /* where it stands instead; prev: one step ago */
    float yaw_rad;    /* the way it looks over the ground: 0 east, a quarter turn is north */
    float held_pitch; /* rad down, for stills; 0: what belongs to the distance; below 0 it
                         stands level with her and looks up */
    float distance_m, wanted_m, prev_distance_m; /* prev: one step ago */
    Vec3 follow, prev;                           /* the point it looks at, over the ground */
    Vec3 follow_mps;
    float distance_mps;
    /* while it watches: how fast it turns and tilts; and so far it turned in the step */
    float yaw_radps, pitch_radps, turned_rad;
    int32_t stage;
    float least_m; /* it stands at least so far off just now, whatever was wanted; 0: no more */
    /* while he holds the key it sinks behind her until the sky is in the picture: how far, 0..1 */
    bool looks_up;
    float up, prev_up, up_per_s;
    /* and when fireworks are up there it comes near, turns to them and takes a wide lens: how far */
    bool sees_show;
    float show_yaw_rad, show_far_m, show, prev_show, show_per_s;
    /* then it stops before a wall or a trunk: the share of the distance it gives up */
    float short_by, prev_short_by, short_per_s, wanted_short;
    /* shares of the distance: it breathes (camera_breath.h), and a blow pushes it */
    float nearer, kick, prev_kick;
} Orbit;

typedef struct {              /* one display frame's camera */
    Vec3 eye, fwd, right, up; /* metres in the world; unit vectors */
    float far_m;              /* from the eye to the point it looks at */
    float half_view;          /* tangent of half the angle, top to bottom */
    float focus_m;            /* as in OrbitTripod */
} OrbitView;

Orbit orbit_start(Vec3 feet);
void orbit_come_to(Orbit *orbit, Vec3 feet); /* she was put somewhere else: the camera jumps too */
void orbit_step(Orbit *orbit, Vec3 feet, float dt_s);
/* Before orbit_step: how far it may stand off while it looks up, so that nothing solid is between it
 * and her. What it loses in distance it gains in the breadth of its lens: she stays as large. */
void orbit_keep_clear(Orbit *orbit, const Terrain *terrain, const Colliders *colliders);
/* Instead of orbit_step: it goes to where `from` looks at from, in some 4 / per_s seconds, and
 * then stands still. */
void orbit_watch(Orbit *orbit, const Orbit *from, float per_s, float dt_s);
/* 1 is one click of the wheel nearer */
void orbit_move_in(Orbit *orbit, float clicks);
void orbit_next_stage(Orbit *orbit);
OrbitView orbit_view(const Orbit *orbit, const Terrain *terrain, float alpha);
float orbit_pitch(const Orbit *orbit); /* rad down, now */
/* a direction on the screen (right, up) as the ground's (east, north) */
Vec2 orbit_to_ground(const Orbit *orbit, Vec2 move);
/* and back */
Vec2 orbit_from_ground(const Orbit *orbit, Vec2 way);
/* from metres counted from `origin` to the screen */
Mat4 orbit_matrix(const OrbitView *view, Vec3 origin, float aspect);
#endif
