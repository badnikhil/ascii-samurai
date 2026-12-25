/* What the bodies of a fight do besides cutting: no body closes on a blade that is between its
 * limbs, and whoever turns looks first. */
#include <math.h>
#include <stdio.h>

#include "bandits.h"
#include "check.h"
#include "fighter.h"

#define DT_S (1.0f / 60)

static Terrain land;
static Fight fight;

static FighterMake man_of(BanditKind kind) {
    return (FighterMake){ .build = bandit_build(kind),
                          .body_kg = 72,
                          .blade_m = bandit_blade_m(kind),
                          .hilt_m = bandit_hilt_m(kind),
                          .sword_kg = 1.1f,
                          .strength = 1.1f,
                          .quick = 1,
                          .firm = 3 };
}

static FighterMake legend(void) {
    FighterMake her = man_of(BANDIT_QUICK);
    her.build = HER_BUILD;
    her.legend = true;
    return her;
}

/* her sword held out level at the height of his thighs; he two paces before her */
static bool set_out(uint32_t seed, FighterWish wish[2]) {
    static const MovePose LEVEL = { { 0.45f, 0, -0.72f }, { 1, 0, 0 }, { 0, 0, -1 }, 0, 0, 0, 0 };
    if (land.posts_x == 0 && !terrain_init(&land, 64, 64)) {
        return false;
    }
    const FighterMake her = legend(), man = man_of(BANDIT_THROWER);
    fight_begin(&fight, seed);
    fight_add(&fight, &her, &land, (Vec2){ 30, 32 }, 0);
    fight_add(&fight, &man, &land, (Vec2){ 31.55f, 32 }, PI_F);
    wish[0] = (FighterWish){ .at = -1, .poses = true, .pose = LEVEL };
    wish[1] = (FighterWish){ .at = 0 };
    return true;
}

static void check_so(bool is_so, const char *what, float is) {
    if (!is_so) {
        printf("%s: %.4f\n", what, (double)is);
    }
    CHECK(is_so);
}

static float deep_m(void) {
    SteelFighter steel[2] = { 0 };
    for (int32_t i = 0; i < 2; i++) {
        const Fighter *f = &fight.all[i];
        steel[i] = (SteelFighter){ .pose = f->sword.pose,
                                   .long_m = f->make.blade_m,
                                   .body = body_shape(&f->body, NULL, &f->make.build, 0, 0, 1) };
    }
    int32_t who, whom;
    return fight_steel_depth(steel, 2, &who, &whom);
}

/* It was: his thighs closed on it and it went 41 mm into him, because of all of him only the hips
 * went back where a part of a step was not taken, and one who falls knew nothing of blades. */
TEST(no_body_closes_on_a_blade_between_its_limbs) {
    for (uint32_t seed = 0; seed < 12; seed++) {
        FighterWish wish[2];
        REQUIRE(set_out(seed, wish));
        float worst_m = 0;
        for (int32_t step = 0; step < 240; step++) {
            const float t = (float)step * DT_S, side = seed % 2 ? 1.0f : -1.0f;
            wish[1].go_mps = (Vec2){ t < 1.5f ? -0.8f : 0, side * (t < 1.5f ? 0.1f : 0.6f) };
            wish[1].face_rad = PI_F + side * t;
            wish[1].at = t < 1.5f ? 0 : -1;
            if (step == 100 + (int32_t)seed && seed % 3 == 0) {
                fight_throw(&fight, 1, (Vec3){ -1, side, 1.5f }, (Vec3){ side, 0.5f, 1 });
            }
            fight_step(&fight, wish, &land, DT_S);
            worst_m = fmaxf(worst_m, deep_m());
        }
        check_so(worst_m < 0.0055f, "metres deep", worst_m);
    }
}

TEST(whoever_turns_looks_first_then_goes_the_trunk_then_the_feet) {
    FighterWish wish[2];
    REQUIRE(set_out(1, wish));
    wish[0].pose.fwd = (Vec3){ 0, 0, -1 };
    for (int32_t step = 0; step < 30; step++) {
        fight_step(&fight, wish, &land, DT_S);
    }
    wish[1].at = -1;
    wish[1].face_rad = 0.2f; /* behind him */
    const Fighter *he = &fight.all[1];
    const float head0 = he->stance.head_rad, chest0 = he->stance.chest_rad, hips0 = he->face_rad;
    float went_s[3] = { 9, 9, 9 };
    for (int32_t step = 0; step < 150; step++) {
        fight_step(&fight, wish, &land, DT_S);
        const float went[3] = { remainderf(he->stance.head_rad - head0, TAU_F),
                                remainderf(he->stance.chest_rad - chest0, TAU_F),
                                remainderf(he->face_rad - hips0, TAU_F) };
        for (int32_t k = 0; k < 3; k++) {
            if (went_s[k] > 8 && fabsf(went[k]) > 0.17f) {
                went_s[k] = (float)step * DT_S;
            }
        }
    }
    check_so(went_s[0] + 0.05f < went_s[1], "s, the head", went_s[0]);
    check_so(went_s[1] + 0.05f < went_s[2], "s, the trunk", went_s[1]);
    check_so(went_s[2] < 1, "s, the hips", went_s[2]);
    CHECK_NEAR(remainderf(he->face_rad - 0.2f, TAU_F), 0, 0.05f);
    CHECK_NEAR(remainderf(he->stance.head_rad - 0.2f, TAU_F), 0, 0.05f);
}

static float point_m(const Fighter *f) {
    return f->sword.pose.guard.z + f->make.blade_m * f->sword.pose.axes.fwd.z;
}

TEST(in_fear_he_goes_half_a_step_back_and_his_point_sinks) {
    FighterWish wish[2];
    REQUIRE(set_out(1, wish));
    wish[0].pose.fwd = (Vec3){ 0, 0, -1 };
    wish[1].posture = POSTURE_HIGH;
    for (int32_t step = 0; step < 60; step++) {
        fight_step(&fight, wish, &land, DT_S);
    }
    const Fighter *he = &fight.all[1];
    const float x_m = he->hips.x, high_m = point_m(he);
    wish[1].fear = 1;
    for (int32_t step = 0; step < 120; step++) {
        fight_step(&fight, wish, &land, DT_S);
    }
    check_so(he->hips.x - x_m > 0.2f && he->hips.x - x_m < 0.45f, "m back", he->hips.x - x_m);
    check_so(point_m(he) < high_m - 0.8f, "m: his point", point_m(he));
    wish[1].fear = 0;
    for (int32_t step = 0; step < 120; step++) {
        fight_step(&fight, wish, &land, DT_S);
    }
    check_so(fabsf(point_m(he) - high_m) < 0.05f, "m: up again", point_m(he));
}
