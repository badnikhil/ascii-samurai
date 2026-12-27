#include "pipes.h"

#include "hero_shape.h"

#define BESIDE 0.01f /* of the way: over so much the change of the sizes is taken */

static void add_net(const PipeSink *to, const Pipe *pipe);
static void add_triangles(SolidMesh *mesh, int32_t first, const Pipe *pipe, int32_t step);

void pipe_add(PipeSink *to, const Pipe *pipe) {
    if (to->mesh) {
        add_net(to, pipe);
        to->count++;
        return;
    }
    PipeWay *out = &to->ways[to->count++];
    for (int32_t i = 0; i < pipe->count; i++) {
        const Vec3 at = vec3_sub(pipe->points[i], to->origin);
        out->points[i] = (Vec4){ at.x, at.y, at.z, 0 };
    }
    /* as in shape_ring */
    const Vec3 along = vec3_sub(pipe->points[pipe->count - 1], pipe->points[0]);
    const bool is_up = vec3_dot(vec3_cross(pipe->side, along), pipe->upper) > 0;
    out->points[0].w = (float)pipe->count;
    out->points[1].w = is_up ? 1 : -1;
    out->points[2].w = pipe->wider;
    out->side = (Vec4){ pipe->side.x, pipe->side.y, pipe->side.z, (float)to->self };
}

/* What deer.glsl needs to know of a point of a pipe: pos: where on the ring it is, cosine and sine,
 * and how far along; normal: half the breadth and the depth there, metres; place: how fast these
 * two change along the pipe. */
static void add_net(const PipeSink *to, const Pipe *pipe) {
    SolidMesh *mesh = to->mesh;
    const int32_t across = pipe->cols + 1, first = mesh->vertex_count; /* the seam twice */
    if (first + across * pipe->rows > mesh->vertex_max ||
        mesh->index_count + 6 * across * pipe->rows > mesh->index_max) {
        mesh->left_out++;
        return;
    }
    for (int32_t row = 0; row < pipe->rows; row++) {
        const float t = (float)row / (float)(pipe->rows - 1);
        const float before = fmaxf(t - BESIDE, 0), after = fminf(t + BESIDE, 1);
        float size[2], less[2], more[2];
        shape_measure(&pipe->sizes[0][0], pipe->size_rows, 3, t, size);
        shape_measure(&pipe->sizes[0][0], pipe->size_rows, 3, before, less);
        shape_measure(&pipe->sizes[0][0], pipe->size_rows, 3, after, more);
        const Vec2 half = { size[0] * pipe->size_m, size[1] * pipe->size_m };
        const float per = pipe->size_m / (after - before);
        for (int32_t col = 0; col < across; col++) {
            const float u = (float)col / (float)pipe->cols;
            mesh->vertices[mesh->vertex_count++] = (MeshVertex){
                .pos = { cosf(TAU_F * u), sinf(TAU_F * u), t },
                .normal = { half.x, half.y, 0 },
                .place = { (more[0] - less[0]) * per, (more[1] - less[1]) * per },
                .weave = { u, t * pipe->long_m, TAU_F * sqrtf(0.5f * vec2_dot(half, half)) },
                .stuff = pipe->stuff,
                .part = (uint8_t)to->count,
                .share = to->share
            };
        }
    }
    add_triangles(mesh, first, pipe, to->step);
}

static void add_triangles(SolidMesh *mesh, int32_t first, const Pipe *pipe, int32_t step) {
    const int32_t across = pipe->cols + 1, last = pipe->rows - 1;
    for (int32_t row = 0; row < last; row += step) {
        const int32_t below = (row + step < last ? row + step : last) * across;
        for (int32_t col = 0; col < pipe->cols; col += step) {
            const int32_t next = col + step < pipe->cols ? col + step : pipe->cols;
            const int32_t here = first + row * across, there = first + below;
            const int32_t corners[6] = { here + col,  there + col, here + next,
                                         here + next, there + col, there + next };
            for (int32_t i = 0; i < 6; i++) {
                mesh->indices[mesh->index_count++] = (uint32_t)corners[i];
            }
        }
    }
}
