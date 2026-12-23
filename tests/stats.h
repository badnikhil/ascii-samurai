/* stats: running moments for the statistical checks on the hash, the rng and
 * the noise. Doubles throughout, so a million float samples lose nothing. */
#ifndef STATS_H
#define STATS_H
#include <math.h>

typedef struct { /* one variable: mean, variance, skew, kurtosis */
    double count, sum, sum_sq, sum_cube, sum_fourth, min, max;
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
    m->sum_cube += v * v * v;
    m->sum_fourth += v * v * v * v;
}
static inline double moments_mean(const Moments *m) {
    return m->sum / m->count;
}
static inline double moments_variance(const Moments *m) {
    double mean = moments_mean(m);
    return m->sum_sq / m->count - mean * mean;
}
/* third and fourth central moments over sigma^3 and sigma^4: 0 and 3 for a normal */
static inline double moments_skew(const Moments *m) {
    double mean = moments_mean(m), var = moments_variance(m);
    double third =
        m->sum_cube / m->count - 3 * mean * m->sum_sq / m->count + 2 * mean * mean * mean;
    return third / (var * sqrt(var));
}
static inline double moments_kurtosis(const Moments *m) {
    double mean = moments_mean(m), var = moments_variance(m);
    double fourth = m->sum_fourth / m->count - 4 * mean * m->sum_cube / m->count +
                    6 * mean * mean * m->sum_sq / m->count - 3 * mean * mean * mean * mean;
    return fourth / (var * var);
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
