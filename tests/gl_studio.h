/* gl_studio: a scene in the hidden GL window, and pictures of it with one thing or another changed.
 * For the tests of the 3D picture (gl_*.c). */
#ifndef GL_STUDIO_H
#define GL_STUDIO_H
#include <stdbool.h>
#include <stdint.h>

#include "glr.h"
#include "look_scene.h"
#include "scene.h"

#define FB_W 640
#define FB_H 360
#define SOLSTICE_DAY 172

typedef struct {
    Scene scene;
    LookScene look;
    Atlas atlas;
    Grid hud;
    GlrFrame picture;
    bool gl_open;
} Studio;

/* two pictures; too large for the stack */
extern uint8_t whole[FB_W * FB_H * 3], other[FB_W * FB_H * 3];

typedef struct { /* what differs from the scene's own picture */
    uint32_t tricks_off;
    bool no_pond, no_lamps;
    void (*edit)(LookScene *); /* does this to what is drawn */
    const float *wave_at_m;
    float back; /* so much of a step before its end */
    const float *eyes_open;
} Change;

/* False without a display (then the test is skipped) or when the shaders do not work. */
bool studio_setup(Studio *fixture, const char *scene);
void studio_teardown(Studio *fixture);
bool take(Studio *studio, Change change, uint8_t *out_px);
bool read_picture(uint8_t *out_px);
int32_t pixels_apart(const uint8_t *a, const uint8_t *b);
#endif
