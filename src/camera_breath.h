/* camera_breath: the camera of the world view comes nearer while her sword is out or she has stood
 * for some seconds, and goes back while she runs, so that the land shows. It only says how much; it
 * never turns the camera, and it reads the simulation without changing it. */
#ifndef CAMERA_BREATH_H
#define CAMERA_BREATH_H
#include <stdbool.h>
#include <stdint.h>

struct Sim;

typedef struct {      /* the settings; all 0: it does not breathe */
    int32_t near_pct; /* with the sword out, or standing: so much nearer, % of the distance */
    int32_t far_pct;  /* at a run: so much farther */
    bool kicks;       /* a hard blow gives it a small push */
} CameraBreathWish;

typedef struct { /* begins zeroed */
    CameraBreathWish wish;
    float nearer, per_s; /* the share of the distance it has come nearer; below 0 farther */
    int32_t stood_steps;
} CameraBreath;

/* after a step of the simulation */
void camera_breath_step(CameraBreath *breath, const struct Sim *sim);
/* the distance is somebody else's now: 0 at once. Whoever calls it glides from where it was. */
void camera_breath_stop(CameraBreath *breath);
/* the share of the distance that a hard blow, `blow_steps` steps ago counted from 1, pushes it
 * nearer; 0: there was none */
float camera_breath_kick(const CameraBreath *breath, int32_t blow_steps);
#endif
