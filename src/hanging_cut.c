#include "hanging_cut.h"

#include <math.h>
#include <string.h>

#define LEAST_PART 0.06f /* of a thread: nearer to its end nothing is cut off */
#define LEAST_NODES 3    /* of a thread */

static bool cut_threads(HungCloth *hung, int32_t piece, const CutSweep *sweep);
static void part_in_two(HungCloth *hung, int32_t piece);

void hanging_cut(HungCloth *hung, const CutSweep *sweep) {
    for (int32_t i = hung->cloth.piece_count - 1; i >= 0; i--) {
        const ClothPiece *piece = &hung->cloth.pieces[i];
        const bool goes_on = cut_threads(hung, i, sweep);
        int32_t through = 0;
        for (int32_t k = 0; k < threads_of(hung, piece); k++) {
            through += hung->parts[i].cut_at[k] >= 0;
        }
        if (through == threads_of(hung, piece) || (!goes_on && through > 0)) {
            part_in_two(hung, i);
        }
    }
}

/* sweep: NULL when no blade is there; whether it cut one */
static bool cut_threads(HungCloth *hung, int32_t piece, const CutSweep *sweep) {
    const ClothPiece *nodes = &hung->cloth.pieces[piece];
    HungPart *part = &hung->parts[piece];
    const int32_t links = nodes_along(hung, nodes) - 1;
    bool has_cut = false;
    for (int32_t k = 0; sweep && k < threads_of(hung, nodes); k++) {
        for (int32_t n = 0; n < links && part->cut_at[k] < 0; n++) {
            const Vec3 upper =
                vec3_add(hung->cloth.pos[node_on(hung, nodes, k, n)], hung->origin);
            const Vec3 lower =
                vec3_add(hung->cloth.pos[node_on(hung, nodes, k, n + 1)], hung->origin);
            if (upper.z - lower.z < 1e-3f) { /* level: cut.h asks for a stem that stands */
                continue;
            }
            const CutHit hit = cut_sweep_hit_segment(sweep, lower, upper);
            if (hit.is_hit) {
                const float share = 1 - hit.height_m / (upper.z - lower.z);
                part->cut_at[k] = lerpf(part->from[k], part->to[k],
                                        ((float)n + share) / (float)links);
                has_cut = true;
            }
        }
    }
    return has_cut;
}

/* where a thread of the old cloth is, share 0..1 down the whole breadth */
static Vec3 on_thread(const HungCloth *hung, const Vec3 *nodes, int32_t piece, int32_t thread,
                      float share) {
    const ClothPiece *of = &hung->cloth.pieces[piece];
    const HungPart *part = &hung->parts[piece];
    const int32_t links = nodes_along(hung, of) - 1;
    const float from = part->from[thread], to = part->to[thread];
    const float at = clampf((share - from) / (to - from), 0, 1) * (float)links;
    const int32_t n = at < (float)(links - 1) ? (int32_t)at : links - 1;
    return vec3_lerp(nodes[node_on(hung, of, thread, n)], nodes[node_on(hung, of, thread, n + 1)],
                     at - (float)n);
}

/* adds a part of `was` that goes on as its cloth moved */
static void carry_over(HungCloth *hung, const HungCloth *was, int32_t piece, const HungPart *part,
                       int32_t along) {
    hanging_add_part(hung, part, along);
    const ClothPiece *now = &hung->cloth.pieces[hung->cloth.piece_count - 1];
    for (int32_t k = 0; k < threads_of(hung, now); k++) {
        for (int32_t n = 0; n < along; n++) {
            const int32_t node = node_on(hung, now, k, n);
            const float share = lerpf(part->from[k], part->to[k], (float)n / (float)(along - 1));
            hung->cloth.pos[node] = on_thread(was, was->cloth.pos, piece, k, share);
            hung->cloth.prev[node] = on_thread(was, was->cloth.prev, piece, k, share);
            hung->cloth.vel_mps[node] = on_thread(was, was->cloth.vel_mps, piece, k, share);
        }
    }
}

static void part_in_two(HungCloth *hung, int32_t piece) {
    const HungCloth was = *hung;
    const ClothPiece *whole = &was.cloth.pieces[piece];
    const int32_t threads = threads_of(hung, whole), along = nodes_along(hung, whole);
    HungPart upper = was.parts[piece], lower = upper;
    float mean = 0;
    for (int32_t k = 0; k < threads; k++) {
        int32_t cut = k; /* the nearest thread the blade went through */
        for (int32_t by = 1; upper.cut_at[cut] < 0; by++) {
            cut = k >= by && upper.cut_at[k - by] >= 0 ? k - by : k + by < threads ? k + by : k;
        }
        const float from = upper.from[k], room = LEAST_PART * (lower.to[k] - from);
        const float at = clampf(upper.cut_at[cut], from + room, lower.to[k] - room);
        mean += (at - from) / ((lower.to[k] - from) * (float)threads);
        upper.to[k] = lower.from[k] = at;
    }
    for (int32_t k = 0; k < HANGING_THREADS_MAX; k++) {
        upper.cut_at[k] = lower.cut_at[k] = hung->parts[piece].cut_at[k] = -1;
        upper.heat[k] = 0; /* fire goes off with the lower part */
        upper.burns[k] = upper.is_charred[k] = false;
    }
    if (along < 3 || was.cloth.piece_count == CLOTH_PIECES_MAX ||
        was.cloth.node_count + threads > CLOTH_NODES_MAX) {
        return; /* too small to be cut again */
    }
    const int32_t above = (int32_t)clampf(roundf(mean * (float)(along - 1)), 1, (float)(along - 2));
    memset(&hung->cloth, 0, sizeof hung->cloth);
    for (int32_t i = 0; i < was.cloth.piece_count; i++) {
        if (i == piece) {
            carry_over(hung, &was, i, &upper, above + 1);
            carry_over(hung, &was, i, &lower, along - above);
        } else {
            carry_over(hung, &was, i, &was.parts[i], nodes_along(hung, &was.cloth.pieces[i]));
        }
    }
}

/* how much of its threads there is, of all of it 1 */
static float share_left(const HungPart *part, int32_t threads) {
    float sum = 0;
    for (int32_t k = 0; k < threads; k++) {
        sum += part->to[k] - part->from[k];
    }
    return sum / (float)threads;
}

void hanging_shorten(HungCloth *hung, const HungPart *parts) {
    const HungCloth was = *hung;
    memset(&hung->cloth, 0, sizeof hung->cloth);
    for (int32_t i = 0; i < was.cloth.piece_count; i++) {
        const ClothPiece *piece = &was.cloth.pieces[i];
        const float left = share_left(&parts[i], threads_of(&was, piece));
        if (piece->held_rows == 0 && left < LEAST_PART) {
            continue;
        }
        const int32_t links = (int32_t)ceilf(left * (float)(hanging_nodes_whole(&was, i) - 1));
        const int32_t most = nodes_along(&was, piece);
        const int32_t along = links + 1 < LEAST_NODES ? LEAST_NODES : links + 1;
        carry_over(hung, &was, i, &parts[i], along < most ? along : most);
    }
}
