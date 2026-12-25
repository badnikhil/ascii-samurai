#include "hero_shape.h"

static float slope_at(const float *table, int32_t rows, int32_t cols, int32_t row, int32_t col);

void shape_measure(const float *table, int32_t rows, int32_t cols, float key, float *out) {
    const float way = table[(rows - 1) * cols] > table[0] ? 1.0f : -1.0f;
    int32_t row = 0;
    while (row < rows - 2 && (key - table[(row + 1) * cols]) * way > 0) {
        row++;
    }
    const float *a = table + row * cols, *b = a + cols;
    const float step = b[0] - a[0], t = clampf((key - a[0]) / step, 0, 1);
    const float t2 = t * t, t3 = t2 * t;
    for (int32_t col = 1; col < cols; col++) {
        out[col - 1] = a[col] * (2 * t3 - 3 * t2 + 1) + b[col] * (3 * t2 - 2 * t3) +
                       step * (slope_at(table, rows, cols, row, col) * (t3 - 2 * t2 + t) +
                               slope_at(table, rows, cols, row + 1, col) * (t3 - t2));
    }
}

/* Of a smooth curve through the rows that never swings past one of them (Fritsch and Carlson). */
static float slope_at(const float *table, int32_t rows, int32_t cols, int32_t row, int32_t col) {
    if (row == 0 || row == rows - 1) {
        return 0;
    }
    const float *here = table + row * cols, *before = here - cols, *after = here + cols;
    const float a = (here[col] - before[col]) / (here[0] - before[0]);
    const float b = (after[col] - here[col]) / (after[0] - here[0]);
    return a * b <= 0 ? 0 : 2 * a * b / (a + b);
}

void shape_weights(float t, float out[4]) {
    const float t2 = t * t, t3 = t2 * t;
    out[0] = 0.5f * (-t3 + 2 * t2 - t);
    out[1] = 0.5f * (3 * t3 - 5 * t2 + 2);
    out[2] = 0.5f * (-3 * t3 + 4 * t2 + t);
    out[3] = 0.5f * (t3 - t2);
}

Vec3 shape_curve(const Vec3 p[4], float t) {
    float w[4];
    shape_weights(t, w);
    return (Vec3){ w[0] * p[0].x + w[1] * p[1].x + w[2] * p[2].x + w[3] * p[3].x,
                   w[0] * p[0].y + w[1] * p[1].y + w[2] * p[2].y + w[3] * p[3].y,
                   w[0] * p[0].z + w[1] * p[1].z + w[2] * p[2].z + w[3] * p[3].z };
}

Vec3 shape_way(const Vec3 *points, int32_t count, float t) {
    const float at = clampf(t, 0, 1) * (float)(count - 1);
    const int32_t i = at >= (float)(count - 1) ? count - 2 : (int32_t)at;
    const Vec3 a = points[i], b = points[i + 1];
    /* past the ends the curve goes straight on */
    const Vec3 before = i > 0 ? points[i - 1] : vec3_sub(vec3_scale(a, 2), b);
    const Vec3 after = i + 2 < count ? points[i + 2] : vec3_sub(vec3_scale(b, 2), a);
    const Vec3 four[4] = { before, a, b, after };
    return shape_curve(four, at - (float)i);
}

MeshRing shape_ring(Vec3 middle, Vec3 along, Vec3 side, Vec2 half_m) {
    const Vec3 way = vec3_norm(along);
    const Vec3 right = vec3_norm(vec3_sub(side, vec3_scale(way, vec3_dot(side, way))));
    return (MeshRing){ middle, vec3_scale(right, half_m.x),
                       vec3_scale(vec3_cross(right, way), half_m.y) };
}
