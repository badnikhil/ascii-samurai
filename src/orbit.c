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
/* at USUAL_M; nearer it is faster: she must not outrun the picture */
#define FOLLOW_PER_S 9.0f
/* slower: steps and bumps do not shake the picture; but close to her a jump would leave it */
#define FOLLOW_UP_PER_S 5.0f
#define ZOOM_PER_S 7.0f
#define CLEAR_OF_GROUND_M 0.30f
#define SIGHT_SAMPLES 12 /* between her and the camera */

static const float STAGES_M[ORBIT_DISTANCES] = { USUAL_M, CLOSE_M };

static float pitch_at(float distance_m);
static OrbitView look_from(Vec3 eye, Vec3 target, float half_view);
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
    const float per_s = FOLLOW_PER_S * USUAL_M / orbit->distance_m;
    spring_step(&orbit->follow.x, &orbit->follow_mps.x, feet.x, per_s, dt_s);
    spring_step(&orbit->follow.y, &orbit->follow_mps.y, feet.y, per_s, dt_s);
    const float near = fmaxf(USUAL_M / orbit->distance_m, 1);
    spring_step(&orbit->follow.z, &orbit->follow_mps.z, feet.z, FOLLOW_UP_PER_S * near * near,
                dt_s);
    orbit->distance_m =
        lerpf(fmaxf(orbit->wanted_m, orbit->least_m), orbit->distance_m, expf(-ZOOM_PER_S * dt_s));
}

void orbit_watch(Orbit *orbit, const Orbit *from, float per_s, float dt_s) {
    const float yaw = orbit->yaw_rad;
    orbit->prev = orbit->follow;
    orbit->prev_distance_m = orbit->distance_m;
    orbit->wanted_m = from->wanted_m;
    if (orbit->held_pitch <= 0) { /* it begins to watch: there at once */
        *orbit = *from;
        orbit->prev = orbit->follow;
        orbit->distance_m = orbit->prev_distance_m = from->wanted_m;
        return;
    }
    spring_step(&orbit->follow.x, &orbit->follow_mps.x, from->follow.x, per_s, dt_s);
    spring_step(&orbit->follow.y, &orbit->follow_mps.y, from->follow.y, per_s, dt_s);
    spring_step(&orbit->follow.z, &orbit->follow_mps.z, from->follow.z, per_s, dt_s);
    spring_step(&orbit->yaw_rad, &orbit->yaw_radps, yaw + remainderf(from->yaw_rad - yaw, TAU_F),
                per_s, dt_s);
    spring_step(&orbit->held_pitch, &orbit->pitch_radps, from->held_pitch, per_s, dt_s);
    spring_step(&orbit->distance_m, &orbit->distance_mps, from->wanted_m, per_s, dt_s);
    orbit->turned_rad = orbit->yaw_rad - yaw;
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
    if (orbit->tripod.stands) {
        return look_from(vec3_lerp(orbit->tripod_prev.eye, orbit->tripod.eye, alpha),
                         vec3_lerp(orbit->tripod_prev.to, orbit->tripod.to, alpha),
                         orbit->tripod.half_view);
    }
    Vec3 target = vec3_lerp(orbit->prev, orbit->follow, alpha);
    target.z += LOOK_HEIGHT_M;
    const float distance_m = lerpf(orbit->prev_distance_m, orbit->distance_m, alpha);
    const float yaw = orbit->yaw_rad - (1 - alpha) * orbit->turned_rad;
    const float pitch = orbit->held_pitch != 0 ? fmaxf(orbit->held_pitch, 0) : pitch_at(distance_m);
    const Vec3 fwd = { cosf(yaw) * cosf(pitch), sinf(yaw) * cosf(pitch), -sinf(pitch) };
    Vec3 eye = vec3_sub(target, vec3_scale(fwd, distance_m));
    eye.z += lift_over_ground(terrain, target, eye);
    OrbitView view = look_from(eye, target, ORBIT_HALF_VIEW);
    if (orbit->held_pitch < 0) {
        const float up = -orbit->held_pitch;
        view.fwd = (Vec3){ cosf(yaw) * cosf(up), sinf(yaw) * cosf(up), sinf(up) };
        view.up = vec3_cross(view.right, view.fwd);
    }
    return view;
}

static OrbitView look_from(Vec3 eye, Vec3 target, float half_view) {
    OrbitView view = { .eye = eye, .half_view = half_view };
    view.fwd = vec3_norm(vec3_sub(target, view.eye));
    view.right = vec3_norm(vec3_cross(view.fwd, (Vec3){ 0, 0, 1 }));
    view.up = vec3_cross(view.right, view.fwd);
    view.far_m = vec3_len(vec3_sub(target, view.eye));
    return view;
}

Vec2 orbit_to_ground(const Orbit *orbit, Vec2 move) {
    return vec2_rot(move, orbit->yaw_rad - PI_F / 2);
}

Vec2 orbit_from_ground(const Orbit *orbit, Vec2 way) {
    return vec2_rot(way, PI_F / 2 - orbit->yaw_rad);
}

Mat4 orbit_matrix(const OrbitView *view, Vec3 origin, float aspect) {
    const Mat4 look = mat4_look(vec3_sub(view->eye, origin), view->fwd, view->up);
    const Mat4 lens = mat4_perspective(view->half_view, aspect, ORBIT_NEAR_M, ORBIT_FAR_M);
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
