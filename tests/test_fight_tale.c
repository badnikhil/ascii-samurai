/* The story of her fight, by what happens in it: it comes to its end by itself, the blades that
 * must meet do meet, and none goes through another or through a body. */
#include <stdio.h>

#include "check.h"
#include "clock.h"
#include "fight_tale.h"

#define LONGEST_S 60
#define DEEPEST_M 0.005f

static Terrain land;
static Fight fight;
static FightTale tale;

typedef struct {
    bool ends, clashes;
    bool on_hers[BANDIT_KINDS]; /* his blade on hers in the blow of all three */
    float deepest_m;
    uint32_t hash;
} Told;

static float deep_m(void) {
    SteelFighter steel[BANDIT_KINDS + 1] = { 0 };
    for (int32_t i = 0; i < fight.count; i++) {
        const Fighter *f = &fight.all[i];
        const FighterMake *make = &f->make;
        steel[i] = (SteelFighter){ .pose = f->sword.pose,
                                   .long_m = make->blade_m,
                                   .is_loose = f->sword.where != SWORD_IN_HANDS,
                                   .body = body_shape(&f->body, NULL, &make->build,
                                                      make->hat_radius_m, make->hat_apex_m, 1) };
    }
    int32_t who, whom;
    return fight_steel_depth(steel, fight.count, &who, &whom);
}

static Told tell(uint32_t seed) {
    Told told = { 0 };
    if (land.posts_x == 0 && !terrain_init(&land, 64, 64)) {
        return told;
    }
    fight_begin(&fight, seed);
    fight_tale_begin(&tale, &fight, &land, (Vec2){ 30, 32 }, (Vec2){ 1, 0 });
    const int32_t she = tale.of[BANDIT_KINDS];
    for (int32_t step = 0; step < LONGEST_S * SIM_HZ && !told.ends; step++) {
        FighterWish wish[BANDIT_KINDS + 1];
        fight_tale_step(&tale, &fight, &land, wish, SIM_DT_S);
        fight_step(&fight, wish, &land, SIM_DT_S);
        told.deepest_m = fmaxf(told.deepest_m, deep_m());
        const bool all_strike = tale.beat == BEAT_ALL_COME || tale.beat == BEAT_ALL_ON_HER;
        for (int32_t i = 0; i < fight.event_count; i++) {
            const FightEvent *e = &fight.event[i];
            if (e->with != MEETS_STEEL) {
                continue;
            }
            told.clashes |= tale.beat == BEAT_GONE && e->who != she && e->whom != she;
            for (int32_t kind = 0; kind < BANDIT_KINDS && all_strike; kind++) {
                const int32_t him = tale.of[kind];
                told.on_hers[kind] |=
                    (e->who == him && e->whom == she) || (e->who == she && e->whom == him);
            }
        }
        told.ends = tale.beat == BEAT_THEY_LIE && tale.beat_s > 2;
    }
    told.hash = fight_hash(&fight);
    return told;
}

TEST(her_fight_goes_as_the_story_goes) {
    static const uint32_t SEEDS[] = { 12, 18, 22 };
    for (size_t i = 0; i < sizeof SEEDS / sizeof *SEEDS; i++) {
        const Told told = tell(SEEDS[i]);
        if (!told.ends || told.deepest_m > DEEPEST_M) {
            printf("seed %u: beat %d, %.1f mm deep\n", SEEDS[i], tale.beat,
                   (double)told.deepest_m * 1000);
        }
        CHECK(told.ends);
        CHECK(told.clashes);
        CHECK(told.on_hers[BANDIT_THROWER] && told.on_hers[BANDIT_HEAVY] &&
              told.on_hers[BANDIT_QUICK]);
        CHECK(told.deepest_m <= DEEPEST_M);
    }
}

TEST(the_same_seed_tells_it_the_same_way) {
    const Told once = tell(18), again = tell(18);
    CHECK(once.ends && once.hash == again.hash);
}
