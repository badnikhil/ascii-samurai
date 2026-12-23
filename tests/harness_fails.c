/* Not part of the suite: `make harness-check` builds this file alone with the runner and
 * compares what it prints, and its exit code, with harness_fails.expected. It pins the
 * failure output and proves that a failing check fails the process. */
#include "check.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    bool set_up;
} Storage;

static bool storage_setup(Storage *fixture);
static void storage_teardown(Storage *fixture);

FIXTURE(Storage, storage_setup, storage_teardown)

TEST(passes_at_the_edge_of_the_tolerance) {
    CHECK(CHECK(true));
    CHECK_NEAR(1.5, 1.0, 0.5);
    CHECK_NEAR(0.5, 1.0, 0.5);
    CHECK_REL(-1010.0, -1000.0, 0.01);
    CHECK_GOLDEN("recorded", 0x600dcafeu);
}

TEST(fails_every_kind_of_check) {
    CHECK(2 + 2 == 5);
    CHECK_INT(INT64_C(0x100000001), 1);
    CHECK_NEAR(0.75f, 0.5f, 0.125f);
    CHECK_REL(110.0, 100.0, 0.05);
    CHECK_GOLDEN("recorded", 0x600dcaffu);
    CHECK_GOLDEN("not_recorded", 0xabcdef01u);
}

TEST(fails_on_nan_and_on_infinity) {
    CHECK_NEAR(NAN, 1.0, 1e9);
    CHECK_NEAR(1.0, NAN, 1e9);
    CHECK_NEAR(1.0, 1.0, NAN);
    CHECK_NEAR(INFINITY, INFINITY, 1.0);
    CHECK_REL(NAN, 1000.0, 0.01);
}

/* the file a merge conflict leaves behind; its first line is a good one */
TEST(fails_on_a_golden_file_with_a_conflict_marker) {
    TestSite conflicted = { "tests/harness_conflict.c", 1, "" };
    test_check_golden(conflicted, "recorded", 0x600dcafeu);
}

TEST_F(Storage, stops_at_a_failed_require_and_is_torn_down) {
    REQUIRE(!fixture->set_up);
    CHECK(3 > 4);
}

TEST(makes_no_check) {}

TEST(skips_with_a_reason) {
    SKIP("no display");
}

/* The next two end the process, so they only do it for the harness-check lines that ask. */
TEST(exits_with_success) {
    if (getenv("MISBEHAVE")) {
        exit(EXIT_SUCCESS);
    }
    CHECK(true);
}

TEST(overflows_an_int) {
    volatile int largest = INT_MAX;
    if (getenv("MISBEHAVE")) {
        largest = largest + 1;
    }
    CHECK(true);
}

static bool storage_setup(Storage *fixture) {
    fixture->set_up = true;
    return true;
}

static void storage_teardown(Storage *fixture) {
    printf("torn down: %s\n", fixture->set_up ? "yes" : "never set up");
}
