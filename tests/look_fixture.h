/* look_fixture: what the tests of look share: gl_look.c, gl_look_lamps.c, gl_look_rain.c,
 * gl_look_land.c. */
#ifndef LOOK_FIXTURE_H
#define LOOK_FIXTURE_H
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "check.h"

#include "gl_studio.h"

#define GLOW 8 /* of 255: a light thing brightens all round it by less */
#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))
#define BLOCK_PX 5 /* as 16 in a picture 1080 high */

typedef struct { /* the last ones not included */
    int32_t left, top, right, bottom;
} PixelBox;

typedef Studio Lane;

static inline void go_to_hour(Studio *studio, double hour);
static inline bool meadow_setup(Studio *fixture);
static inline bool lane_setup(Studio *fixture);
static inline int32_t size_of(PixelBox box);
static inline int32_t changed_in(const uint8_t *a, const uint8_t *b, PixelBox box);
static inline PixelBox box_round(const Studio *studio, Vec3 at, int32_t half_px);
static inline void turn_to_camera(Studio *studio, float yaw_rad, float pitch_rad, float distance_m);
static inline int32_t brighter_in(const uint8_t *a, const uint8_t *b, PixelBox box);
static inline float grey_at(const uint8_t *px, int32_t x, int32_t y);
static inline float grey_of_block(const uint8_t *px, int32_t left, int32_t top);

static inline void go_to_hour(Studio *studio, double hour) {
    scene_start_at(&studio->scene, SOLSTICE_DAY, hour * 3600);
}

static inline bool meadow_setup(Studio *fixture) {
    return studio_setup(fixture, "meadow");
}

static inline bool lane_setup(Studio *fixture) {
    return studio_setup(fixture, "lane");
}

static inline int32_t size_of(PixelBox box) {
    return (box.right - box.left) * (box.bottom - box.top);
}

static inline int32_t changed_in(const uint8_t *a, const uint8_t *b, PixelBox box) {
    int32_t changed = 0;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            const size_t at = (size_t)(y * FB_W + x) * 3;
            changed += abs(a[at] - b[at]) > GLOW || abs(a[at + 2] - b[at + 2]) > GLOW;
        }
    }
    return changed;
}

/* round a place in the picture last taken; so many pixels to each side */
static inline PixelBox box_round(const Studio *studio, Vec3 at, int32_t half_px) {
    const OrbitView *view = &studio->look.camera;
    const Vec3 way = vec3_sub(at, view->eye);
    const float px_per_m = FB_H / 2 / ORBIT_HALF_VIEW / vec3_dot(way, view->fwd);
    const int32_t x = FB_W / 2 + (int32_t)(vec3_dot(way, view->right) * px_per_m);
    const int32_t y = FB_H / 2 - (int32_t)(vec3_dot(way, view->up) * px_per_m);
    CHECK(x >= half_px && y >= half_px && x + half_px <= FB_W && y + half_px <= FB_H);
    return (PixelBox){ x - half_px, y - half_px, x + half_px, y + half_px };
}

/* she goes a little way towards it and stands */
static inline void turn_to_camera(Studio *studio, float yaw_rad, float pitch_rad,
                                  float distance_m) {
    Orbit *orbit = &studio->scene.orbit;
    Input in = input_neutral();
    in.aim = (Vec2){ 0, -1 }; /* down the screen */
    for (int32_t i = 0; i < 90; i++) {
        orbit->yaw_rad = yaw_rad;
        orbit->held_pitch = pitch_rad;
        orbit->distance_m = orbit->prev_distance_m = orbit->wanted_m = distance_m;
        in.move = i < 12 ? in.aim : (Vec2){ 0, 0 };
        scene_step(&studio->scene, &in);
    }
}

/* how many pixels are clearly bluer in `a` than in `b` */
static inline int32_t brighter_in(const uint8_t *a, const uint8_t *b, PixelBox box) {
    int32_t count = 0;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            const size_t at = (size_t)(y * FB_W + x) * 3 + 2;
            count += a[at] > b[at] + 40;
        }
    }
    return count;
}

static inline float grey_at(const uint8_t *px, int32_t x, int32_t y) {
    const uint8_t *at = px + (size_t)(y * FB_W + x) * 3;
    return 0.299f * at[0] + 0.587f * at[1] + 0.114f * at[2];
}

static inline float grey_of_block(const uint8_t *px, int32_t left, int32_t top) {
    float sum = 0;
    for (int32_t i = 0; i < BLOCK_PX * BLOCK_PX; i++) {
        sum += grey_at(px, left + i % BLOCK_PX, top + i / BLOCK_PX);
    }
    return sum / (BLOCK_PX * BLOCK_PX);
}
#endif
