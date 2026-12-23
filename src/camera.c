#include "camera.h"

#include <math.h>

#include "clock.h"

/* All springs are critically damped: the fastest that never swing past their target. */
#define FOLLOW_PER_S 6.0f /* 2 % of the way left after 1 s */
#define GROUND_PER_S 4.0f /* slower: bumps a few metres long pass under a level camera */
/* The ground is read this far ahead, which is how far such a spring trails a steady climb. */
#define GROUND_AHEAD_S (2 / GROUND_PER_S)
#define ZOOM_GLIDE_STEPS ((int32_t)(CAMERA_ZOOM_GLIDE_S * SIM_HZ))
#define CUT_BEYOND_MPS 100.0f /* faster than any body here: she was put somewhere else */
/* On cliffs and in long falls the ground's spring is too slow; she stays this near her row. */
#define STRAY_MAX_OF_HEIGHT 0.2f

static float zoom_step(CameraRig *c);
static Vec2 lead_for(Vec2 vel_mps);
static float part_of_full_speed(float speed_mps);
static void spring_step(float *value, float *rate, float target, float omega_per_s);
static CameraPose pose_at(const CameraRig *c, float alpha);
static Camera camera_of(const CameraRig *c, const CameraShot *shot, float cells_per_metre);

void camera_init(CameraRig *c, float ground_m, ViewKind view, float cells_per_metre) {
    CameraPose rest = { .ground_m = ground_m, .cells_per_metre = cells_per_metre };
    *c = (CameraRig){ .now = rest,
                      .prev = rest,
                      .view = view,
                      .cells_per_metre = cells_per_metre,
                      .look_ahead = c->look_ahead };
}

void camera_glide_to_zoom(CameraRig *c, float cells_per_metre) {
    c->cells_per_metre = cells_per_metre;
    c->zoom_from = c->now.cells_per_metre;
    c->zoom_steps_left = ZOOM_GLIDE_STEPS;
}

void camera_cut_to(CameraRig *c, ViewKind view, float cells_per_metre) {
    c->view = view;
    c->cells_per_metre = cells_per_metre;
    c->now.cells_per_metre = c->prev.cells_per_metre = cells_per_metre;
    c->zoom_steps_left = 0;
}

void camera_step(CameraRig *c, ViewKind view, const Terrain *terrain, const Entity *hero) {
    /* measured, not hero->vel: walking against the edge of the world is standing still */
    Vec2 vel = vec2_scale((Vec2){ hero->pos.x - hero->prev.x, hero->pos.y - hero->prev.y }, SIM_HZ);
    if (vec2_len(vel) > CUT_BEYOND_MPS) {
        camera_init(c, terrain_height(terrain, hero->pos.x, hero->pos.y), view, c->cells_per_metre);
        return;
    }
    float ahead_m = terrain_height(terrain, hero->pos.x + vel.x * GROUND_AHEAD_S,
                                   hero->pos.y + vel.y * GROUND_AHEAD_S);
    if (view == VIEW_SIDE) {
        vel.y = 0; /* north is into the screen */
    }
    CameraPose *now = &c->now, *rate = &c->rate;
    if (view != c->view) {
        now->lift += view_of(view)->hero_row - view_of(c->view)->hero_row;
        c->vel_mps.y = vel.y;
        c->view = view;
    }
    c->prev = *now;
    rate->slip_m = vec2_add(rate->slip_m, vec2_sub(vel, c->vel_mps));
    c->vel_mps = vel;
    Vec2 lead = lead_for(vel);
    spring_step(&now->slip_m.x, &rate->slip_m.x, 0, FOLLOW_PER_S);
    spring_step(&now->slip_m.y, &rate->slip_m.y, 0, FOLLOW_PER_S);
    spring_step(&now->lead.x, &rate->lead.x, lead.x, FOLLOW_PER_S);
    spring_step(&now->lead.y, &rate->lead.y, lead.y, FOLLOW_PER_S);
    spring_step(&now->lift, &rate->lift, 0, FOLLOW_PER_S);
    spring_step(&now->ground_m, &rate->ground_m, ahead_m, GROUND_PER_S);
    now->cells_per_metre = zoom_step(c);
}

Camera camera_view(const CameraRig *c, const CameraShot *shot) {
    return camera_of(c, shot, pose_at(c, shot->alpha).cells_per_metre);
}

Camera camera_view_after_zoom(const CameraRig *c, const CameraShot *shot) {
    return camera_of(c, shot, c->cells_per_metre);
}

/* eased at both ends; in equal steps of ratio, not of size, so near and far zoom alike */
static float zoom_step(CameraRig *c) {
    if (c->zoom_steps_left <= 1) {
        c->zoom_steps_left = 0;
        return c->cells_per_metre;
    }
    c->zoom_steps_left--;
    float t = 1 - (float)c->zoom_steps_left / (float)ZOOM_GLIDE_STEPS;
    float eased = t * t * (3 - 2 * t);
    return c->zoom_from * powf(c->cells_per_metre / c->zoom_from, eased);
}

/* she stands back from where she is going */
static Vec2 lead_for(Vec2 vel_mps) {
    return (Vec2){ -part_of_full_speed(vel_mps.x), -part_of_full_speed(vel_mps.y) };
}

static float part_of_full_speed(float speed_mps) {
    return clampf(speed_mps / CAMERA_LOOK_AHEAD_SPEED_MPS, -1, 1);
}

/* one step of the exact solution, so it is stable at any stiffness */
static void spring_step(float *value, float *rate, float target, float omega_per_s) {
    float decay = expf(-omega_per_s * SIM_DT_S), away = *value - target;
    float pull = (*rate + omega_per_s * away) * SIM_DT_S;
    *value = target + (away + pull) * decay;
    *rate = (*rate - omega_per_s * pull) * decay;
}

static CameraPose pose_at(const CameraRig *c, float alpha) {
    const CameraPose *a = &c->prev, *b = &c->now;
    return (CameraPose){ vec2_lerp(a->slip_m, b->slip_m, alpha), vec2_lerp(a->lead, b->lead, alpha),
                         lerpf(a->lift, b->lift, alpha), lerpf(a->ground_m, b->ground_m, alpha),
                         lerpf(a->cells_per_metre, b->cells_per_metre, alpha) };
}

static Camera camera_of(const CameraRig *c, const CameraShot *shot, float cells_per_metre) {
    CameraPose pose = pose_at(c, shot->alpha);
    float width_m = shot->screen_w_c / cells_per_metre;
    float height_m = shot->screen_h_c / cells_per_metre;
    float stray_m = STRAY_MAX_OF_HEIGHT * height_m;
    float right_m = pose.slip_m.x + pose.lead.x * c->look_ahead * width_m;
    float up_m = pose.slip_m.y + (pose.lead.y * c->look_ahead + pose.lift) * height_m;
    Vec3 look_at = { shot->hero.x - right_m, shot->hero.y,
                     clampf(pose.ground_m, shot->hero.z - stray_m, shot->hero.z + stray_m) };
    if (shot->view == VIEW_SIDE) {
        look_at.z -= up_m;
    } else {
        look_at.y -= up_m;
    }
    return (Camera){ look_at, look_at, cells_per_metre };
}
