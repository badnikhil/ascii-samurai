#include "orbit.h"

#include "spring.h"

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
#define ZOOM_PER_S 14.0f
/* looking up: it stands so low behind her, and she comes down to the foot of the picture */
#define LOW_PITCH_RAD 0.044f /* 2.5 degrees */
#define LOW_TILT_RAD 0.110f
#define LOOK_UP_PER_S 5.0f
/* at fireworks: her feet are at the foot of the picture, and the lens is so wide that they fill the
 * upper half of it, from beside the tubes and from the village */
#define SHOW_FILLS_M 62.0f
#define SHOW_WIDEST 0.80f
#define SHOW_NARROWEST 0.34f
#define SHOW_BELOW_RAD 0.05f /* the ground under her */
#define SHOW_SHE_M 4.8f      /* the picture is so many metres high where she stands, halved */
#define SHOW_PER_S 3.5f
#define CLEAR_OF_GROUND_M 0.30f
#define EYE_ROUND_M 1.20f /* so near it does not come to a wall: the eaves stand out over it */
#define LEAST_ROOM_M 3.0f
#define COMES_IN_PER_S 12.0f /* before what it would run into, */
#define GOES_BACK_PER_S 1.5f /* and slowly out again: a row of trunks does not rock it */
#define WIDEST_HALF_VIEW 0.55f
#define SIGHT_SAMPLES 12 /* between her and the camera */

static const float STAGES_M[ORBIT_DISTANCES] = { USUAL_M, CLOSE_M };

static float pitch_at(float distance_m);
static float yaw_shown(const Orbit *orbit, float show);
static float share_kept(const Orbit *orbit, const Terrain *terrain, const Colliders *colliders);
static OrbitView look_from(Vec3 eye, Vec3 target, float half_view);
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
    orbit->distance_mps = 0;
}

void orbit_step(Orbit *orbit, Vec3 feet, float dt_s) {
    orbit->prev = orbit->follow;
    orbit->prev_distance_m = orbit->distance_m;
    orbit->prev_up = orbit->up;
    /* it comes in first and sinks then, or it would dip into the roof it is to stop before */
    const float is_in = clampf(1 - 12 * (orbit->wanted_short - orbit->short_by), 0, 1);
    spring_step(&orbit->up, &orbit->up_per_s, orbit->looks_up ? fmaxf(is_in, orbit->up) : 0,
                LOOK_UP_PER_S, dt_s);
    orbit->prev_show = orbit->show;
    spring_step(&orbit->show, &orbit->show_per_s, orbit->looks_up && orbit->sees_show, SHOW_PER_S,
                dt_s);
    orbit->prev_short_by = orbit->short_by;
    spring_step(&orbit->short_by, &orbit->short_per_s, orbit->wanted_short,
                orbit->wanted_short > orbit->short_by ? COMES_IN_PER_S : GOES_BACK_PER_S, dt_s);
    const float per_s = FOLLOW_PER_S * USUAL_M / orbit->distance_m;
    spring_step(&orbit->follow.x, &orbit->follow_mps.x, feet.x, per_s, dt_s);
    spring_step(&orbit->follow.y, &orbit->follow_mps.y, feet.y, per_s, dt_s);
    const float near = fmaxf(USUAL_M / orbit->distance_m, 1);
    spring_step(&orbit->follow.z, &orbit->follow_mps.z, feet.z, FOLLOW_UP_PER_S * near * near,
                dt_s);
    const float wanted_m = fmaxf(orbit->wanted_m, orbit->least_m) * (1 - orbit->nearer);
    spring_step(&orbit->distance_m, &orbit->distance_mps, wanted_m, ZOOM_PER_S, dt_s);
}

void orbit_keep_clear(Orbit *orbit, const Terrain *terrain, const Colliders *colliders) {
    orbit->wanted_short = 0;
    if (!orbit->looks_up) {
        return;
    }
    Orbit whole = *orbit; /* as if nothing were in the way: where it is, and where it is going */
    whole.short_by = whole.prev_short_by = 0;
    const float now = share_kept(&whole, terrain, colliders);
    whole.up = 1;
    orbit->wanted_short = 1 - fminf(now, share_kept(&whole, terrain, colliders));
}

static float share_kept(const Orbit *orbit, const Terrain *terrain, const Colliders *colliders) {
    const OrbitView view = orbit_view(orbit, terrain, 1);
    const Vec3 her = vec3_add(orbit->follow, (Vec3){ 0, 0, LOOK_HEIGHT_M });
    const ShapePath path = { her, vec3_sub(view.eye, her), EYE_ROUND_M };
    ColliderHit hit;
    return colliders_sweep(colliders, &path, 0, &hit)
               ? clampf(hit.share, LEAST_ROOM_M / view.far_m, 1)
               : 1;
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

static float yaw_shown(const Orbit *orbit, float show) {
    return orbit->yaw_rad + show * remainderf(orbit->show_yaw_rad - orbit->yaw_rad, TAU_F);
}

void orbit_move_in(Orbit *orbit, float clicks) {
    orbit->wanted_m = clampf(orbit->wanted_m * powf(PER_CLICK, -clicks), NEAREST_M, FARTHEST_M);
}

void orbit_next_stage(Orbit *orbit) {
    orbit->stage = (orbit->stage + 1) % ORBIT_DISTANCES;
    orbit->wanted_m = STAGES_M[orbit->stage];
}

float orbit_pitch(const Orbit *orbit) {
    return orbit->held_pitch > 0 ? orbit->held_pitch : pitch_at(orbit->distance_m);
}

OrbitView orbit_view(const Orbit *orbit, const Terrain *terrain, float alpha) {
    if (orbit->tripod.stands) {
        const OrbitTripod *prev = &orbit->tripod_prev, *now = &orbit->tripod;
        OrbitView view = look_from(vec3_lerp(prev->eye, now->eye, alpha),
                                   vec3_lerp(prev->to, now->to, alpha),
                                   lerpf(prev->half_view, now->half_view, alpha));
        view.focus_m = lerpf(prev->focus_m, now->focus_m, alpha);
        return view;
    }
    Vec3 target = vec3_lerp(orbit->prev, orbit->follow, alpha);
    target.z += LOOK_HEIGHT_M;
    const float kick = lerpf(orbit->prev_kick, orbit->kick, alpha);
    const float show = lerpf(orbit->prev_show, orbit->show, alpha);
    const float wide =
        clampf(SHOW_FILLS_M / fmaxf(orbit->show_far_m, 1), SHOW_NARROWEST, SHOW_WIDEST);
    const float distance_m = lerpf(
        lerpf(orbit->prev_distance_m, orbit->distance_m, alpha) * (1 - kick),
        SHOW_SHE_M / wide, show);
    const float room = 1 - lerpf(orbit->prev_short_by, orbit->short_by, alpha);
    const float yaw = yaw_shown(orbit, show) - (1 - alpha) * orbit->turned_rad;
    const float share = lerpf(orbit->prev_up, orbit->up, alpha), held = orbit->held_pitch;
    const float pitch =
        held < 0 ? 0 : lerpf(held > 0 ? held : pitch_at(distance_m), LOW_PITCH_RAD, share);
    const float tilt = lerpf(held < 0 ? -held : LOW_TILT_RAD * share,
                             atanf(wide) - SHOW_BELOW_RAD, show);
    const Vec3 fwd = { cosf(yaw) * cosf(pitch), sinf(yaw) * cosf(pitch), -sinf(pitch) };
    Vec3 eye = vec3_sub(target, vec3_scale(fwd, distance_m * room));
    eye.z += lift_over_ground(terrain, target, eye);
    const float half_view =
        lerpf(fminf(ORBIT_HALF_VIEW / room, WIDEST_HALF_VIEW), wide, show);
    OrbitView view = look_from(eye, target, half_view);
    const Vec3 fwd_before = view.fwd;
    view.fwd = vec3_add(vec3_scale(fwd_before, cosf(tilt)), vec3_scale(view.up, sinf(tilt)));
    view.up = vec3_cross(view.right, view.fwd);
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
    return vec2_rot(move, yaw_shown(orbit, orbit->show) - PI_F / 2);
}

Vec2 orbit_from_ground(const Orbit *orbit, Vec2 way) {
    return vec2_rot(way, PI_F / 2 - yaw_shown(orbit, orbit->show));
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
