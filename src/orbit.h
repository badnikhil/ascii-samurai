/* orbit: the camera of the world view. It stands behind and above the hero, can be turned round her
 * and moved nearer or away, follows her softly and stays above the ground. It is
 * stepped with the simulation and drawn between two steps. */
#ifndef ORBIT_H
#define ORBIT_H
#include "mat4.h"
#include "terrain.h"
#include "vec.h"

#define ORBIT_HALF_VIEW 0.344f /* tangent of half the angle of view, top to bottom: 38 degrees */
#define ORBIT_NEAR_M 0.15f
#define ORBIT_FAR_M 3000.0f
#define ORBIT_DISTANCES 3 /* the stages of the zoom key */

typedef struct {
    float yaw_rad;   /* the way it looks over the ground: 0 east, a quarter turn is north */
    float pitch_rad; /* how far it looks down */
    float distance_m, wanted_m;
    float prev_yaw_rad, prev_pitch_rad, prev_distance_m; /* one step ago */
    Vec3 follow, prev; /* the point it turns about, over the ground */
    Vec3 follow_mps;
    int32_t stage;
} Orbit;

typedef struct {              /* one display frame's camera */
    Vec3 eye, fwd, right, up; /* metres in the world; unit vectors */
} OrbitView;

Orbit orbit_start(Vec3 feet);
void orbit_come_to(Orbit *orbit, Vec3 feet); /* she was put somewhere else: the camera jumps too */
/* turn_rad: by hand, to the right and down */
void orbit_step(Orbit *orbit, Vec3 feet, Vec2 turn_rad, float dt_s);
/* 1 is one click of the wheel nearer */
void orbit_move_in(Orbit *orbit, float clicks);
void orbit_next_stage(Orbit *orbit);
OrbitView orbit_view(const Orbit *orbit, const Terrain *terrain, float alpha);
/* a direction of the keys (right, ahead) as the ground's (east, north) */
Vec2 orbit_to_ground(const Orbit *orbit, Vec2 move);
/* from metres counted from `origin` to the screen */
Mat4 orbit_matrix(const OrbitView *view, Vec3 origin, float aspect);
#endif
