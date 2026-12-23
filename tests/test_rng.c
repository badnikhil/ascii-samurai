#include "check.h"

#include "rng.h"

#define DRAWS 1000

TEST(same_seed_gives_the_same_sequence) {
    Rng first, second;
    rng_seed(&first, 7);
    rng_seed(&second, 7);
    int32_t differing = 0;
    for (int32_t i = 0; i < DRAWS; i++) {
        differing += rng_u32(&first) != rng_u32(&second);
    }
    CHECK_INT(differing, 0);
}

TEST(different_seeds_give_different_sequences) {
    Rng first, second;
    rng_seed(&first, 7);
    rng_seed(&second, 8);
    int32_t equal = 0;
    for (int32_t i = 0; i < DRAWS; i++) {
        equal += rng_u32(&first) == rng_u32(&second);
    }
    CHECK_INT(equal, 0);
}

TEST(unit_stays_in_zero_to_one) {
    Rng rng;
    rng_seed(&rng, 3);
    int32_t out_of_range = 0;
    for (int32_t i = 0; i < DRAWS; i++) {
        float unit = rng_unit(&rng);
        out_of_range += !(unit >= 0.0f && unit < 1.0f);
    }
    CHECK_INT(out_of_range, 0);
}
