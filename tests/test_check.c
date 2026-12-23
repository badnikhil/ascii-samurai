/* The harness checks itself: what a failing check does, what counts as near, and that a
 * fixture is torn down however its test ends. */
#include "check.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    int32_t *teardown_count;
} CountedFixture;

/* File scope on purpose: a torn-down fixture has nowhere else to leave its count. Tests
 * read the difference they caused, so the order they run in does not matter. */
static int32_t counted_teardowns;

static bool counted_fixture_setup(CountedFixture *fixture);
static void counted_fixture_teardown(CountedFixture *fixture);
static void leave_at_a_failed_require(bool *out_went_on);
static void leave_fixture_test_early(CountedFixture *fixture);

FIXTURE(CountedFixture, counted_fixture_setup, counted_fixture_teardown)

TEST(failing_check_is_counted_and_the_test_goes_on) {
    test_capture_begin();
    CHECK(1 + 1 == 3);
    CHECK(2 + 2 == 5);
    CHECK_INT(test_capture_end(), 2);
}

TEST(passing_checks_are_not_counted_as_failures) {
    test_capture_begin();
    CHECK(1 + 1 == 2);
    CHECK_INT(7, 7);
    CHECK_NEAR(1.0f, 1.0f, 0.0f);
    CHECK_INT(test_capture_end(), 0);
}

TEST(check_returns_whether_it_passed) {
    test_capture_begin();
    bool failed_result = CHECK(false);
    test_capture_end();
    CHECK(!failed_result);
    CHECK(CHECK(true));
}

TEST(require_leaves_the_test_at_the_first_failure) {
    bool went_on = false;
    test_capture_begin();
    leave_at_a_failed_require(&went_on);
    CHECK_INT(test_capture_end(), 1);
    CHECK(!went_on);
}

TEST(check_int_compares_whole_64_bit_values) {
    test_capture_begin();
    CHECK_INT(INT64_C(0x100000001), INT64_C(1));
    CHECK_INT(-1, 1);
    CHECK_INT(test_capture_end(), 2);
}

TEST(near_accepts_a_difference_up_to_the_tolerance) {
    test_capture_begin();
    CHECK_NEAR(1.5, 1.0, 0.5);
    CHECK_NEAR(0.5, 1.0, 0.5);
    CHECK_INT(test_capture_end(), 0);
}

TEST(near_rejects_a_difference_over_the_tolerance) {
    test_capture_begin();
    CHECK_NEAR(1.51, 1.0, 0.5);
    CHECK_NEAR(0.49, 1.0, 0.5);
    CHECK_INT(test_capture_end(), 2);
}

TEST(near_fails_on_nan_on_either_side) {
    test_capture_begin();
    CHECK_NEAR(NAN, 1.0, 1e9);
    CHECK_NEAR(1.0, NAN, 1e9);
    CHECK_NEAR(NAN, NAN, 1e9);
    CHECK_NEAR(1.0, 1.0, NAN);
    CHECK_INT(test_capture_end(), 4);
}

TEST(near_fails_on_infinity_against_infinity) {
    test_capture_begin();
    CHECK_NEAR(INFINITY, INFINITY, 1.0);
    CHECK_INT(test_capture_end(), 1);
}

TEST(rel_scales_the_tolerance_by_the_expected_value) {
    test_capture_begin();
    CHECK_REL(1010.0, 1000.0, 0.01);
    CHECK_REL(-1010.0, -1000.0, 0.01);
    CHECK_INT(test_capture_end(), 0);
    test_capture_begin();
    CHECK_REL(1011.0, 1000.0, 0.01);
    CHECK_REL(NAN, 1000.0, 0.01);
    CHECK_INT(test_capture_end(), 2);
}

TEST(golden_fails_for_a_key_that_was_never_recorded) {
    test_capture_begin();
    CHECK_GOLDEN("a_key_nobody_recorded", 1u);
    CHECK_INT(test_capture_end(), 1);
}

TEST(golden_passes_only_for_the_recorded_hash) {
    CHECK_GOLDEN("harness_fixed_value", 0x600dcafeu);
    test_capture_begin();
    CHECK_GOLDEN("harness_fixed_value", 0x600dcaffu);
    CHECK_INT(test_capture_end(), 1);
}

TEST_F(CountedFixture, fixture_is_set_up_before_the_test) {
    CHECK(fixture->teardown_count == &counted_teardowns);
}

TEST(fixture_is_torn_down_when_the_test_leaves_early) {
    int32_t before = counted_teardowns;
    test_capture_begin();
    CountedFixture_run(leave_fixture_test_early);
    CHECK_INT(test_capture_end(), 1);
    CHECK_INT(counted_teardowns - before, 1);
}

TEST(tmp_paths_are_unique_per_name_and_inside_build) {
    const char *first = test_tmp_path("a.txt"), *second = test_tmp_path("b.txt");
    CHECK(strcmp(first, second) != 0);
    CHECK(strncmp(first, "build/", strlen("build/")) == 0);
}

TEST(tmp_file_can_be_written_and_read_back) {
    const char *path = test_tmp_path("round-trip.txt");
    FILE *written = fopen(path, "w");
    REQUIRE(written != NULL);
    fputs("42", written);
    REQUIRE(fclose(written) == 0);
    FILE *read = fopen(path, "r");
    REQUIRE(read != NULL);
    int value = 0;
    int fields = fscanf(read, "%d", &value);
    fclose(read);
    CHECK_INT(fields, 1);
    CHECK_INT(value, 42);
}

TEST(muted_stderr_comes_back_after_unmute) {
    test_mute_stderr();
    int while_muted = fputs("this line must not be seen\n", stderr);
    test_unmute_stderr();
    CHECK(while_muted >= 0);
    CHECK(fflush(stderr) == 0);
}

static bool counted_fixture_setup(CountedFixture *fixture) {
    fixture->teardown_count = &counted_teardowns;
    return true;
}

static void counted_fixture_teardown(CountedFixture *fixture) {
    (*fixture->teardown_count)++;
}

static void leave_at_a_failed_require(bool *out_went_on) {
    REQUIRE(1 + 1 == 3);
    *out_went_on = true;
}

static void leave_fixture_test_early(CountedFixture *fixture) {
    REQUIRE(fixture->teardown_count == NULL);
    fixture->teardown_count = NULL;
}
