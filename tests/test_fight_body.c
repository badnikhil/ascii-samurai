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

static float leap_m(const Fighter *f) { /* of what goes farthest within a step */
    float most_m = vec3_len(vec3_sub(f->sword.pose.guard, f->sword.prev.guard));
    for (int32_t k = 0; k < JOINT_COUNT; k++) {
        most_m = fmaxf(most_m, vec3_len(vec3_sub(f->body.joint[k], f->body.prev[k])));
    }
    return most_m;
}

/* he is hurled away and his sword another way; he gets up, goes there, and takes it */
TEST(his_sword_whirls_away_sticks_and_he_takes_it_again) {
    FighterWish wish[2];
    REQUIRE(set_out(3, wish));
    wish[0].pose.fwd = (Vec3){ 0, 0, -1 };
    Fighter *he = &fight.all[1];
    fight_step(&fight, wish, &land, DT_S);
    const Vec3 sticks = { 34.6f, 33.2f, 0 };
    const KatanaPose held = he->sword.pose;
    fight_throw(&fight, 1, (Vec3){ 5, 0.4f, 3 }, (Vec3){ -0.4f, 1.5f, 0.5f });
    fight_disarm(&fight, 1, sticks, 0.9f);
    float sank_m = 9, worst_m = 0, taken_s = -1, turned = 0, landed_s = -1, stands_s = -1;
    Vec3 fwd = held.axes.fwd;
    for (int32_t step = 0; step < 60 * 14 && stands_s < 0; step++) {
        const float t = (float)step * DT_S;
        wish[1].at = -1;
        wish[1].face_rad = 0;
        wish[1].go_mps = (Vec2){ 0, 0 };
        if (he->phase == PHASE_FALLS && he->fall.rests) {
            fight_rise(&fight, 1, &land, 1.6f);
        } else if (he->phase == PHASE_GUARD && he->sword.where == SWORD_LIES) {
            const Vec2 off = { he->sword.pose.guard.x - he->hips.x,
                               he->sword.pose.guard.y - he->hips.y };
            const float far_m = vec2_len(off);
            wish[1].face_rad = atan2f(off.y, off.x);
            wish[1].go_mps = vec2_scale(off, far_m > 0.35f ? 0.7f / far_m : 0);
            taken_s = fight_take(&fight, 1) ? t : taken_s;
        }
        fight_step(&fight, wish, &land, DT_S);
        const Vec3 now = he->sword.pose.axes.fwd;
        turned += landed_s < 0 ? acosf(clampf(vec3_dot(fwd, now), -1, 1)) : 0;
        fwd = now;
        for (int32_t i = 0; i < fight.event_count && landed_s < 0; i++) {
            if (fight.event[i].with == MEETS_GROUND && he->sword.where == SWORD_FLIES) {
                landed_s = t;
                sank_m = fight.event[i].at.z;
            }
        }
        if (he->phase != PHASE_FALLS && leap_m(he) > worst_m) {
            worst_m = leap_m(he);
        }
        stands_s = taken_s > 0 && fighter_is_free(he) ? t : stands_s;
    }
    check_so(fabsf(landed_s - 0.9f) < 0.04f, "s: it comes down", landed_s);
    check_so(fabsf(sank_m) < 0.02f, "m: where it goes in", sank_m);
    check_so(turned > TAU_F && turned < 2 * TAU_F + PI_F, "rad it turned", turned);
    check_so(taken_s > 0, "s: he takes it", taken_s);
    check_so(stands_s > taken_s + 0.5f && stands_s < taken_s + 1.6f, "s: on guard", stands_s);
    check_so(worst_m < 0.16f, "m: the farthest leap in a step", worst_m);
    for (int32_t step = 0; step < 60; step++) {
        fight_step(&fight, wish, &land, DT_S);
    }
    const MovePose rests = move_posture(POSTURE_MIDDLE);
    check_so(fabsf(he->sword.pose.axes.fwd.z - rests.fwd.z) < 0.1f, "his point", point_m(he));
    CHECK(he->grip[SIDE_LEFT] >= 1 && he->grip[SIDE_RIGHT] >= 1);
}

/* A push takes him at the trunk. He flew as if he sat on a chair: all of him went equally fast. */
TEST(hurled_off_his_feet_his_limbs_trail) {
    REQUIRE(land.posts_x > 0 || terrain_init(&land, 64, 64));
    float trails_m = 0, apart_m = 0;
    fight_begin(&fight, 4);
    const FighterMake make = man_of(BANDIT_THROWER);
    fight_add(&fight, &make, &land, (Vec2){ 32, 32 }, PI_F);
    const Fighter *he = &fight.all[0];
    const Vec3 from = he->body.joint[JOINT_PELVIS];
    fight_throw(&fight, 0, (Vec3){ 5, 0, 3.8f }, (Vec3){ 0, 1.4f, 0 }); /* on his back */
    CHECK(he->grip[SIDE_LEFT] == 0 && he->grip[SIDE_RIGHT] == 1);
    const FighterWish none = { .at = -1 };
    for (int32_t step = 0; step < 36; step++) {
        fight_step(&fight, &none, &land, DT_S);
        const Vec3 *at = he->body.joint;
        trails_m = fmaxf(trails_m, at[JOINT_HIP].x - at[JOINT_ANKLE].x);
        apart_m = fmaxf(apart_m, vec3_len(vec3_sub(at[JOINT_WRIST], at[JOINT_WRIST + 1])));
    }
    const float flew_mps = (he->body.joint[JOINT_PELVIS].x - from.x) / (36 * DT_S);
    printf("hurled: legs trail %.2f m, hands %.2f m apart\n", (double)trails_m, (double)apart_m);
    CHECK(trails_m > 0.45f);
    CHECK(apart_m > 0.6f);
    CHECK_NEAR(flew_mps, 5, 0.6f); /* and all of him as fast as he was hurled */
}
