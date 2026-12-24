#include "orbit.h"

#define YAW_RAD (PI_F / 3)
#define USUAL_M 24.0f          /* she is a sixth of the height of the picture */
#define CLOSE_M 11.0f          /* nearly a half */
#define USUAL_PITCH_RAD 0.838f /* 48 degrees */
#define CLOSE_PITCH_RAD 0.733f /* 42 */
#define NEAREST_M 7.0f
#define FARTHEST_M 40.0f
#define PER_CLICK 1.12f     /* the wheel changes the distance by this ratio */
#define LOOK_HEIGHT_M 0.85f /* over her feet: her sash */
#define ROOM_WIDE 0.15f     /* she walks this far off the middle, by the distance of the camera */
#define ROOM_DEEP 0.08f     /* the same up and down, but nearer than this she fills the picture */
#define ROOM_FROM_M 5.0f
/* at USUAL_M; nearer it is faster: she must not outrun the picture */
#define FOLLOW_PER_S 9.0f
/* slower: steps and bumps do not shake the picture; but close to her a jump would leave it */
#define FOLLOW_UP_PER_S 5.0f
#define ZOOM_PER_S 7.0f
#define CLEAR_OF_GROUND_M 0.30f
#define SIGHT_SAMPLES 12 /* between her and the camera */

static const float STAGES_M[ORBIT_DISTANCES] = { USUAL_M, CLOSE_M };

static float pitch_at(float distance_m);
static Vec2 where_to_stand(const Orbit *orbit, Vec3 feet);
static void spring_step(float *value, float *rate, float target, float omega_per_s, float dt_s);
static float lift_over_ground(const Terrain *terrain, Vec3 target, Vec3 eye);

Orbit orbit_start(Vec3 feet) {
    Orbit orbit = { .yaw_rad = YAW_RAD, .distance_m = USUAL_M, .wanted_m = USUAL_M };
    orbit_come_to(&orbit, feet);
    return orbit;
}

void orbit_come_to(Orbit *orbit, Vec3 feet) {
    orbit->follow = orbit->prev = feet;
    orbit->prev_distance_m = orbit->distance_m = fmaxf(orbit->wanted_m, orbit->least_m);
    orbit->follow_mps = (Vec3){ 0, 0, 0 };
}

void orbit_step(Orbit *orbit, Vec3 feet, float dt_s) {
    orbit->prev = orbit->follow;
    orbit->prev_distance_m = orbit->distance_m;
    const Vec2 goal = where_to_stand(orbit, feet);
    const float per_s = FOLLOW_PER_S * USUAL_M / orbit->distance_m;
    spring_step(&orbit->follow.x, &orbit->follow_mps.x, goal.x, per_s, dt_s);
    spring_step(&orbit->follow.y, &orbit->follow_mps.y, goal.y, per_s, dt_s);
    const float near = fmaxf(USUAL_M / orbit->distance_m, 1);
    spring_step(&orbit->follow.z, &orbit->follow_mps.z, feet.z, FOLLOW_UP_PER_S * near * near,
                dt_s);
    orbit->distance_m =
        lerpf(fmaxf(orbit->wanted_m, orbit->least_m), orbit->distance_m, expf(-ZOOM_PER_S * dt_s));
}

/* The camera stands still while she walks about in the middle of the picture: she moves, not the
 * world. It comes along only by as much as she is over the edge of that room. */
static Vec2 where_to_stand(const Orbit *orbit, Vec3 feet) {
    const Vec2 off = vec2_rot((Vec2){ feet.x - orbit->follow.x, feet.y - orbit->follow.y },
                              -orbit->yaw_rad); /* x: away from the camera, y: to the left */
    const float deep_m = ROOM_DEEP * (orbit->distance_m - ROOM_FROM_M),
                wide_m = ROOM_WIDE * orbit->distance_m;
    const Vec2 over = { off.x - clampf(off.x, -deep_m, deep_m),
                        off.y - clampf(off.y, -wide_m, wide_m) };
    const Vec2 move = vec2_rot(over, orbit->yaw_rad);
    return (Vec2){ orbit->follow.x + move.x, orbit->follow.y + move.y };
}

static float pitch_at(float distance_m) {
    const float share = clampf((distance_m - CLOSE_M) / (USUAL_M - CLOSE_M), 0, 1);
    return lerpf(CLOSE_PITCH_RAD, USUAL_PITCH_RAD, share);
}

void orbit_move_in(Orbit *orbit, float clicks) {
    if (clicks != 0 && orbit->least_m > orbit->wanted_m) {
        orbit->wanted_m = orbit->distance_m; /* a click goes from what he sees */
    }
    orbit->wanted_m = clampf(orbit->wanted_m * powf(PER_CLICK, -clicks), NEAREST_M, FARTHEST_M);
}

void orbit_next_stage(Orbit *orbit) {
    orbit->stage = (orbit->stage + 1) % ORBIT_DISTANCES;
    orbit->wanted_m = STAGES_M[orbit->stage];
}

OrbitView orbit_view(const Orbit *orbit, const Terrain *terrain, float alpha) {
    Vec3 target = vec3_lerp(orbit->prev, orbit->follow, alpha);
    target.z += LOOK_HEIGHT_M;
    const float distance_m = lerpf(orbit->prev_distance_m, orbit->distance_m, alpha);
    const float yaw = orbit->yaw_rad;
    const float pitch = orbit->held_pitch > 0 ? orbit->held_pitch : pitch_at(distance_m);
    const Vec3 fwd = { cosf(yaw) * cosf(pitch), sinf(yaw) * cosf(pitch), -sinf(pitch) };
    OrbitView view;
    view.eye = vec3_sub(target, vec3_scale(fwd, distance_m));
    view.eye.z += lift_over_ground(terrain, target, view.eye);
    view.fwd = vec3_norm(vec3_sub(target, view.eye));
    view.right = vec3_norm(vec3_cross(view.fwd, (Vec3){ 0, 0, 1 }));
    view.up = vec3_cross(view.right, view.fwd);
    view.far_m = vec3_len(vec3_sub(target, view.eye));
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
