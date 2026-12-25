#include "flat_cloth.h"

#include <assert.h>
#include <stdbool.h>

#define ROUNDS 300
#define GIVES 0.4f /* so much of what a thread is too long or too short is put right in a round */
#define STIFF 0.2f
#define IRONINGS 3

typedef struct { /* from a point to the next one, to the one under it, and between these two */
    float across_m, down_m, slant_m;
} Threads;

static void measure(const FlatNet *net, Threads *threads);
static void pull_threads(const FlatNet *net, const Threads *threads, Vec2 *flat);
static void pull_even(Vec2 *a, Vec2 *b, float long_m, bool holds_a, bool holds_b);
static void smooth(const FlatNet *net, float share, Vec2 *flat);

/* Pulled at its threads alone it would crumple, so it is stiff at first and gives way. */
void flat_cloth_lay(const FlatNet *net, Vec2 *flat) {
    assert(net->cols * net->rows <= FLAT_CLOTH_POINTS);
    Threads threads[FLAT_CLOTH_POINTS];
    measure(net, threads);
    for (int32_t round = 0; round < ROUNDS; round++) {
        pull_threads(net, threads, flat);
        smooth(net, STIFF * (1 - (float)round / ROUNDS), flat);
    }
    for (int32_t i = 0; i < IRONINGS; i++) {
        smooth(net, 1, flat);
        pull_threads(net, threads, flat);
    }
}

static void measure(const FlatNet *net, Threads *threads) {
    for (int32_t i = 0; i < net->cols * net->rows; i++) {
        const int32_t col = i % net->cols, row = i / net->cols;
        const Vec3 *here = net->points + i;
        const Vec3 next = here[col < net->cols - 1 ? 1 : 0];
        const Vec3 under = here[row < net->rows - 1 ? net->cols : 0];
        const float larger = net->larger[row];
        threads[i] = (Threads){ larger * vec3_len(vec3_sub(next, *here)),
                                larger * vec3_len(vec3_sub(under, *here)),
                                larger * vec3_len(vec3_sub(under, next)) };
    }
}

static void pull_threads(const FlatNet *net, const Threads *threads, Vec2 *flat) {
    const int32_t cols = net->cols;
    for (int32_t i = 0; i < cols * net->rows; i++) {
        const bool has_next = i % cols < cols - 1, has_under = i / cols < net->rows - 1;
        const bool is_held = i < net->held, is_next_held = i + 1 < net->held;
        if (has_next) {
            pull_even(&flat[i], &flat[i + 1], threads[i].across_m, is_held, is_next_held);
        }
        if (has_under) {
            pull_even(&flat[i], &flat[i + cols], threads[i].down_m, is_held, false);
        }
        if (has_next && has_under) {
            pull_even(&flat[i + 1], &flat[i + cols], threads[i].slant_m, is_next_held, false);
        }
    }
}

/* they come nearer to lying `long_m` apart; one that is held stays */
static void pull_even(Vec2 *a, Vec2 *b, float long_m, bool holds_a, bool holds_b) {
    if (holds_a && holds_b) {
        return;
    }
    const Vec2 way = vec2_sub(*b, *a);
    const float now_m = fmaxf(vec2_len(way), 1e-5f);
    const float share = (holds_a || holds_b ? 1.0f : 0.5f) * GIVES * (now_m - long_m) / now_m;
    if (!holds_a) {
        *a = vec2_add(*a, vec2_scale(way, share));
    }
    if (!holds_b) {
        *b = vec2_sub(*b, vec2_scale(way, share));
    }
}

/* each point goes towards the middle of its neighbours */
static void smooth(const FlatNet *net, float share, Vec2 *flat) {
    const int32_t cols = net->cols;
    for (int32_t i = net->held; i < cols * net->rows; i++) {
        const int32_t row = i / cols, col = i % cols;
        Vec2 to = flat[i];
        if (col > 0 && col < cols - 1) {
            to = vec2_scale(vec2_add(flat[i - 1], flat[i + 1]), 0.5f);
        }
        if (row > 0 && row < net->rows - 1) {
            const Vec2 along = vec2_scale(vec2_add(flat[i - cols], flat[i + cols]), 0.5f);
            to = vec2_scale(vec2_add(to, along), 0.5f);
        }
        flat[i] = vec2_add(flat[i], vec2_scale(vec2_sub(to, flat[i]), share));
    }
}
