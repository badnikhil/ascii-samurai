/* bench: the runner behind bench.h. Runs every registered line (or the ones the filter
 * matches), prints the table and the frame totals, and exits non-zero when the default
 * view's total is over the frame budget.
 *
 *     bench [filter]     filter: a part of a line's name */
#include "bench.h"

#include <stdio.h>
#include <string.h>

#include "settings.h"
#include "view.h"

#define FRAME_BUDGET_US 4000.0
#define SIM_SPLIT_US 1500.0
#define RENDER_SPLIT_US 2500.0
#define MS_PER_US 1e-3
#define SPIKE_RATIO 3.0     /* a worst case this far over the mean is not noise ... */
#define SPIKE_FLOOR_US 5.0  /* ... once it is also this far over it in absolute time */
#define IDLE_LOAD_LIMIT 1.0 /* above this the numbers are other processes' as much as ours */

enum { EXIT_WITHIN_BUDGET = 0, EXIT_OVER_BUDGET = 1, EXIT_USAGE = 2 };

typedef struct {
    double group_mean_us[BENCH_GROUP_COUNT];
    int32_t ran, skipped;
} Sums;

typedef struct {
    const char *view_name;
    double cpu_us;
    bool is_default;
} ViewTotal;

static const char *const GROUP_NAME[BENCH_GROUP_COUNT] = {
    [BENCH_SIM] = "sim",
    [BENCH_DRAW_TOPDOWN] = "topdown",
    [BENCH_DRAW_SIDE] = "side",
    [BENCH_SUBMIT] = "submit",
    [BENCH_GPU] = "gpu",
    [BENCH_PART] = "part",
    [BENCH_OFF_FRAME] = "off-frame",
};

static const BenchGroup DRAW_GROUP_OF_VIEW[VIEW_KIND_COUNT] = {
    [VIEW_TOPDOWN] = BENCH_DRAW_TOPDOWN,
    [VIEW_SIDE] = BENCH_DRAW_SIDE,
};

/* File scope: the BENCH lines register here before main, with no context to pass. */
static Bench *first_bench;

static bool one_line_per_frame_group(void);
static void print_header(void);
static bool run_matching(const char *filter, Sums *out_sums);
static void print_row(const Bench *bench);
static double mean_us(const Bench *bench);
static bool print_totals(const Sums *sums, bool filtered);
static bool print_view_total(ViewTotal total);

int main(int argc, char **argv) {
    if (argc > 2) {
        fprintf(stderr, "usage: %s [filter]\n", argv[0]);
        return EXIT_USAGE;
    }
    const char *filter = argc == 2 ? argv[1] : NULL;
    Sums sums = { { 0 }, 0, 0 };
    if (!one_line_per_frame_group()) {
        return EXIT_USAGE;
    }
    print_header();
    if (!run_matching(filter, &sums)) {
        return EXIT_USAGE;
    }
    return print_totals(&sums, filter != NULL) ? EXIT_WITHIN_BUDGET : EXIT_OVER_BUDGET;
}

void bench_register(Bench *bench) {
    Bench **link = &first_bench;
    while (*link) {
        int file_order = strcmp((*link)->file, bench->file);
        bool later = (*link)->group > bench->group ||
                     ((*link)->group == bench->group &&
                      (file_order > 0 || (file_order == 0 && (*link)->line > bench->line)));
        if (later) {
            break;
        }
        link = &(*link)->next;
    }
    bench->next = *link;
    *link = bench;
}

void bench_skip(Bench *bench, const char *reason) {
    bench->skip_reason = reason;
}

void bench_note(Bench *bench, const char *text) {
    snprintf(bench->note, sizeof bench->note, "%.*s", BENCH_NOTE_CHARS - 1, text);
}

/* The totals add the frame groups up, so a system with a line of its own in one would be
 * counted twice: there and inside the whole-step or whole-draw line. The list is sorted by
 * group, so two lines of one group are neighbours. */
static bool one_line_per_frame_group(void) {
    for (const Bench *bench = first_bench; bench && bench->next; bench = bench->next) {
        const Bench *next = bench->next;
        if (bench->group == next->group && bench->group < BENCH_PART) {
            fprintf(stderr, "%s:%d: \"%s\": group %s already has \"%s\"; use BENCH_PART\n",
                    next->file, next->line, next->name, GROUP_NAME[next->group], bench->name);
            return false;
        }
    }
    return true;
}

static void print_header(void) {
    double load = 0;
    FILE *f = fopen("/proc/loadavg", "r");
    bool known = f && fscanf(f, "%lf", &load) == 1;
    if (f) {
        fclose(f);
    }
    printf("bench: %d measured frames after %d warm-up, release build", BENCH_MEASURED_FRAMES,
           BENCH_WARMUP_FRAMES);
    if (known) {
        printf(", load %.2f%s", load,
               load > IDLE_LOAD_LIMIT ? " (NOT IDLE: rerun for real numbers)" : "");
    }
    printf("\n%-44s %-9s %10s %10s %10s\n", "system", "group", "mean ms", "worst ms", "budget ms");
}

/* false when a line did not time every frame once or nothing matched: mistakes, not results */
static bool run_matching(const char *filter, Sums *out_sums) {
    for (Bench *bench = first_bench; bench; bench = bench->next) {
        if (filter && !strstr(bench->name, filter)) {
            continue;
        }
        bench->run(bench);
        out_sums->ran++;
        out_sums->skipped += bench->skip_reason != NULL;
        if (!bench->skip_reason && bench->samples != BENCH_MEASURED_FRAMES) {
            printf("%s:%d: bench \"%s\" timed %d scopes in %d frames\n", bench->file, bench->line,
                   bench->name, bench->samples, BENCH_MEASURED_FRAMES);
            return false;
        }
        print_row(bench);
        out_sums->group_mean_us[bench->group] += mean_us(bench);
    }
    if (out_sums->ran == 0) {
        printf("no bench line matches \"%s\"\n", filter);
    }
    return out_sums->ran > 0;
}

static void print_row(const Bench *bench) {
    printf("%-44s %-9s ", bench->name, GROUP_NAME[bench->group]);
    if (bench->skip_reason) {
        printf("skipped (%s)\n", bench->skip_reason);
        return;
    }
    double mean = mean_us(bench);
    printf("%10.5f %10.5f ", mean * MS_PER_US, bench->worst_us * MS_PER_US);
    if (bench->budget_us > BENCH_NO_BUDGET) {
        printf("%10.5f", bench->budget_us * MS_PER_US);
    } else {
        printf("%10s", "-");
    }
    if (bench->budget_us > BENCH_NO_BUDGET && mean > bench->budget_us) {
        printf("  OVER");
    }
    if (bench->worst_us > SPIKE_RATIO * mean && bench->worst_us - mean > SPIKE_FLOOR_US) {
        printf("  SPIKE");
    }
    if (bench->note[0]) {
        printf("  (%s)", bench->note);
    }
    putchar('\n');
}

static double mean_us(const Bench *bench) {
    return bench->samples ? bench->sum_us / bench->samples : 0;
}

/* false when the default view's frame is over the budget */
static bool print_totals(const Sums *sums, bool filtered) {
    const double *group_mean_us = sums->group_mean_us;
    Settings defaults;
    settings_defaults(&defaults);
    double sim_us = group_mean_us[BENCH_SIM], submit_us = group_mean_us[BENCH_SUBMIT];
    double default_draw_us = group_mean_us[DRAW_GROUP_OF_VIEW[defaults.view]];
    printf("split: sim %.3f / %.3f ms, render (default view draw + submit) %.3f / %.3f ms\n",
           sim_us * MS_PER_US, SIM_SPLIT_US * MS_PER_US, (default_draw_us + submit_us) * MS_PER_US,
           RENDER_SPLIT_US * MS_PER_US);
    printf("gpu: %.3f ms per frame, beside the CPU total\n", group_mean_us[BENCH_GPU] * MS_PER_US);
    bool default_within = true;
    for (int32_t view = 0; view < VIEW_KIND_COUNT; view++) {
        ViewTotal total = { view_of((ViewKind)view)->name,
                            sim_us + group_mean_us[DRAW_GROUP_OF_VIEW[view]] + submit_us,
                            (ViewKind)view == defaults.view };
        bool within = print_view_total(total);
        default_within = default_within && (within || !total.is_default);
    }
    if (filtered || sums->skipped) {
        printf("partial: the totals cover only the %d line(s) that ran\n",
               sums->ran - sums->skipped);
    }
    return default_within;
}

static bool print_view_total(ViewTotal total) {
    bool within = total.cpu_us <= FRAME_BUDGET_US;
    printf("TOTAL %.2f / %.2f ms  %s%s: sim + draw + submit%s\n", total.cpu_us * MS_PER_US,
           FRAME_BUDGET_US * MS_PER_US, total.view_name,
           total.is_default ? " (the default view)" : "", within ? "" : "  OVER BUDGET");
    return within;
}
