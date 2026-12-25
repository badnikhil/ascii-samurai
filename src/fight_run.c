#include "fight_run.h"

#include "hero_shape.h"

#define FROM_MPS 1.5f
#define ALL_MPS 3.0f
#define COMES_PER_S 5.0f
#define RISES_M 0.032f /* and sinks by as much: 6 to 7 cm in all */
#define SHOULDERS_RAD 0.24f
#define ARMS_RADPS 30.0f /* her sword in her arms goes up and down with this */
#define ARMS_DAMPED 0.8f

void fight_run_step(FighterRun *run, const FighterFoot foot[SIDE_COUNT], float mps, float carries,
                    float dt_s) {
    const float wants = shape_smooth(FROM_MPS, ALL_MPS, mps);
    run->share += clampf(wants - run->share, -COMES_PER_S * dt_s, COMES_PER_S * dt_s);
    /* the foot that comes down next tells the time */
    int32_t next = -1;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float left_s = foot[side].left_s;
        if (left_s > 0 && (next < 0 || left_s < foot[next].left_s)) {
            next = side;
        }
    }
    if (next >= 0) {
        if (run->side != 1 - next || run->beat >= 1) { /* the other one has just come down */
            run->side = 1 - next;
            run->beat_s = foot[next].left_s;
        }
        run->beat = clampf(1 - foot[next].left_s / fmaxf(run->beat_s, 0.01f), 0, 1);
    }
    const float was_m = run->up_m, was_mps = run->up_mps;
    run->up_m = RISES_M * run->share * cosf(TAU_F * run->beat);
    run->up_mps = dt_s > 0 ? (run->up_m - was_m) / dt_s : 0;
    run->chest_rad = SHOULDERS_RAD * run->share * side_sign(run->side) * cosf(PI_F * run->beat);
    /* the sword is a weight on the springs of his arms; it feels how his body speeds up */
    const float w = ARMS_RADPS * sqrtf(clampf(carries, 0.2f, 1.5f));
    const float pull = -w * w * run->carried_m - 2 * ARMS_DAMPED * w * run->carried_mps;
    run->carried_mps += pull * dt_s - (run->up_mps - was_mps);
    run->carried_m = clampf(run->carried_m + run->carried_mps * dt_s, -0.09f, 0.09f);
}
