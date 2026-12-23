#include "solid_mesh.h"

#include <stdio.h>
#include <stdlib.h>

#include "hash.h"

#define SCALE_HELD_STEPS 0.75f /* half a step would be the border */
#define KEPT_WITHIN 1.35f /* the number of letters may be off by this ratio */

static Vec3 net_point(const MeshNet *net, int32_t col, int32_t row);
static Vec3 normal_at(const MeshNet *net, int32_t col, int32_t row);
static float measure_down(const MeshNet *net, float *out_share);
static float measure_across(const MeshNet *net);
static LetterCount letter_count(SolidMesh *mesh, uint32_t seed, Vec2 fitting);
static float row_at(const float *share, int32_t rows, float v);
static int32_t clamp_row(const MeshNet *net, int32_t row);

bool mesh_init(SolidMesh *mesh, int32_t vertices, int32_t indices, int32_t letters) {
    *mesh = (SolidMesh){ .vertex_max = vertices, .index_max = indices, .letter_max = letters, .letter_scale = 1 };
    mesh->vertices = malloc((size_t)vertices * sizeof *mesh->vertices);
    mesh->indices = malloc((size_t)indices * sizeof *mesh->indices);
    mesh->letters = malloc((size_t)letters * sizeof *mesh->letters);
    if (!mesh->vertices || !mesh->indices || !mesh->letters) {
        fprintf(stderr, "mesh: cannot allocate %d vertices\n", vertices);
        mesh_shutdown(mesh);
        return false;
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

void mesh_add_net(SolidMesh *mesh, const MeshNet *net) {
    const int32_t cols = net->cols + net->closed; /* the seam's points twice: `place` jumps there */
    const int32_t quads = (cols - 1) * (net->rows - 1);
    if (mesh->vertex_count + cols * net->rows > mesh->vertex_max ||
        mesh->index_count + quads * 6 > mesh->index_max) {
        mesh->left_out++;
        return;
    }
    const uint32_t first = (uint32_t)mesh->vertex_count;
    for (int32_t row = 0; row < net->rows; row++) {
        for (int32_t col = 0; col < cols; col++) {
            const Vec2 place = { (float)col / (float)(cols - 1),
                                 (float)row / (float)(net->rows - 1) };
            mesh->vertices[mesh->vertex_count++] = (MeshVertex){
                net_point(net, col, row), normal_at(net, col, row), place, net->stuff, { 0 }
            };
        }
    }
    uint32_t *index = mesh->indices + mesh->index_count;
    for (int32_t row = 0; row + 1 < net->rows; row++) {
        for (int32_t col = 0; col + 1 < cols; col++) {
            const uint32_t a = first + (uint32_t)(col + row * cols), b = a + 1;
            const uint32_t c = a + (uint32_t)cols, d = c + 1;
            const uint32_t two[6] = { a, c, b, b, c, d };
            for (int32_t i = 0; i < 6; i++) {
                *index++ = two[i];
            }
        }
    }
    mesh->index_count += quads * 6;
}

/* Every other row starts half a letter further on, like bricks: columns of letters would read as
 * stripes. */
void mesh_scale_letters(SolidMesh *mesh, float wanted) {
    const float off = log2f(wanted / mesh->letter_scale) * 2; /* in steps */
    if (fabsf(off) > SCALE_HELD_STEPS) {
        mesh->letter_scale = exp2f(roundf(log2f(wanted) * 2) / 2);
    }
}

void mesh_add_letters(SolidMesh *mesh, const MeshNet *net, Vec2 cell_m) {
    cell_m = vec2_scale(cell_m, mesh->letter_scale);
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
            const Vec3 across =
                vec3_sub(mesh_net_at(net, u + du, v), mesh_net_at(net, u - du, v));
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
    for (int32_t row = 0; row < ring_count; row++) {
        const MeshRing *ring = &rings[row];
        for (int32_t col = 0; col < cols; col++) {
            const float turn = TAU_F * (float)col / (float)cols;
            *out_points++ =
                vec3_add(ring->middle, vec3_add(vec3_scale(ring->right, cosf(turn)),
                                                vec3_scale(ring->ahead, sinf(turn))));
        }
    }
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

/* From the neighbours. Where a row is drawn together to one point, as at the ends of an egg, the
 * next row that is not says which way is across. */
static Vec3 normal_at(const MeshNet *net, int32_t col, int32_t row) {
    const Vec3 down = vec3_sub(net_point(net, col, row + 1), net_point(net, col, row - 1));
    Vec3 across = vec3_sub(net_point(net, col + 1, row), net_point(net, col - 1, row));
    if (vec3_dot(across, across) < 1e-10f) {
        const int32_t inner = row == 0 ? 1 : net->rows - 2;
        across = vec3_sub(net_point(net, col + 1, inner), net_point(net, col - 1, inner));
    }
    return vec3_norm(vec3_cross(down, across));
}
