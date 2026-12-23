/* stats: running moments for the statistical checks on the hash, the rng and
 * the noise. Doubles throughout, so a million float samples lose nothing. */
#ifndef STATS_H
#define STATS_H
#include <math.h>

typedef struct { /* one variable: mean, variance, range */
    double count, sum, sum_sq, min, max;
} Moments;

typedef struct { /* two variables: Pearson correlation */
    double count, sum_a, sum_b, sum_aa, sum_bb, sum_ab;
} Correlation;

static inline void moments_add(Moments *m, double v) {
    m->min = m->count == 0 || v < m->min ? v : m->min;
    m->max = m->count == 0 || v > m->max ? v : m->max;
    m->count += 1;
    m->sum += v;
    m->sum_sq += v * v;
}
static inline double moments_mean(const Moments *m) {
    return m->sum / m->count;
}
static inline double moments_variance(const Moments *m) {
    double mean = moments_mean(m);
    return m->sum_sq / m->count - mean * mean;
}
static inline void correlation_add(Correlation *c, double a, double b) {
    c->count += 1;
    c->sum_a += a;
    c->sum_b += b;
    c->sum_aa += a * a;
    c->sum_bb += b * b;
    c->sum_ab += a * b;
}
static inline double correlation_r(const Correlation *c) {
    double cov = c->sum_ab / c->count - c->sum_a / c->count * c->sum_b / c->count;
    double var_a = c->sum_aa / c->count - c->sum_a / c->count * c->sum_a / c->count;
    double var_b = c->sum_bb / c->count - c->sum_b / c->count * c->sum_b / c->count;
    return cov / sqrt(var_a * var_b);
}
#endif
