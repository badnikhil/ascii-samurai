#include "check.h"

#include <math.h>

#include "quality.h"

#define BUDGET_MS 6.9f
#define PICTURE_S (1 / 144.0f)

static void work(Quality *q, float ms, float seconds);

TEST(with_room_nothing_is_saved) {
    Quality q;
    quality_init(&q);
    work(&q, 6.0f, 60);
    for (int i = 0; i < QUALITY_GROUPS; i++) {
        CHECK(q.of[i] == 1);
    }
}

TEST(what_is_seen_least_goes_first_and_comes_back_last) {
    Quality q;
    quality_init(&q);
    for (int picture = 0; picture < 20 * 144; picture++) {
        const Quality was = q;
        work(&q, picture < 6 * 144 ? 10 : 4, PICTURE_S);
        for (int i = 0; i < QUALITY_GROUPS; i++) {
            CHECK(q.of[i] >= 0 && q.of[i] <= 1);
            CHECK(fabsf(q.of[i] - was.of[i]) < 0.05f); /* no leap from one picture to the next */
        }
        CHECK(q.of[QUALITY_SMALL] == 1 || q.of[QUALITY_FAR] == 0);
        CHECK(q.of[QUALITY_FAR] == 1 || q.of[QUALITY_BLUR] == 0);
        CHECK(q.of[QUALITY_TRACED] == 1 || q.of[QUALITY_BLUR] <= 0.5f);
    }
    work(&q, 4, 30);
    CHECK(q.of[QUALITY_BLUR] == 1);
}

/* An effect that costs less with less quality: it must come to rest, not swing up and down. */
TEST(a_load_that_answers_comes_to_rest_within_the_budget) {
    Quality q;
    quality_init(&q);
    float least = QUALITY_GROUPS, most = 0;
    for (int picture = 0; picture < 60 * 144; picture++) {
        work(&q, 9.0f - 1.5f * q.saved, PICTURE_S);
        if (picture > 30 * 144) {
            least = fminf(least, q.saved);
            most = fmaxf(most, q.saved);
        }
    }
    CHECK(most - least < 0.02f);
    CHECK(9.0f - 1.5f * most <= BUDGET_MS);
    CHECK(most < 2.6f); /* and no more than it had to */
}

/* One picture in ten is slow: the mean alone would let it pass. */
TEST(it_goes_by_the_slow_pictures) {
    Quality q;
    quality_init(&q);
    for (int picture = 0; picture < 5 * 144; picture++) {
        work(&q, picture % 10 == 0 ? 7.4f : 6.2f, PICTURE_S);
    }
    CHECK(q.saved > 0.5f);
}

/* An effect whose first bit is dear: each time it comes back it is too much. */
TEST(what_cannot_stay_is_not_tried_again_and_again) {
    Quality q;
    quality_init(&q);
    int tries = 0;
    for (int picture = 0; picture < 60 * 144; picture++) {
        const float spent = q.spent;
        work(&q, q.saved < 1 ? 8 : 5, PICTURE_S);
        tries += picture > 10 * 144 && spent == 0 && q.spent > 0;
    }
    CHECK(tries <= 3);
}

TEST(one_slow_picture_and_a_halt_change_next_to_nothing) {
    Quality q;
    quality_init(&q);
    work(&q, 5, 5);
    quality_watch(&q, 400, BUDGET_MS, PICTURE_S);
    work(&q, 5, 1);
    quality_watch(&q, 5, BUDGET_MS, 30);
    CHECK(q.of[QUALITY_BLUR] > 0.99f);
}

static void work(Quality *q, float ms, float seconds) {
    for (float t = 0; t < seconds; t += PICTURE_S) {
        quality_watch(q, ms, BUDGET_MS, PICTURE_S);
    }
}
