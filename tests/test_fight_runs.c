/* Men who come running: what the story asks of them, with whole fighters. They get there in time,
 * stand where they should, never go against their own wish, and no foot flies. */
#include <math.h>
#include <stdio.h>

#include "bandits.h"
#include "check.h"
#include "fighter.h"
#include "rng.h"

#define DT_S (1.0f / 60)
#define MEN 24

typedef struct {
    Vec2 from, to;
    float mps, brakes_per_s, brakes_before_m, near_m; /* near_m: there he wants nothing more */
    float face_rad;                                   /* as he begins */
    bool faces_on; /* he goes on facing beyond `to`, whatever way he goes */
    Vec2 beyond;
    bool runs_past; /* he is not to stop there */
} Way;

typedef struct {
    float stands_s, past_m, beside_m, against_s, foot_mps;
} Went;

static Terrain land;
static Fight fight;

static FighterMake man_of(BanditKind kind) {
    return (FighterMake){ .build = bandit_build(kind),
                          .body_kg = 75,
                          .blade_m = bandit_blade_m(kind),
                          .hilt_m = bandit_hilt_m(kind),
                          .sword_kg = kind == BANDIT_HEAVY ? 2.1f : 1.1f,
                          .strength = kind == BANDIT_HEAVY ? 1.7f : 1.1f,
                          .quick = 1,
                          .firm = 3 };
}

static Went run(uint32_t seed, BanditKind kind, const Way *way) {
    const FighterMake make = man_of(kind);
    fight_begin(&fight, seed);
    fight_add(&fight, &make, &land, way->from, way->face_rad);
    const Fighter *he = &fight.all[0];
    const Vec2 line = vec2_norm(vec2_sub(way->to, way->from));
    Went went = { .stands_s = 9 };
    float against_s = 0;
    for (int32_t step = 0; step < 300; step++) {
        const Vec2 off = { way->to.x - he->hips.x, way->to.y - he->hips.y };
        const float far_m = vec2_len(off);
        const Vec2 looks =
            way->faces_on ? (Vec2){ way->beyond.x - he->hips.x, way->beyond.y - he->hips.y } : line;
        FighterWish wish = {
            .at = -1, .face_rad = atan2f(looks.y, looks.x), .hurry = 1, .posture = POSTURE_HIGH
        };
        if (way->runs_past) {
            wish.go_mps = vec2_scale(line, way->mps);
            if (vec2_dot(off, line) < 0.5f) {
                went.stands_s = (float)step * DT_S;
                break;
            }
        } else if (far_m > way->near_m) {
            const float mps =
                clampf(way->brakes_per_s * (far_m - way->brakes_before_m), 0.45f, way->mps);
            wish.go_mps = vec2_scale(off, mps / far_m);
        }
        fight_step(&fight, &wish, &land, DT_S);
        const Vec2 at = { he->hips.x, he->hips.y }, mps = { he->hips_mps.x, he->hips_mps.y };
        /* near the place he only sets himself right */
        const bool against = far_m > 0.3f && vec2_dot(mps, wish.go_mps) < 0;
        against_s = against && step > 12 ? against_s + DT_S : 0;
        went.against_s = fmaxf(went.against_s, against_s);
        const float far_now_m = vec2_len(vec2_sub(way->to, at));
        if (went.stands_s > 8 && step > 12 && far_now_m < 0.3f && vec2_len(mps) < 0.5f) {
            went.stands_s = (float)(step + 1) * DT_S;
        }
        const Vec2 gone = vec2_sub(at, way->from);
        went.past_m = fmaxf(went.past_m, vec2_dot(vec2_sub(at, way->to), line));
        went.beside_m = fmaxf(went.beside_m, fabsf(line.x * gone.y - line.y * gone.x));
        for (int32_t side = 0; side < SIDE_COUNT && step > 5; side++) {
            const int32_t ankle = JOINT_ANKLE + side;
            const Vec3 by = vec3_sub(he->body.joint[ankle], he->body.prev[ankle]);
            went.foot_mps = fmaxf(went.foot_mps, vec3_len(by) / DT_S);
        }
    }
    CHECK(he->phase != PHASE_FALLS);
    return went;
}

static void worst_of(Went *worst, const Went *went) {
    worst->stands_s = fmaxf(worst->stands_s, went->stands_s);
    worst->past_m = fmaxf(worst->past_m, went->past_m);
    worst->beside_m = fmaxf(worst->beside_m, went->beside_m);
    worst->against_s = fmaxf(worst->against_s, went->against_s);
    worst->foot_mps = fmaxf(worst->foot_mps, went->foot_mps);
}

static void check_most(const char *what, float is, float most) {
    if (is > most) {
        printf("%s: %.2f, at most %.2f\n", what, (double)is, (double)most);
    }
    CHECK(is <= most);
}

static Vec2 round_her(float far_m, float rad) {
    return (Vec2){ 32 + far_m * cosf(rad), 32 + far_m * sinf(rad) };
}

TEST(from_standing_he_runs_in_and_stands_with_his_sword_raised) {
    REQUIRE(land.posts_x > 0 || terrain_init(&land, 64, 64));
    Rng rng;
    rng_seed(&rng, 11);
    Went worst = { 0 };
    for (uint32_t i = 0; i < MEN; i++) {
        const float dir = TAU_F * rng_unit(&rng);
        const Way way = { .from = round_her(4.3f + 0.4f * rng_unit(&rng) - 0.2f, dir),
                          .to = round_her(0.9f, dir),
                          .mps = 3,
                          .brakes_per_s = 3.2f,
                          .brakes_before_m = 0.3f,
                          .near_m = 0.22f,
                          .face_rad = dir + PI_F,
                          .faces_on = true,
                          .beyond = { 32, 32 } };
        const Went went = run(i, i % 2 ? BANDIT_THROWER : BANDIT_QUICK, &way);
        worst_of(&worst, &went);
    }
    check_most("s: he stands", worst.stands_s, 1.9f);
    check_most("m: past the place", worst.past_m, 0.28f);
    check_most("s: against his wish", worst.against_s, 0.15f);
    check_most("m/s: his feet", worst.foot_mps, 13);
}

TEST(round_her_he_goes_with_his_face_to_her_and_stands) {
    REQUIRE(land.posts_x > 0 || terrain_init(&land, 64, 64));
    Rng rng;
    rng_seed(&rng, 12);
    Went worst = { 0 };
    for (uint32_t i = 0; i < MEN; i++) {
        const float dir = TAU_F * rng_unit(&rng), round = 0.7f * (2 * rng_unit(&rng) - 1);
        const Way way = { .from = round_her(2.8f + 0.7f * rng_unit(&rng), dir + round),
                          .to = round_her(1.3f, dir),
                          .mps = 1.6f + 0.6f * rng_unit(&rng),
                          .brakes_per_s = 2.4f,
                          .near_m = 0.12f,
                          .face_rad = dir + round + PI_F,
                          .faces_on = true,
                          .beyond = { 32, 32 } };
        const Went went = run(i, i % 2 ? BANDIT_THROWER : BANDIT_QUICK, &way);
        worst_of(&worst, &went);
    }
    check_most("s: he stands", worst.stands_s, 2.1f);
    check_most("m: past the place", worst.past_m, 0.25f);
    check_most("s: against his wish", worst.against_s, 0.15f);
}

TEST(he_turns_round_at_the_start_and_runs_straight) {
    REQUIRE(land.posts_x > 0 || terrain_init(&land, 64, 64));
    Went worst = { 0 };
    float later_s = 0;
    for (uint32_t i = 0; i < MEN; i++) {
        const float far_m = 7 + 0.2f * (float)i, turn = TAU_F * ((float)i / MEN - 0.5f);
        const Way way = { .from = { 45, 32 },
                          .to = { 45 - far_m, 32 },
                          .mps = 3.5f,
                          .face_rad = PI_F + turn,
                          .runs_past = true };
        const Went went = run(i, BANDIT_HEAVY, &way);
        worst_of(&worst, &went);
        later_s = fmaxf(later_s, went.stands_s - (far_m - 0.5f) / 3.5f);
    }
    check_most("s: later than a run without a start", later_s, 0.7f);
    check_most("m: beside the line", worst.beside_m, 0.5f);
    check_most("s: against his wish", worst.against_s, 0.15f);
    check_most("m/s: his feet", worst.foot_mps, 11);
}

/* The heavy one ran past her by 1.2 m: nothing held him against a little drift to a side. */
TEST(nine_metres_straight_he_stays_on_the_line) {
    REQUIRE(land.posts_x > 0 || terrain_init(&land, 64, 64));
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        const Way way = {
            .from = { 45, 32 }, .to = { 36, 32 }, .mps = 3.5f, .face_rad = PI_F, .runs_past = true
        };
        const Went went = run(5, (BanditKind)kind, &way);
        check_most("m: beside the line", went.beside_m, 0.15f);
        check_most("s: he is there", went.stands_s, 3);
    }
}

/* A foot that was still on a step back came down 0.6 m behind him as the other one had left, had to
 * carry him all the same, and drew his hips down to half their height. */
TEST(out_of_a_step_back_he_runs_without_sinking) {
    REQUIRE(land.posts_x > 0 || terrain_init(&land, 64, 64));
    float least = 1;
    for (int32_t i = 0; i < 40; i++) {
        const FighterMake make = man_of(BANDIT_HEAVY);
        fight_begin(&fight, 1);
        fight_add(&fight, &make, &land, (Vec2){ 45, 32 }, PI_F);
        for (int32_t step = 0; step < 60 + i + 40; step++) {
            const FighterWish wish = { .at = -1,
                                       .face_rad = PI_F,
                                       .hurry = 1,
                                       .go_mps = { step < 60 + i ? 0.9f : -3.5f, 0 },
                                       .posture = POSTURE_HIGH };
            fight_step(&fight, &wish, &land, DT_S);
            least = fminf(least, fight.all[0].hips.z / make.build.hip_m);
        }
    }
    printf("out of a step back: hips never lower than %.2f of a leg\n", (double)least);
    CHECK(least > 0.8f);
}

/* Her blade stops him dead out of a run: the foot that is on its way comes down nearer, or the leg
 * draws his hips down to it in one step. */
TEST(stopped_dead_out_of_a_run_he_does_not_drop) {
    REQUIRE(land.posts_x > 0 || terrain_init(&land, 64, 64));
    float farthest = 0;
    for (int32_t i = 0; i < 40; i++) {
        const FighterMake make = man_of(BANDIT_HEAVY);
        const float leg_m = make.build.thigh_m + make.build.shank_m;
        fight_begin(&fight, 1);
        fight_add(&fight, &make, &land, (Vec2){ 45, 32 }, PI_F);
        Fighter *he = &fight.all[0];
        for (int32_t step = 0; step < 60 + i + 30; step++) {
            const bool is_stopped = step >= 60 + i;
            const FighterWish wish = { .at = -1,
                                       .face_rad = PI_F,
                                       .hurry = 1,
                                       .go_mps = { is_stopped ? 0 : -3.5f, 0 },
                                       .posture = POSTURE_HIGH };
            if (step == 60 + i) {
                he->hips_mps = (Vec3){ 0, 0, 0 };
            }
            const bool was_down[SIDE_COUNT] = { fight_foot_stands(&he->foot[0]),
                                                fight_foot_stands(&he->foot[1]) };
            fight_step(&fight, &wish, &land, DT_S);
            for (int32_t side = 0; is_stopped && side < SIDE_COUNT; side++) {
                if (fight_foot_stands(&he->foot[side]) && !was_down[side]) {
                    const Vec2 off = { he->foot[side].to.x - he->hips.x,
                                       he->foot[side].to.y - he->hips.y };
                    farthest = fmaxf(farthest, vec2_len(off) / leg_m);
                }
            }
        }
    }
    printf("stopped dead: his foot comes down at most %.2f legs from him\n", (double)farthest);
    CHECK(farthest < 0.70f);
}
