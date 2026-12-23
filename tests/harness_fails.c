/* Not part of the suite: `make harness-check` builds this file alone with the runner and
 * compares what it prints, and its exit code, with harness_fails.expected. It pins the
 * failure output and proves that a failing check fails the process. */
#include "check.h"

#include <math.h>

TEST(passes) {
    CHECK(2 + 2 == 4);
}

TEST(fails_every_kind_of_check) {
    CHECK(2 + 2 == 5);
    CHECK_INT(2 + 2, 5);
    CHECK_NEAR(0.75f, 0.5f, 0.125f);
    CHECK_NEAR(NAN, 0.5f, 0.125f);
    CHECK_REL(110.0, 100.0, 0.05);
    CHECK_GOLDEN("not_recorded", 0xabcdef01u);
}

TEST(stops_at_a_failed_require) {
    REQUIRE(1 > 2);
    CHECK(3 > 4);
}

TEST(makes_no_check) {}

TEST(skips_with_a_reason) {
    SKIP("no display");
}

TEST(still_runs_after_the_failures) {
    CHECK(true);
}
