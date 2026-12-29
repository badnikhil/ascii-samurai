/* A trunk on the ground. Her blade parts it by the energy rule of the standing tree, where the edge
 * went through its middle; what is left without boughs is a log, and rolls. */
#include "village_faces.h"
#include "wood.h"

#define SAME_NOTCH_M 0.2f    /* a blow so near to the last one goes on with its cut */
#define MOST_ASLANT 0.35f    /* the least cosine between the trunk and the way square to a cut */
#define PARTS_MAX 4
#define SPRINGS_APART_M 0.03f /* each: a bent trunk lets go; else the slanted ends hook into each other */
#define STANDS_FROM 0.95f    /* a log so upright stands on the corners of its end */
#define STOOPS_WITHIN_M 1.7f
#define STOOPS_ASIDE_M 0.25f /* so far to each side of the way she looks */
#define STOOPS_BELOW_M 0.75f /* over her feet: what lies higher her cuts reach as they are */

typedef struct {
    Vec3 at, normal; /* in the world; square to the cut */
    float radius_m;
} Crossing;

static bool cross_trunk(const WoodPiece *piece, Vec3 origin, const BladeCut *cut, Crossing *out);
static void part_trunk(Wood *wood, int32_t number, const WoodAround *around, const Crossing *at,
                       float paid_j);

/* a place on the trunk, which is measured from the foot of the tree, from Wood.origin */
static Vec3 on_trunk(const WoodPiece *piece, Vec3 from_foot) {
    return wood_from_piece(piece, vec3_add(piece->tree.foot, from_foot));
}

void wood_log_feel_blade(Wood *wood, const WoodAround *around) {
    const int32_t count = wood_count(wood); /* not those that this very blow makes */
    for (int32_t i = 0; i < count; i++) {
        WoodPiece *piece = &wood->pieces[i];
        Crossing at;
        if (!wood_is_trunk(piece) || !cross_trunk(piece, wood->origin, around->cut, &at)) {
            continue;
        }
        const BladeLine *blade = &around->blade;
        const Vec3 along = vec3_norm(vec3_sub(on_trunk(piece, piece->tree.trunk[0].to),
                                              on_trunk(piece, piece->tree.trunk[0].from)));
        const float square = fmaxf(fabsf(vec3_dot(at.normal, along)), MOST_ASLANT);
        const float whole_j = surface_of_timber(&piece->timber).cut_j_per_m2 * PI_F *
                              at.radius_m * at.radius_m / square;
        const Vec3 on = vec3_sub(wood_to_piece(piece, vec3_sub(at.at, wood->origin)),
                                 piece->tree.foot);
        const bool goes_on = vec3_len(vec3_sub(on, piece->tree.notch_at)) < SAME_NOTCH_M;
        const float had_j = goes_on ? piece->tree.notch_j : 0;
        const float paid_j = had_j + cut_claim(around->cut, fmaxf(whole_j - had_j, 0));
        wood->is_struck = true;
        wood_tell(wood, &(WoodKnock){ .kind = WOOD_BITE,
                                      .at_m = vec3_lerp(blade->base, blade->tip, 0.5f),
                                      .hard = paid_j - had_j });
        if (paid_j > WOOD_BREAKS_AT * whole_j) {
            part_trunk(wood, i, around, &at, paid_j);
        } else {
            piece->tree.notch_at = on;
            piece->tree.notch_j = paid_j;
        }
    }
}

/* cut_sweep_hit_segment wants what it cuts to stand: the axes change places until it does */
static Vec3 stood_up(Vec3 v, int32_t axis) {
    return axis == 0   ? (Vec3){ v.y, v.z, v.x }
           : axis == 1 ? (Vec3){ v.z, v.x, v.y }
                       : v;
}

static bool cross_piece(const CutSweep *sweep, Vec3 from, Vec3 to, float *out_share) {
    const Vec3 way = vec3_sub(to, from);
    const float x = fabsf(way.x), y = fabsf(way.y), z = fabsf(way.z);
    const int32_t axis = x > y && x > z ? 0 : y > z ? 1 : 2;
    CutSweep stood = *sweep;
    stood.from = (BladeLine){ stood_up(sweep->from.base, axis), stood_up(sweep->from.tip, axis) };
    stood.to = (BladeLine){ stood_up(sweep->to.base, axis), stood_up(sweep->to.tip, axis) };
    stood.min = stood_up(sweep->min, axis);
    stood.max = stood_up(sweep->max, axis);
    const Vec3 a = stood_up(from, axis), b = stood_up(to, axis);
    const bool rises = b.z > a.z;
    const CutHit hit = cut_sweep_hit_segment(&stood, rises ? a : b, rises ? b : a);
    const float share = hit.height_m / fabsf(b.z - a.z);
    *out_share = rises ? share : 1 - share;
    return hit.is_hit;
}

static bool cross_trunk(const WoodPiece *piece, Vec3 origin, const BladeCut *cut, Crossing *out) {
    for (int32_t s = 0; s < cut->count; s++) {
        const CutSweep *sweep = &cut->sweep[s];
        for (int32_t i = 0; i < piece->tree.trunk_count; i++) {
            const TreeWood *part = &piece->tree.trunk[i];
            const Vec3 from = vec3_add(origin, on_trunk(piece, part->from));
            const Vec3 to = vec3_add(origin, on_trunk(piece, part->to));
            float share;
            if (cross_piece(sweep, from, to, &share)) {
                const Vec3 blade = vec3_sub(sweep->from.tip, sweep->from.base);
                const Vec3 goes = vec3_lerp(sweep->vel_base, sweep->vel_tip, 0.5f);
                *out = (Crossing){ .at = vec3_lerp(from, to, share),
                                   .normal = vec3_norm(vec3_cross(goes, blade)),
                                   .radius_m = lerpf(part->from_m, part->to_m, share) };
                return true;
            }
        }
    }
    return false;
}

static void part_trunk(Wood *wood, int32_t number, const WoodAround *around, const Crossing *at,
                       float paid_j) {
    const WoodPiece *from = &wood->pieces[number];
    const Vec3 middle = vec3_sub(at->at, wood->origin), on = wood_to_piece(from, middle);
    const Vec3 out = wood_along_piece(from, at->normal);
    static WoodPiece parts[PARTS_MAX]; /* too large for the stack */
    const int32_t count = wood_split(
        from, &(WoodPlane){ { out, vec3_dot(out, on) }, &on, 1, 0 }, parts, PARTS_MAX);
    if (count < 2) {
        return;
    }
    for (int32_t i = 0; i < count; i++) {
        const float side = vec3_dot(vec3_sub(parts[i].at, middle), at->normal) < 0 ? -1 : 1;
        parts[i].at = vec3_add(parts[i].at, vec3_scale(at->normal, side * SPRINGS_APART_M));
    }
    const WoodShove shove = wood_shove_by(around->blade_mps, middle, paid_j);
    for (int32_t i = 0; i < wood_count(wood); i++) { /* only these two shine from the blade */
        WoodPiece *old = &wood->pieces[i];
        old->is_parted = old->is_parted && old->tree.number != from->tree.number;
    }
    wood_note_cut(wood, number, at->at, paid_j); /* first: then nothing else wakes it */
    (void)wood_leave_parts(wood, number, parts, count, &shove, around);
}

int32_t wood_log_lowest(const WoodPiece *piece, Vec3 up, Vec3 out[WOOD_LOG_PLACES]) {
    int32_t count = 0;
    for (int32_t i = 0; i < piece->tree.trunk_count && piece->tree.bough_count == 0 &&
                        !piece->is_fast; i++) {
        const TreeWood *part = &piece->tree.trunk[i];
        const Vec3 ends[2] = { on_trunk(piece, part->from), on_trunk(piece, part->to) };
        const Vec3 along = vec3_norm(vec3_sub(ends[1], ends[0]));
        const float leans = vec3_dot(up, along);
        if (fabsf(leans) > STANDS_FROM) {
            return 0;
        }
        const Vec3 down = vec3_norm(vec3_sub(vec3_scale(along, leans), up));
        out[count++] = vec3_add(ends[0], vec3_scale(down, part->from_m));
        out[count++] = vec3_add(ends[1], vec3_scale(down, part->to_m));
    }
    return count;
}

Vec2 wood_log_ahead(const Wood *wood, Vec3 her, Vec2 ahead) {
    Vec2 nearest = { STOOPS_WITHIN_M, 0 };
    const Vec2 left = { -ahead.y, ahead.x };
    for (int32_t i = 0; i < wood_count(wood); i++) {
        const WoodPiece *piece = &wood->pieces[i];
        for (int32_t k = 0; k < piece->tree.trunk_count && wood_is_trunk(piece); k++) {
            const Vec3 a = vec3_add(wood->origin, on_trunk(piece, piece->tree.trunk[k].from));
            const Vec3 b = vec3_add(wood->origin, on_trunk(piece, piece->tree.trunk[k].to));
            const Vec2 from = { a.x - her.x, a.y - her.y }, by = { b.x - a.x, b.y - a.y };
            /* where it comes nearest to the line ahead of her */
            const float aside_m = vec2_dot(from, left), turns_m = vec2_dot(by, left);
            const float share = fabsf(turns_m) > 1e-4f ? clampf(-aside_m / turns_m, 0, 1) : 0;
            const Vec2 at = vec2_add(from, vec2_scale(by, share));
            const float far_m = vec2_dot(at, ahead), up_m = lerpf(a.z, b.z, share) - her.z;
            if (fabsf(vec2_dot(at, left)) < STOOPS_ASIDE_M && far_m > 0 && far_m < nearest.x &&
                up_m < STOOPS_BELOW_M) {
                nearest = (Vec2){ far_m, up_m };
            }
        }
    }
    return nearest.x < STOOPS_WITHIN_M ? nearest : (Vec2){ 0, 0 };
}
