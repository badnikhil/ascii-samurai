/* check: the test harness, in one header with no dependency.
 *
 * A module's tests are one file, tests/test_<module>.c (tests/gl_<module>.c when they
 * need the GL boundary). `make test` finds the file by its name; nothing else is edited.
 *
 *     #include "check.h"
 *
 *     TEST(walk_covers_speed_times_time) {          one concept, named for what is true
 *         World world;                              build
 *         world_init(&world, SEED);
 *         ...                                       operate
 *         CHECK_NEAR(marker->pos.x, 13.0f, 0.01f);  check
 *     }
 *
 * A failing check prints `FAIL file:line: test: expected ..., actual ...`, is counted, and
 * the test goes on. REQUIRE fails the same way and leaves the test. A test that owns
 * storage uses a fixture: its teardown runs however the test ends.
 *
 *     typedef struct { Grid grid; } SmallGrid;
 *     static bool small_grid_setup(SmallGrid *fixture);
 *     static void small_grid_teardown(SmallGrid *fixture);
 *     FIXTURE(SmallGrid, small_grid_setup, small_grid_teardown)
 *
 *     TEST_F(SmallGrid, put_outside_the_grid_writes_nothing) {
 *         grid_put(&fixture->grid, ...);
 *     }
 *
 * Tests must not depend on each other, on the order they run in, on the wall clock, on
 * settings.cfg, or on a file outside test_tmp_path(). */
#ifndef CHECK_H
#define CHECK_H
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    const char *file;
    int32_t line;
    const char *text; /* the checked expression, as written */
} TestSite;

typedef struct TestCase TestCase;
struct TestCase {
    const char *name;
    TestSite site;
    void (*run)(void);
    TestCase *next; /* set by test_register */
};

/* The macros exist only to capture the file, the line and the expression text; the
 * logic is in the functions they call. */
#define TEST_SITE(text) ((TestSite){ __FILE__, __LINE__, text })

#define TEST(name)                   \
    static void test_##name(void);   \
    TEST_REGISTER(name, test_##name) \
    static void test_##name(void)

/* The fixture is zeroed, set up, handed to the test, and always torn down: also when the
 * setup fails half way or the test leaves early. So the teardown must accept a zeroed or
 * partly set-up fixture. */
#define FIXTURE(Type, setup, teardown)                                \
    static void Type##_run(void (*body)(Type *)) {                    \
        Type fixture = { 0 };                                         \
        if (test_fixture_ready(TEST_SITE(#setup), setup(&fixture))) { \
            body(&fixture);                                           \
        }                                                             \
        teardown(&fixture);                                           \
    }

#define TEST_F(Type, name)                        \
    static void test_##name(Type *fixture);       \
    static void test_##name##_in_fixture(void) {  \
        Type##_run(test_##name);                  \
    }                                             \
    TEST_REGISTER(name, test_##name##_in_fixture) \
    static void test_##name(Type *fixture)

#define CHECK(condition) test_check(TEST_SITE(#condition), (condition))
#define CHECK_INT(actual, expected) test_check_int(TEST_SITE(#actual), (actual), (expected))
/* |actual - expected| <= tolerance; a NaN on either side fails */
#define CHECK_NEAR(actual, expected, tolerance) \
    test_check_near(TEST_SITE(#actual), (actual), (expected), (tolerance))
/* |actual - expected| <= relative * |expected|; a NaN on either side fails */
#define CHECK_REL(actual, expected, relative) \
    test_check_rel(TEST_SITE(#actual), (actual), (expected), (relative))
/* compares a state hash with the one recorded under `key` in tests/golden/<this file>.txt;
 * `make golden` records a new value, which is then reviewed as a diff of that file */
#define CHECK_GOLDEN(key, actual_hash) \
    test_check_golden(TEST_SITE(#actual_hash), (key), (actual_hash))

#define REQUIRE(condition)                                     \
    do {                                                       \
        if (!test_check(TEST_SITE(#condition), (condition))) { \
            return;                                            \
        }                                                      \
    } while (0)

/* the test cannot run here (no display): reported and counted, never silent */
#define SKIP(reason)                  \
    do {                              \
        test_skip(TEST_SITE(reason)); \
        return;                       \
    } while (0)

#define TEST_REGISTER(name, function)                                                         \
    static TestCase test_case_##name = { #name, { __FILE__, __LINE__, #name }, function, 0 }; \
    __attribute__((constructor)) static void test_register_##name(void) {                     \
        test_register(&test_case_##name);                                                     \
    }

void test_register(TestCase *test);
bool test_check(TestSite at, bool passed); /* every check returns whether it passed */
bool test_check_int(TestSite at, int64_t actual, int64_t expected);
bool test_check_near(TestSite at, double actual, double expected, double tolerance);
bool test_check_rel(TestSite at, double actual, double expected, double relative);
bool test_check_golden(TestSite at, const char *key, uint32_t actual_hash);
/* a setup that failed fails the test, unless the setup skipped it */
bool test_fixture_ready(TestSite at, bool set_up);
void test_skip(TestSite at); /* at.text is the reason */

/* A path for a scratch file, unique to this run, under build/. The harness deletes the file
 * when the test ends. Valid until the test ends; at most TEST_TMP_FILES per test. */
#define TEST_TMP_FILES 4
const char *test_tmp_path(const char *file_name);

/* Around a call that is expected to log an error, so a passing run prints no error. The
 * harness unmutes when the test ends, whatever happened. */
void test_mute_stderr(void);
void test_unmute_stderr(void);

/* For the harness's own tests: between begin and end a failing check is counted here
 * instead of failing the run, and prints nothing. */
void test_capture_begin(void);
int32_t test_capture_end(void); /* the number of checks that failed since begin */
#endif
