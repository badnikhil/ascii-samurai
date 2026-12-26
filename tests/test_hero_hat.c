/* The hat on her head: it lags behind a head that starts, and comes to rest again. */
#include "check.h"

#include "hero_hat.h"

#define STEP_S (1.0 / 144)

/* her head goes along x at `mps` for so many pictures; returns the furthest tilt towards -x */
static float carried(HatSway *sway, BodyPose *pose, float mps, int32_t pictures) {
    float most_back = 0;
    for (int32_t i = 0; i < pictures; i++) {
        pose->joint[JOINT_HEAD].x += mps * (float)STEP_S;
        hero_hat_sway(sway, pose, sway->then_s + STEP_S);
        most_back = fmaxf(most_back, -sway->turn.y); /* about y, against the clock: x sinks */
    }
    return most_back;
}

TEST(her_hat_lags_when_she_starts_and_comes_to_rest) {
    BodyPose pose = { 0 };
    for (int32_t i = 0; i < TURNS_NEVER + 1; i++) {
        pose.axes[i] = (BodyAxes){ { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    }
    HatSway sway = { .then_s = 0 };
    CHECK_NEAR(carried(&sway, &pose, 0, 20), 0, 1e-6);
    const float back = carried(&sway, &pose, 3, 40);
    CHECK(back > 0.08f);
    CHECK(back < 0.40f);
    carried(&sway, &pose, 3, 300);
    CHECK_NEAR(vec3_len(sway.turn), 0, 0.002);
    hero_hat_sway(&sway, &pose, sway.then_s + 5); /* after a jump of the time it sits straight */
    CHECK_NEAR(vec3_len(sway.turn), 0, 0);
}
