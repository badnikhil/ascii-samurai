#include "cut.h"

#define ALMOST_PARALLEL 1e-4f /* radians: then a straight way is the turn */

static CutSweep sweep_of_piece(const BladeWay *way, int32_t piece);
static Vec3 lowest(Vec3 a, Vec3 b);
static Vec3 highest(Vec3 a, Vec3 b);

BladeLine blade_line_between(const BladeLine *from, const BladeLine *to, float share) {
    const Vec3 a = vec3_sub(from->tip, from->base), b = vec3_sub(to->tip, to->base);
    const Vec3 base = vec3_lerp(from->base, to->base, share);
    const float angle = atan2f(vec3_len(vec3_cross(a, b)), vec3_dot(a, b));
    Vec3 blade = vec3_lerp(a, b, share);
    if (angle > ALMOST_PARALLEL) {
        const float per_sine = 1 / sinf(angle);
        blade = vec3_add(vec3_scale(a, sinf((1 - share) * angle) * per_sine),
                         vec3_scale(b, sinf(share * angle) * per_sine));
    }
    return (BladeLine){ base, vec3_add(base, blade) };
}

void blade_way_through(BladeWay *way, const BladeLine *from, const BladeLine *to) {
    way->line[0] = *from;
    for (int32_t i = 1; i < CUT_PIECES; i++) {
        way->line[i] = blade_line_between(from, to, (float)i / CUT_PIECES);
    }
    way->line[CUT_PIECES] = *to;
}

float blade_hasuji(const BladeWay *way, float share, float out) {
    const BladeLine line = blade_line_between(&way->line[0], &way->line[CUT_PIECES], share);
    const Vec3 blade = vec3_norm(vec3_sub(line.tip, line.base));
    const Vec3 vel = vec3_lerp(way->vel_base, way->vel_tip, out);
    /* along itself the blade slices, whichever way the edge looks */
    const Vec3 across = vec3_sub(vel, vec3_scale(blade, vec3_dot(vel, blade)));
    const Vec3 edge = vec3_norm(vec3_lerp(way->edge_from, way->edge_to, share));
    return vec3_dot(vec3_norm(across), edge);
}

void cut_along(BladeCut *cut, const BladeWay *way) {
    for (int32_t i = 0; i < CUT_PIECES; i++) {
        cut->sweep[i] = sweep_of_piece(way, i);
    }
    cut->count = CUT_PIECES;
    cut->energy_j = way->energy_j;
    cut->blunt = way->blunt;
    cut->claimed_j = 0;
}

float cut_claim(BladeCut *cut, float joules) {
    const float dearer = 1 + cut->blunt, needs_j = joules * dearer;
    const float got_j = clampf(needs_j, 0, cut->energy_j - cut->claimed_j);
    cut->claimed_j += got_j;
    return got_j == needs_j ? joules : got_j / dearer; /* to the last bit what was asked */
}

static CutSweep sweep_of_piece(const BladeWay *way, int32_t piece) {
    const BladeLine *from = &way->line[piece], *to = &way->line[piece + 1];
    const float middle = ((float)piece + 0.5f) / CUT_PIECES;
    return (CutSweep){
        .from = *from,
        .to = *to,
        .vel_base = way->vel_base,
        .vel_tip = way->vel_tip,
        .edge = vec3_norm(vec3_lerp(way->edge_from, way->edge_to, middle)),
        .hasuji = blade_hasuji(way, middle, 1),
        .min = lowest(lowest(from->base, from->tip), lowest(to->base, to->tip)),
        .max = highest(highest(from->base, from->tip), highest(to->base, to->tip)),
    };
}

static Vec3 lowest(Vec3 a, Vec3 b) {
    return (Vec3){ fminf(a.x, b.x), fminf(a.y, b.y), fminf(a.z, b.z) };
}

static Vec3 highest(Vec3 a, Vec3 b) {
    return (Vec3){ fmaxf(a.x, b.x), fmaxf(a.y, b.y), fmaxf(a.z, b.z) };
}
