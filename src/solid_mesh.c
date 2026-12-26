#include "solid_mesh.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#include "hash.h"

#define ROUND_COLS_MAX 128
#define KEPT_WITHIN 1.35f /* the number of letters may be off by this ratio */

static Vec3 net_point(const MeshNet *net, int32_t col, int32_t row);
static void add_row(const MeshNet *net, int32_t row, int32_t cols, MeshVertex *out);
static float measure_down(const MeshNet *net, float *out_share);
static float measure_across(const MeshNet *net);
static LetterCount letter_count(SolidMesh *mesh, uint32_t seed, Vec2 fitting);
static float row_at(const float *share, int32_t rows, float v);
static void make_unit(float *restrict x, float *restrict y, float *restrict z, int32_t count);
static int32_t clamp_row(const MeshNet *net, int32_t row);
static const Vec2 *ways_round(int32_t cols);

bool mesh_init(SolidMesh *mesh, int32_t vertices, int32_t indices, int32_t letters) {
    *mesh = (SolidMesh){ .vertex_max = vertices, .index_max = indices, .letter_max = letters };
    mesh->vertices = malloc((size_t)vertices * sizeof *mesh->vertices);
    mesh->indices = malloc((size_t)indices * sizeof *mesh->indices);
    mesh->letters = malloc((size_t)letters * sizeof *mesh->letters);
    if (!mesh->vertices || !mesh->indices || !mesh->letters) {
        fprintf(stderr, "mesh: cannot allocate %d vertices\n", vertices);
        mesh_shutdown(mesh);
        return false;
    }
    for (int32_t cols = 1; cols <= ROUND_COLS_MAX; cols++) {
        ways_round(cols); /* now, while only one thread asks for them */
    }
    return true;
}

void mesh_shutdown(SolidMesh *mesh) {
    free(mesh->vertices);
    free(mesh->indices);
    free(mesh->letters);
    *mesh = (SolidMesh){ 0 };
}

void mesh_clear(SolidMesh *mesh) {
    mesh->vertex_count = mesh->index_count = mesh->letter_count = mesh->left_out = 0;
}

void mesh_motion(const SolidMesh *mesh, int32_t first, int32_t end, MeshMotion *out) {
    for (int32_t i = first; i < end; i++) {
        out[i] = (MeshMotion){ mesh->vertices[i].pos, mesh->vertices[i].normal };
    }
}

void mesh_add_net(SolidMesh *mesh, const MeshNet *net) {
    const int32_t cols = net->cols + net->closed; /* the seam's points twice: `place` jumps there */
    const int32_t quads = (cols - 1) * (net->rows - 1);
    if (mesh->vertex_count + cols * net->rows > mesh->vertex_max ||
        mesh->index_count + quads * 6 > mesh->index_max) {
        mesh->left_out++;
        return;
    }
    for (int32_t row = 0; row < net->rows; row++) {
        add_row(net, row, cols, mesh->vertices + mesh->vertex_count + row * cols);
    }
    uint32_t *index = mesh->indices + mesh->index_count;
    for (int32_t row = 0; row + 1 < net->rows; row++) {
        const uint32_t first = (uint32_t)(mesh->vertex_count + row * cols);
        for (int32_t col = 0; col + 1 < cols; col++, index += 6) {
            const uint32_t a = first + (uint32_t)col, c = a + (uint32_t)cols;
            index[0] = a;
            index[1] = c;
            index[2] = a + 1;
            index[3] = a + 1;
            index[4] = c;
            index[5] = c + 1;
        }
    }
    mesh->vertex_count += cols * net->rows;
    mesh->index_count += quads * 6;
}

/* PERF: some 30 000 points a picture when three men fight: the neighbours are found by adding, not
 * by net_point, and the normals made unit four at a time. */
static void add_row(const MeshNet *net, int32_t row, int32_t cols, MeshVertex *out) {
    const Vec3 *here = net->points + row * net->cols;
    const Vec3 *above = net->points + clamp_row(net, row - 1) * net->cols;
    const Vec3 *below = net->points + clamp_row(net, row + 1) * net->cols;
    const Vec3 *inner = net->points + (row == 0 ? 1 : net->rows - 2) * net->cols;
    const int32_t last = net->cols - 1;
    const float down_place = (float)row / (float)(net->rows - 1);
    float x[ROUND_COLS_MAX + 1], y[ROUND_COLS_MAX + 1], z[ROUND_COLS_MAX + 1];
    assert(cols <= ROUND_COLS_MAX + 1);
    for (int32_t at = 0; at < net->cols; at++) {
        const int32_t before = at > 0 ? at - 1 : net->closed ? last : 0;
        const int32_t after = at < last ? at + 1 : net->closed ? 0 : last;
        Vec3 across = vec3_sub(here[after], here[before]);
        /* Where a row is drawn together to one point, as at the ends of an egg, the next row that
         * is not says which way is across. */
        if (vec3_dot(across, across) < 1e-10f) {
            across = vec3_sub(inner[after], inner[before]);
        }
        const Vec3 normal = vec3_cross(vec3_sub(below[at], above[at]), across);
        x[at] = normal.x;
        y[at] = normal.y;
        z[at] = normal.z;
    }
    make_unit(x, y, z, net->cols);
    for (int32_t col = 0; col < cols; col++) {
        const int32_t at = col > last ? 0 : col; /* the seam's points twice */
        out[col] = (MeshVertex){
            .pos = here[at],
            .normal = { x[at], y[at], z[at] },
            .place = { (float)col / (float)(cols - 1), down_place },
            .stuff = net->stuff,
        };
    }
}

/* as vec3_norm */
static void make_unit(float *restrict x, float *restrict y, float *restrict z, int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        const float len = sqrtf(x[i] * x[i] + y[i] * y[i] + z[i] * z[i]);
        const float times = len == 0 ? 1 : 1 / len;
        x[i] *= times;
        y[i] *= times;
        z[i] *= times;
    }
}

/* Every other row starts half a letter further on, like bricks: columns of letters would read as
 * stripes. */
void mesh_add_letters(SolidMesh *mesh, const MeshNet *net, Vec2 cell_m) {
    float share[MESH_RINGS_MAX];
    const Vec2 size_m = { measure_across(net), measure_down(net, share) };
    const LetterCount count =
        letter_count(mesh, net->seed, (Vec2){ size_m.x / cell_m.x, size_m.y / cell_m.y });
    const int32_t cols = count.cols, rows = count.rows;
    if (mesh->letter_count + cols * rows > mesh->letter_max) {
        mesh->left_out++;
        return;
    }
    const float du = 0.5f / (float)net->cols, dv = 0.5f / (float)net->rows;
    const Vec2 half_m = { 0.5f * size_m.x / (float)cols, 0.5f * size_m.y / (float)rows };
    for (int32_t row = 0; row < rows; row++) {
        for (int32_t col = 0; col < cols; col++) {
            const float half = net->closed ? 0.5f * (float)(row & 1) : 0.0f;
            const float u = ((float)col + 0.5f + half) / (float)cols;
            const float v = row_at(share, net->rows, ((float)row + 0.5f) / (float)rows);
            const Vec3 across = vec3_sub(mesh_net_at(net, u + du, v), mesh_net_at(net, u - du, v));
            const Vec3 down = vec3_sub(mesh_net_at(net, u, v + dv), mesh_net_at(net, u, v - dv));
            mesh->letters[mesh->letter_count++] = (MeshLetter){
                .pos = mesh_net_at(net, u, v),
                .normal = vec3_norm(vec3_cross(down, across)),
                .grain = vec3_norm(down),
                .half_m = half_m,
                .place = { u, v },
                .seed = hash2_u32(col, row, net->seed),
                .stuff = net->stuff,
            };
        }
    }
}

void mesh_net_round(const MeshRing *rings, int32_t ring_count, int32_t cols, Vec3 *out_points) {
    const Vec2 *way = ways_round(cols);
    for (int32_t row = 0; row < ring_count; row++) {
        const MeshRing *ring = &rings[row];
        for (int32_t col = 0; col < cols; col++) {
            *out_points++ = vec3_add(ring->middle, vec3_add(vec3_scale(ring->right, way[col].x),
                                                            vec3_scale(ring->ahead, way[col].y)));
        }
    }
}

/* PERF: how far right and ahead each column of a ring lies, worked out once for each number of
 * columns: a man's hair alone is a hundred pipes. */
static const Vec2 *ways_round(int32_t cols) {
    static Vec2 kept[ROUND_COLS_MAX + 1][ROUND_COLS_MAX];
    assert(cols > 0 && cols <= ROUND_COLS_MAX);
    Vec2 *way = kept[cols];
    if (way[0].x == 0) { /* the first column lies at (1, 0) */
        for (int32_t col = cols - 1; col >= 0; col--) {
            const float turn = TAU_F * (float)col / (float)cols;
            way[col] = (Vec2){ cosf(turn), sinf(turn) };
        }
    }
    return way;
}

Vec3 mesh_net_at(const MeshNet *net, float u, float v) {
    const float x = u * (float)(net->closed ? net->cols : net->cols - 1);
    const float y = clampf(v, 0, 1) * (float)(net->rows - 1);
    const int32_t col = floor_to_i32(x), row = floor_to_i32(y);
    const float along = x - (float)col;
    const Vec3 above = vec3_lerp(net_point(net, col, row), net_point(net, col + 1, row), along);
    const Vec3 below =
        vec3_lerp(net_point(net, col, row + 1), net_point(net, col + 1, row + 1), along);
    return vec3_lerp(above, below, y - (float)row);
}

/* As many as fit, or as many as there were unless that is now far off. */
static LetterCount letter_count(SolidMesh *mesh, uint32_t seed, Vec2 fitting) {
    const LetterCount fresh = { 1 + (int32_t)fitting.x, 1 + (int32_t)fitting.y };
    if (seed == 0 || seed >= MESH_KEPT) {
        return fresh;
    }
    LetterCount *kept = &mesh->kept[seed];
    const float x = (float)kept->cols / (fitting.x + 0.5f);
    const float y = (float)kept->rows / (fitting.y + 0.5f);
    if (x < 1 / KEPT_WITHIN || x > KEPT_WITHIN || y < 1 / KEPT_WITHIN || y > KEPT_WITHIN) {
        *kept = fresh;
    }
    return *kept;
}

/* How far down the net each row of points lies, as a share of the whole length: the rows of a pipe
 * with round ends are close together there, and its letters must not be. Returns that length. */
static float measure_down(const MeshNet *net, float *out_share) {
    const int32_t apart = 1 + net->cols / 4;
    out_share[0] = 0;
    for (int32_t row = 1; row < net->rows; row++) {
        float step_m = 0;
        for (int32_t col = 0; col < net->cols; col += apart) {
            step_m += vec3_len(vec3_sub(net_point(net, col, row), net_point(net, col, row - 1)));
        }
        out_share[row] = out_share[row - 1] + step_m;
    }
    const float whole_m = fmaxf(out_share[net->rows - 1], 1e-9f);
    for (int32_t row = 1; row < net->rows; row++) {
        out_share[row] /= whole_m;
    }
    return whole_m / (float)((net->cols + apart - 1) / apart);
}

/* the longest row */
static float measure_across(const MeshNet *net) {
    float longest_m = 0;
    for (int32_t row = 0; row < net->rows; row++) {
        float row_m = 0;
        for (int32_t col = 1; col < net->cols + net->closed; col++) {
            row_m += vec3_len(vec3_sub(net_point(net, col, row), net_point(net, col - 1, row)));
        }
        longest_m = fmaxf(longest_m, row_m);
    }
    return longest_m;
}

/* the net's own v, 0..1, of the place a share v of its length down */
static float row_at(const float *share, int32_t rows, float v) {
    int32_t row = 1;
    while (row < rows - 1 && share[row] < v) {
        row++;
    }
    const float step = fmaxf(share[row] - share[row - 1], 1e-9f);
    return ((float)(row - 1) + clampf((v - share[row - 1]) / step, 0, 1)) / (float)(rows - 1);
}

static Vec3 net_point(const MeshNet *net, int32_t col, int32_t row) {
    if (net->closed) {
        col = (col + net->cols) % net->cols;
    } else {
        col = col < 0 ? 0 : col >= net->cols ? net->cols - 1 : col;
    }
    return net->points[col + clamp_row(net, row) * net->cols];
}

static int32_t clamp_row(const MeshNet *net, int32_t row) {
    return row < 0 ? 0 : row >= net->rows ? net->rows - 1 : row;
}
