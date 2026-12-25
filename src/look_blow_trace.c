#include "look_blow_trace.h"

#include <string.h>

#define MARK_OUT_M 0.3f    /* what is seen may stand out so far from the solid thing */
#define MARK_DEEP_M 0.7f   /* and so far behind it: the doors behind the edge of a veranda */
#define MARK_FAN 5         /* ways to look for that, to each side */
#define MARK_FAN_RAD 0.22f /* from one to the next */
#define MARK_BREAK_M 0.05f /* a face so much deeper than the one beside it is another thing */
#define MARK_LEAST_PLACES 3

static void note_near(LookScene *look, const BlowMark *mark);
static void trace_along(const LookScene *look, const BlowMark *mark, const Vec3 *way,
                        BlowTrace *trace);
static bool way_to_face(const LookScene *look, const BlowMark *mark, Vec3 *out_way);
static bool first_seen(const LookScene *look, Vec3 from, Vec3 way, float *in_out_m);
static Vec3 mark_place(const BlowMark *mark, float share, float least_m);

const BlowTrace *look_blow_trace(LookScene *look, const BlowMark *mark, int32_t nth) {
    BlowTrace *trace = &look->blow.traces[nth];
    if (trace->seed == mark->seed) {
        return trace;
    }
    *trace = (BlowTrace){ .seed = mark->seed };
    if (look->set.mesh.index_count == 0) { /* things are drawn as they are solid */
        return trace;
    }
    Vec3 way;
    note_near(look, mark);
    trace_along(look, mark, NULL, trace);
    if (trace->count == 0 && way_to_face(look, mark, &way)) {
        trace_along(look, mark, &way, trace);
    }
    trace->is_bare = trace->count == 0;
    return trace;
}

bool look_blow_is_whole(const BlowMark *mark) {
    return !mark->is_line && mark->to_rad - mark->from_rad > 2 * MARK_PART_MOST_RAD;
}

Vec3 look_blow_stroke_place(const BlowMark *mark, const BlowTrace *trace, float share,
                            float least_m) {
    if (trace->count == 0) {
        return mark_place(mark, share, look_blow_is_whole(mark) ? least_m : 0);
    }
    const float at = clampf(share, 0, 1) * (float)(trace->count - 1);
    const int32_t i = at < (float)(trace->count - 2) ? (int32_t)at : trace->count - 2;
    return vec3_lerp(trace->at[i], trace->at[i + 1], at - (float)i);
}

/* The faces that a ray of this mark can meet: 40 rays against all of the lane took 1 ms. */
static void note_near(LookScene *look, const BlowMark *mark) {
    const SolidMesh *mesh = &look->set.mesh;
    const Vec3 at = vec3_sub(mark->hit, look->set.at);
    const float reach_m = MARK_OUT_M + MARK_DEEP_M +
                          (look_blow_is_whole(mark) ? 2 * vec3_len(mark->right) : MARK_PART_M);
    const float middle[3] = { at.x, at.y, at.z };
    int32_t count = 0;
    /* ponytail: what is over BLOW_NEAR is not looked at; at the lantern there are 700 */
    for (int32_t i = 0; i + 2 < mesh->index_count && count < BLOW_NEAR; i += 3) {
        const Vec3 a = mesh->vertices[mesh->indices[i]].pos;
        const Vec3 b = mesh->vertices[mesh->indices[i + 1]].pos;
        const Vec3 c = mesh->vertices[mesh->indices[i + 2]].pos;
        const float corner[3][3] = { { a.x, b.x, c.x }, { a.y, b.y, c.y }, { a.z, b.z, c.z } };
        bool is_near = true;
        for (int32_t k = 0; k < 3 && is_near; k++) {
            const float *on = corner[k];
            is_near = fminf(on[0], fminf(on[1], on[2])) < middle[k] + reach_m &&
                      fmaxf(on[0], fmaxf(on[1], on[2])) > middle[k] - reach_m;
        }
        look->blow.near[count] = i;
        count += is_near;
    }
    look->blow.near_count = count;
}

/* Straight inwards, or all of it along `way`. Only the longest piece without a break is kept. */
static void trace_along(const LookScene *look, const BlowMark *mark, const Vec3 *way,
                        BlowTrace *trace) {
    Vec3 places[BLOW_TRACE], before = { 0, 0, 0 };
    int32_t run = 0;
    for (int32_t i = 0; i < BLOW_TRACE; i++) {
        const Vec3 at = mark_place(mark, (float)i / (BLOW_TRACE - 1), 0);
        const Vec3 off = vec3_sub(at, mark->middle);
        const Vec3 out = mark->is_line ? mark->normal : vec3_norm((Vec3){ off.x, off.y, 0 });
        const Vec3 in = way ? *way : vec3_scale(out, -1);
        const Vec3 from = vec3_sub(at, vec3_scale(in, MARK_OUT_M));
        const float deep_m = way ? MARK_DEEP_M : mark->is_line ? MARK_OUT_M : vec3_len(off);
        float in_m = MARK_OUT_M + deep_m;
        if (!first_seen(look, from, in, &in_m)) {
            run = 0;
            continue;
        }
        const Vec3 place = vec3_add(from, vec3_scale(in, in_m - MARK_OFF_M));
        const float apart_m = run > 0 ? vec3_len(vec3_sub(place, places[run - 1])) : 0;
        if (apart_m > MARK_BREAK_M + vec3_len(vec3_sub(at, before))) {
            run = 0;
        }
        places[run++] = place;
        before = at;
        if (run >= MARK_LEAST_PLACES && run > trace->count) {
            trace->count = run;
            memcpy(trace->at, places, (size_t)run * sizeof places[0]);
        }
    }
}

/* level, from where the blade hit: the nearest face about the way it went */
static bool way_to_face(const LookScene *look, const BlowMark *mark, Vec3 *out_way) {
    float near_m = MARK_DEEP_M;
    bool is_found = false;
    if (vec2_len((Vec2){ mark->normal.x, mark->normal.y }) < 0.1f) {
        return false;
    }
    for (int32_t i = -MARK_FAN; i <= MARK_FAN; i++) {
        const float to_rad = atan2f(-mark->normal.y, -mark->normal.x) + MARK_FAN_RAD * (float)i;
        const Vec3 way = { cosf(to_rad), sinf(to_rad), 0 };
        if (first_seen(look, mark->hit, way, &near_m)) {
            *out_way = way;
            is_found = true;
        }
    }
    return is_found;
}

/* whether a face lies within *in_out_m of `from`, and then how far (Moller and Trumbore 1997) */
static bool first_seen(const LookScene *look, Vec3 from, Vec3 way, float *in_out_m) {
    const LookSet *set = &look->set;
    const Vec3 at = vec3_sub(from, set->at);
    bool is_seen = false;
    for (int32_t i = 0; i < look->blow.near_count; i++) {
        const uint32_t *corner = &set->mesh.indices[look->blow.near[i]];
        const Vec3 a = set->mesh.vertices[corner[0]].pos;
        const Vec3 ab = vec3_sub(set->mesh.vertices[corner[1]].pos, a);
        const Vec3 ac = vec3_sub(set->mesh.vertices[corner[2]].pos, a);
        const Vec3 p = vec3_cross(way, ac), s = vec3_sub(at, a), q = vec3_cross(s, ab);
        const float det = vec3_dot(ab, p);
        if (fabsf(det) < 1e-9f) {
            continue;
        }
        const float u = vec3_dot(s, p) / det, v = vec3_dot(way, q) / det, m = vec3_dot(ac, q) / det;
        if (u >= 0 && v >= 0 && u + v <= 1 && m > 0 && m < *in_out_m) {
            *in_out_m = m;
            is_seen = true;
        }
    }
    return is_seen;
}

static Vec3 mark_place(const BlowMark *mark, float share, float least_m) {
    if (mark->is_line) {
        return vec3_add(mark->middle, vec3_scale(mark->right, 2 * share - 1));
    }
    const float turn = lerpf(mark->from_rad, mark->to_rad, share);
    const float wider = fmaxf(1, least_m / fmaxf(vec3_len(mark->right), 1e-3f));
    return vec3_add(mark->middle, vec3_add(vec3_scale(mark->right, wider * cosf(turn)),
                                           vec3_scale(mark->ahead, wider * sinf(turn))));
}
