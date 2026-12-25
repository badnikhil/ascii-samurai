/* The weight in a run: the body sinks on every foot that takes it, the shoulders turn against the
 * legs, a heavy sword comes after the body, and nothing of it is left when he stands. */
#include <math.h>

#include "bandits.h"
#include "check.h"
#include "fighter.h"

#define DT_S (1.0f / 60)

static Terrain land;
static Fight fight;

TEST(a_heavy_man_runs_with_weight_and_does_not_glide) {
    REQUIRE(land.posts_x > 0 || terrain_init(&land, 64, 64));
    const FighterMake heavy = { .build = bandit_build(BANDIT_HEAVY),
                                .body_kg = 98,
                                .blade_m = bandit_blade_m(BANDIT_HEAVY),
                                .hilt_m = bandit_hilt_m(BANDIT_HEAVY),
                                .sword_kg = 2.1f,
                                .strength = 1.7f,
                                .quick = 0.78f,
                                .firm = 3 };
    fight_begin(&fight, 3);
    fight_add(&fight, &heavy, &land, (Vec2){ 44, 32 }, PI_F);
    const Fighter *he = &fight.all[0];
    float low_m = 9, high_m = 0, sword_low_m = 9, sword_high_m = 0, chest[2] = { 9, -9 };
    float body_v = 0, sword_v = 0, both = 0, body_was = 0, sword_was = 0;
    float stance_m = 0, air_m = 0;
    int32_t stance_steps = 0, air_steps = 0;
    for (int32_t step = 0; step < 300; step++) {
        const FighterWish wish = { .at = -1,
                                   .face_rad = PI_F,
                                   .go_mps = { step < 170 ? -3.5f : 0, 0 },
                                   .hurry = 1,
                                   .posture = POSTURE_HIGH };
        fight_step(&fight, &wish, &land, DT_S);
        const float body_m = he->hips.z, sword_m = he->sword.pose.guard.z;
        if (step > 80 && step < 165) {
            low_m = fminf(low_m, body_m);
            high_m = fmaxf(high_m, body_m);
            sword_low_m = fminf(sword_low_m, sword_m);
            sword_high_m = fmaxf(sword_high_m, sword_m);
            chest[0] = fminf(chest[0], he->chest_rad);
            chest[1] = fmaxf(chest[1], he->chest_rad);
            const float b = body_m - body_was, s = sword_m - sword_was;
            body_v += b * b;
            sword_v += s * s;
            both += b * s;
            const bool flies = he->foot[0].left_s > 0 && he->foot[1].left_s > 0;
            *(flies ? &air_m : &stance_m) += body_m;
            *(flies ? &air_steps : &stance_steps) += 1;
        }
        body_was = body_m;
        sword_was = sword_m;
    }
    CHECK(high_m - low_m > 0.05f && high_m - low_m < 0.10f);
    CHECK(air_steps > 5 && air_m / (float)air_steps > stance_m / (float)stance_steps + 0.01f);
    CHECK(chest[1] - chest[0] > 0.25f);
    /* with the body, not against it, and not quite at the same time */
    const float together = both / sqrtf(body_v * sword_v);
    CHECK(together > 0.45f && together < 0.97f);
    CHECK(sword_high_m - sword_low_m > 0.05f && sword_high_m - sword_low_m < 0.13f);
    CHECK_NEAR(he->run.share, 0, 1e-6f);
    CHECK_NEAR(he->run.up_m, 0, 1e-6f);
    CHECK_NEAR(he->run.carried_m, 0, 1e-4f);
}
