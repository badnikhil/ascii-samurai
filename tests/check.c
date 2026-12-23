/* check: the runner behind check.h. Every TEST registers itself before main; the runner
 * sorts them by file and line, runs the ones the filter matches, prints one line per
 * module and exits non-zero when anything failed.
 *
 *     test [--list] [--update-golden] [--play times] [filter]
 *         filter: a part of "module.test_name"; times: see test_share */
#include "check.h"

#include <inttypes.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define NAME_CHARS 96
#define ID_CHARS 256 /* "module.test_name"; a longer one would be cut and not match ONLY= */
#define LINE_CHARS 160
#define PATH_CHARS 160
#define GOLDEN_DIR "golden"
#define GOLDEN_MAX_ENTRIES 64 /* per test file */
#define TMP_DIR_TEMPLATE "build/test-tmp-XXXXXX"
#define MS_PER_S 1e3
#define MS_PER_NS 1e-6
#ifdef __SANITIZE_ADDRESS__
#define PLAY_TIMES 0.1
#else
#define PLAY_TIMES 1.0
#endif
#define PLAY_TIMES_MAX 1000.0

enum { EXIT_PASSED = 0, EXIT_FAILED = 1, EXIT_USAGE = 2 };

typedef struct {
    const char *filter; /* NULL runs everything */
    bool list, update_golden;
    double play_times;
} Options;

typedef struct {
    int32_t tests, failed_tests, skipped_tests, checks, failed_checks;
} Tally;

typedef struct {
    char key[GOLDEN_MAX_ENTRIES][NAME_CHARS];
    uint32_t hash[GOLDEN_MAX_ENTRIES];
    int32_t count;
} GoldenFile;

/* The one run. File scope because the check macros reach it from every test file without
 * a context parameter; nothing outside this file sees it. */
static struct {
    TestCase *first;
    Options options;
    Tally module, total;
    const TestCase *current;
    int32_t current_checks, current_failures;
    bool current_skipped;
    int32_t golden_failures, golden_recorded;
    char tmp_dir[PATH_CHARS];
    char tmp_path[TEST_TMP_FILES][PATH_CHARS];
    int32_t tmp_count;
    bool finished; /* false while a test could still end the process behind the runner's back */
} harness;

static bool parse_options(int argc, char **argv, Options *out_options);
static void fail_on_exit_inside_a_test(void);
static void list_tests(void);
static void run_matching_tests(void);
static bool matches_filter(const TestCase *test);
static void module_of(const char *file, char *out_name);
static void test_id(const TestCase *test, char *out_id);
static void run_test(const TestCase *test);
static void finish_module(const char *name, double elapsed_ms);
static int report(void);
static void fail(TestSite at, const char *format, ...) __attribute__((format(printf, 2, 3)));
static void remove_tmp_files(void);
static void golden_path(const char *test_file, char *out_path);
static bool golden_load(TestSite at, const char *path, GoldenFile *out_file);
static bool golden_parse_line(const char *line, GoldenFile *file);
static int32_t golden_find(const GoldenFile *file, const char *key);
static bool golden_record(TestSite at, const char *key, uint32_t hash);
static bool golden_save(const char *path, const GoldenFile *file);
static double now_ms(void);

int main(int argc, char **argv) {
    if (!parse_options(argc, argv, &harness.options)) {
        fprintf(stderr, "usage: %s [--list] [--update-golden] [--play times] [filter]\n", argv[0]);
        return EXIT_USAGE;
    }
    setvbuf(stdout, NULL, _IOLBF, 0); /* a crash must not take the FAIL lines before it along */
    if (harness.options.list) {
        list_tests();
        return EXIT_PASSED;
    }
    atexit(fail_on_exit_inside_a_test);
    run_matching_tests();
    harness.finished = true;
    if (harness.tmp_dir[0]) {
        rmdir(harness.tmp_dir);
    }
    return report();
}

void test_register(TestCase *test) {
    TestCase **link = &harness.first;
    while (*link) {
        int order = strcmp((*link)->site.file, test->site.file);
        if (order > 0 || (order == 0 && (*link)->site.line > test->site.line)) {
            break;
        }
        link = &(*link)->next;
    }
    test->next = *link;
    *link = test;
}

bool test_check(TestSite at, bool passed) {
    harness.current_checks++;
    if (!passed) {
        fail(at, "expected (%s) to be true", at.text);
    }
    return passed;
}

bool test_check_int(TestSite at, int64_t actual, int64_t expected) {
    harness.current_checks++;
    if (actual != expected) {
        fail(at, "%s: expected %lld, actual %lld", at.text, (long long)expected, (long long)actual);
    }
    return actual == expected;
}

bool test_check_near(TestSite at, double actual, double expected, double tolerance) {
    harness.current_checks++;
    bool passed = fabs(actual - expected) <= tolerance; /* false for any NaN */
    if (!passed) {
        fail(at, "%s: expected %.9g +/- %.3g, actual %.9g", at.text, expected, tolerance, actual);
    }
    return passed;
}

bool test_check_rel(TestSite at, double actual, double expected, double relative) {
    return test_check_near(at, actual, expected, relative * fabs(expected));
}

bool test_check_golden(TestSite at, const char *key, uint32_t actual_hash) {
    harness.current_checks++;
    if (harness.options.update_golden) {
        return golden_record(at, key, actual_hash);
    }
    char path[PATH_CHARS];
    GoldenFile file;
    golden_path(at.file, path);
    if (!golden_load(at, path, &file)) {
        return false;
    }
    int32_t entry = golden_find(&file, key);
    if (entry < 0) {
        fail(at, "golden \"%s\" is not recorded in %s; actual %08x", key, path, actual_hash);
    } else if (file.hash[entry] != actual_hash) {
        fail(at, "golden \"%s\" in %s: expected %08x, actual %08x", key, path, file.hash[entry],
             actual_hash);
    } else {
        return true;
    }
    harness.golden_failures++;
    return false;
}

bool test_fixture_ready(TestSite at, bool set_up) {
    if (!set_up && !harness.current_skipped) {
        fail(at, "fixture setup %s failed", at.text);
    }
    return set_up;
}

void test_skip(TestSite at) {
    printf("SKIP %s:%d: %s: %s\n", at.file, at.line, harness.current->name, at.text);
    harness.current_skipped = true;
}

int32_t test_share(int32_t whole) {
    return (int32_t)fmax(1, fmin(whole * harness.options.play_times, INT32_MAX));
}

int32_t test_part(int32_t whole) {
    const int32_t share = test_share(whole);
    return share < whole ? share : whole;
}

const char *test_tmp_path(const char *file_name) {
    TestSite here = harness.current->site;
    if (!harness.tmp_dir[0]) {
        snprintf(harness.tmp_dir, sizeof harness.tmp_dir, "%s", TMP_DIR_TEMPLATE);
        if (!mkdtemp(harness.tmp_dir)) {
            fail(here, "cannot create %s (run from the repo root, after make)", TMP_DIR_TEMPLATE);
            harness.tmp_dir[0] = 0;
        }
    }
    if (harness.tmp_count == TEST_TMP_FILES) {
        fail(here, "more than %d scratch files in one test", TEST_TMP_FILES);
        harness.tmp_count--;
    }
    char *path = harness.tmp_path[harness.tmp_count++];
    if (snprintf(path, PATH_CHARS, "%s/%s", harness.tmp_dir, file_name) >= PATH_CHARS) {
        fail(here, "scratch file name too long: %s", file_name);
    }
    return path;
}

static bool parse_options(int argc, char **argv, Options *out_options) {
    out_options->play_times = PLAY_TIMES;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--list")) {
            out_options->list = true;
        } else if (!strcmp(argv[i], "--update-golden")) {
            out_options->update_golden = true;
        } else if (!strcmp(argv[i], "--play") && i + 1 < argc) {
            out_options->play_times = atof(argv[++i]);
            if (!(out_options->play_times > 0 && out_options->play_times <= PLAY_TIMES_MAX)) {
                return false;
            }
        } else if (argv[i][0] == '-' || out_options->filter) {
            return false;
        } else {
            out_options->filter = argv[i];
        }
    }
    return true;
}

/* exit() in a test, or in the code it calls, would end the run with that call's status: 0 is a
 * pass, with every later test and the summary missing */
static void fail_on_exit_inside_a_test(void) {
    if (!harness.finished) {
        fail(harness.current->site, "exit() was called inside this test");
        fflush(stdout);
        _exit(EXIT_FAILED);
    }
}

static void list_tests(void) {
    for (const TestCase *test = harness.first; test; test = test->next) {
        char id[ID_CHARS];
        test_id(test, id);
        puts(id);
    }
}

static void run_matching_tests(void) {
    char module[NAME_CHARS] = "", next_module[NAME_CHARS];
    double module_start_ms = now_ms();
    for (const TestCase *test = harness.first; test; test = test->next) {
        if (!matches_filter(test)) {
            continue;
        }
        module_of(test->site.file, next_module);
        if (strcmp(module, next_module)) {
            finish_module(module, now_ms() - module_start_ms);
            snprintf(module, sizeof module, "%s", next_module);
            module_start_ms = now_ms();
        }
        run_test(test);
    }
    finish_module(module, now_ms() - module_start_ms);
}

static bool matches_filter(const TestCase *test) {
    char id[ID_CHARS];
    test_id(test, id);
    return !harness.options.filter || strstr(id, harness.options.filter);
}

/* "tests/test_world.c" -> "world": the file name without its kind prefix and extension */
static void module_of(const char *file, char *out_name) {
    const char *base = strrchr(file, '/');
    base = base ? base + 1 : file;
    const char *after_prefix = strchr(base, '_');
    snprintf(out_name, NAME_CHARS, "%s", after_prefix ? after_prefix + 1 : base);
    char *extension = strrchr(out_name, '.');
    if (extension) {
        *extension = 0;
    }
}

static void test_id(const TestCase *test, char *out_id) {
    char module[NAME_CHARS];
    module_of(test->site.file, module);
    snprintf(out_id, ID_CHARS, "%s.%s", module, test->name);
}

static void run_test(const TestCase *test) {
    harness.current = test;
    harness.current_checks = 0;
    harness.current_failures = 0;
    harness.current_skipped = false;
    test->run();
    remove_tmp_files();
    if (harness.current_checks == 0 && !harness.current_skipped && !harness.current_failures) {
        fail(test->site, "the test made no check");
    }
    harness.module.tests++;
    harness.module.checks += harness.current_checks;
    harness.module.failed_checks += harness.current_failures;
    harness.module.failed_tests += harness.current_failures > 0;
    harness.module.skipped_tests += harness.current_skipped;
}

/* prints the module's line, folds its tally into the total and clears it for the next */
static void finish_module(const char *name, double elapsed_ms) {
    const Tally *m = &harness.module;
    if (m->tests) {
        printf("%-4s  %-16s %3d tests %5d checks %7.1f ms", m->failed_checks ? "FAIL" : "ok", name,
               m->tests, m->checks, elapsed_ms);
        if (m->failed_checks) {
            printf("   %d failed", m->failed_checks);
        }
        if (m->skipped_tests) {
            printf("   %d skipped", m->skipped_tests);
        }
        putchar('\n');
    }
    harness.total.tests += m->tests;
    harness.total.checks += m->checks;
    harness.total.failed_checks += m->failed_checks;
    harness.total.failed_tests += m->failed_tests;
    harness.total.skipped_tests += m->skipped_tests;
    harness.module = (Tally){ 0 };
}

static int report(void) {
    const Tally *t = &harness.total;
    if (t->tests == 0) {
        printf("no test matches \"%s\" (see --list)\n", harness.options.filter);
        return EXIT_USAGE;
    }
    if (harness.golden_recorded) {
        printf("golden: %d value(s) recorded; review `git diff tests/%s` before committing\n",
               harness.golden_recorded, GOLDEN_DIR);
    }
    if (harness.golden_failures) {
        printf("golden: if the new output is intended, run `make golden`, review `git diff "
               "tests/%s`, and say why in the commit message\n",
               GOLDEN_DIR);
    }
    if (t->failed_checks) {
        printf("%d check(s) FAILED in %d of %d tests\n", t->failed_checks, t->failed_tests,
               t->tests);
        return EXIT_FAILED;
    }
    printf("all tests passed (%d checks in %d tests", t->checks, t->tests);
    if (t->skipped_tests) {
        printf(", %d skipped", t->skipped_tests);
    }
    puts(")");
    return EXIT_PASSED;
}

static void fail(TestSite at, const char *format, ...) {
    harness.current_failures++;
    printf("FAIL %s:%d: %s: ", at.file, at.line, harness.current->name);
    va_list arguments;
    va_start(arguments, format);
    vprintf(format, arguments);
    va_end(arguments);
    putchar('\n');
}

static void remove_tmp_files(void) {
    for (int32_t i = 0; i < harness.tmp_count; i++) {
        remove(harness.tmp_path[i]); /* a path the test never wrote is not an error */
    }
    harness.tmp_count = 0;
}

/* "tests/test_scene.c" -> "tests/golden/test_scene.txt" */
static void golden_path(const char *test_file, char *out_path) {
    const char *base = strrchr(test_file, '/');
    int directory_chars = base ? (int)(base + 1 - test_file) : 0;
    base = base ? base + 1 : test_file;
    const char *extension = strrchr(base, '.');
    int stem_chars = extension ? (int)(extension - base) : (int)strlen(base);
    snprintf(out_path, PATH_CHARS, "%.*s%s/%.*s.txt", directory_chars, test_file, GOLDEN_DIR,
             stem_chars, base);
}

/* A missing file is an empty one: the first `make golden` creates it. A line that is not one new
 * "key hash" pair (a merge conflict marker, a key given twice) fails the test. */
static bool golden_load(TestSite at, const char *path, GoldenFile *out_file) {
    out_file->count = 0;
    FILE *f = fopen(path, "r");
    if (!f) {
        return true;
    }
    char line[LINE_CHARS];
    bool ok = true;
    while (ok && fgets(line, sizeof line, f)) {
        ok = golden_parse_line(line, out_file);
    }
    fclose(f);
    if (!ok) {
        fail(at, "%s:%d: not a new \"key hash\" line", path, out_file->count + 1);
    }
    return ok;
}

static bool golden_parse_line(const char *line, GoldenFile *file) {
    if (file->count == GOLDEN_MAX_ENTRIES) {
        return false;
    }
    char *key = file->key[file->count];
    int32_t end = 0;
    bool pair = sscanf(line, "%95s %8" SCNx32 " %n", key, &file->hash[file->count], &end) == 2;
    if (!pair || line[end] || golden_find(file, key) >= 0) {
        return false;
    }
    file->count++;
    return true;
}

static int32_t golden_find(const GoldenFile *file, const char *key) {
    for (int32_t i = 0; i < file->count; i++) {
        if (!strcmp(file->key[i], key)) {
            return i;
        }
    }
    return -1;
}

static bool golden_record(TestSite at, const char *key, uint32_t hash) {
    char path[PATH_CHARS];
    GoldenFile file;
    golden_path(at.file, path);
    if (!golden_load(at, path, &file)) {
        return false;
    }
    int32_t entry = golden_find(&file, key);
    if (entry >= 0 && file.hash[entry] == hash) {
        return true;
    }
    if (entry < 0 && file.count == GOLDEN_MAX_ENTRIES) {
        fail(at, "more than %d golden values in %s", GOLDEN_MAX_ENTRIES, path);
        return false;
    }
    if (entry < 0) {
        entry = file.count++;
        snprintf(file.key[entry], NAME_CHARS, "%s", key);
        printf("golden: %s: %s = %08x (new)\n", path, key, hash);
    } else {
        printf("golden: %s: %s = %08x (was %08x)\n", path, key, hash, file.hash[entry]);
    }
    file.hash[entry] = hash;
    if (!golden_save(path, &file)) {
        fail(at, "cannot write %s (run from the repo root)", path);
        return false;
    }
    harness.golden_recorded++;
    return true;
}

static bool golden_save(const char *path, const GoldenFile *file) {
    char directory[PATH_CHARS];
    snprintf(directory, sizeof directory, "%s", path);
    *strrchr(directory, '/') = 0;
    mkdir(directory, 0777); /* already there on every run but the first */
    FILE *f = fopen(path, "w");
    if (!f) {
        return false;
    }
    bool ok = true;
    for (int32_t i = 0; i < file->count; i++) {
        ok = ok && fprintf(f, "%s %08x\n", file->key[i], file->hash[i]) > 0;
    }
    return fclose(f) == 0 && ok;
}

static double now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * MS_PER_S + (double)t.tv_nsec * MS_PER_NS;
}
