#include "orbit.h"

#define START_YAW_RAD (PI_F / 2)
#define START_PITCH_RAD 0.21f /* 12 degrees */
#define PITCH_MIN_RAD -0.35f  /* from below, into the sky */
#define PITCH_MAX_RAD 1.40f
#define NEAREST_M 1.6f
#define FARTHEST_M 40.0f
#define PER_CLICK 1.12f     /* the wheel changes the distance by this ratio */
#define LOOK_HEIGHT_M 1.05f /* over her feet: her sash */
#define ASIDE 0.11f          /* she stands this part of the distance left of the middle */
#define FOLLOW_PER_S 16.0f
#define FOLLOW_UP_PER_S 5.0f /* slower: steps and bumps do not shake the picture */
#define ZOOM_PER_S 7.0f
#define CLEAR_OF_GROUND_M 0.30f
#define SIGHT_SAMPLES 12 /* between her and the camera */

static const float STAGES_M[ORBIT_DISTANCES] = { 4.7f, 11.0f, 2.8f };

static void turn(Orbit *orbit, Vec2 by_rad);
static void spring_step(float *value, float *rate, float target, float omega_per_s, float dt_s);
static float lift_over_ground(const Terrain *terrain, Vec3 target, Vec3 eye);

Orbit orbit_start(Vec3 feet) {
    Orbit orbit = { .yaw_rad = START_YAW_RAD,
                    .pitch_rad = START_PITCH_RAD,
                    .distance_m = STAGES_M[0],
                    .wanted_m = STAGES_M[0] };
    orbit_come_to(&orbit, feet);
    return orbit;
}

void orbit_come_to(Orbit *orbit, Vec3 feet) {
    orbit->follow = orbit->prev = feet;
    orbit->prev_yaw_rad = orbit->yaw_rad;
    orbit->prev_pitch_rad = orbit->pitch_rad;
    orbit->prev_distance_m = orbit->distance_m = orbit->wanted_m;
    orbit->follow_mps = (Vec3){ 0, 0, 0 };
}

void orbit_step(Orbit *orbit, Vec3 feet, Vec2 turn_rad, float dt_s) {
    orbit->prev = orbit->follow;
    orbit->prev_distance_m = orbit->distance_m;
    spring_step(&orbit->follow.x, &orbit->follow_mps.x, feet.x, FOLLOW_PER_S, dt_s);
    spring_step(&orbit->follow.y, &orbit->follow_mps.y, feet.y, FOLLOW_PER_S, dt_s);
    spring_step(&orbit->follow.z, &orbit->follow_mps.z, feet.z, FOLLOW_UP_PER_S, dt_s);
    orbit->distance_m = lerpf(orbit->wanted_m, orbit->distance_m, expf(-ZOOM_PER_S * dt_s));
    turn(orbit, turn_rad);
}

/* the angle stays within half a turn, and the one of the step before goes along with it */
static void turn(Orbit *orbit, Vec2 by_rad) {
    orbit->prev_pitch_rad = orbit->pitch_rad;
    const float before = orbit->yaw_rad;
    orbit->yaw_rad = remainderf(before - by_rad.x, TAU_F);
    orbit->prev_yaw_rad = orbit->yaw_rad + by_rad.x;
    orbit->pitch_rad = clampf(orbit->pitch_rad + by_rad.y, PITCH_MIN_RAD, PITCH_MAX_RAD);
}

void orbit_move_in(Orbit *orbit, float clicks) {
    orbit->wanted_m = clampf(orbit->wanted_m * powf(PER_CLICK, -clicks), NEAREST_M, FARTHEST_M);
}

void orbit_next_stage(Orbit *orbit) {
    orbit->stage = (orbit->stage + 1) % ORBIT_DISTANCES;
    orbit->wanted_m = STAGES_M[orbit->stage];
}

OrbitView orbit_view(const Orbit *orbit, const Terrain *terrain, float alpha) {
    Vec3 target = vec3_lerp(orbit->prev, orbit->follow, alpha);
    target.z += LOOK_HEIGHT_M;
    const float yaw = lerpf(orbit->prev_yaw_rad, orbit->yaw_rad, alpha);
    const float pitch = lerpf(orbit->prev_pitch_rad, orbit->pitch_rad, alpha);
    const Vec3 fwd = { cosf(yaw) * cosf(pitch), sinf(yaw) * cosf(pitch), -sinf(pitch) };
    const float distance_m = lerpf(orbit->prev_distance_m, orbit->distance_m, alpha);
    target.x += sinf(yaw) * ASIDE * distance_m; /* both go to the right before the land is asked */
    target.y -= cosf(yaw) * ASIDE * distance_m;
    OrbitView view;
    view.eye = vec3_sub(target, vec3_scale(fwd, distance_m));
    view.eye.z += lift_over_ground(terrain, target, view.eye);
    view.fwd = vec3_norm(vec3_sub(target, view.eye));
    view.right = vec3_norm(vec3_cross(view.fwd, (Vec3){ 0, 0, 1 }));
    view.up = vec3_cross(view.right, view.fwd);
    return view;
}

Vec2 orbit_to_ground(const Orbit *orbit, Vec2 move) {
    return vec2_rot(move, orbit->yaw_rad - PI_F / 2);
}

Mat4 orbit_matrix(const OrbitView *view, Vec3 origin, float aspect) {
    const Mat4 look = mat4_look(vec3_sub(view->eye, origin), view->fwd, view->up);
    const Mat4 lens = mat4_perspective(ORBIT_HALF_VIEW, aspect, ORBIT_NEAR_M, ORBIT_FAR_M);
    return mat4_mul(&lens, &look);
}

/* How much higher the camera has to be so that the line of sight from it to her clears the land. A
 * rise by d at the camera lifts the line by its share of the way, so the answer is a maximum. */
static float lift_over_ground(const Terrain *terrain, Vec3 target, Vec3 eye) {
    float lift_m = 0;
    for (int32_t i = 1; i <= SIGHT_SAMPLES; i++) {
        const float share = (float)i / SIGHT_SAMPLES;
        const Vec3 at = vec3_lerp(target, eye, share);
        const float ground_m = fmaxf(terrain_height(terrain, at.x, at.y), terrain->sea_level_m);
        lift_m = fmaxf(lift_m, (ground_m + CLEAR_OF_GROUND_M - at.z) / share);
    }
    return lift_m;
}

/* critically damped, one step of the exact solution (as in camera.c) */
static void spring_step(float *value, float *rate, float target, float omega_per_s, float dt_s) {
    const float decay = expf(-omega_per_s * dt_s), away = *value - target;
    const float pull = (*rate + omega_per_s * away) * dt_s;
    *value = target + (away + pull) * decay;
    *rate = (*rate - omega_per_s * pull) * decay;
}
