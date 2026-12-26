#include "cloth_body.h"

#include <assert.h>

/* A way out of one solid can lead into another: so often it is looked again at most. */
#define FREEING_ROUNDS 8

typedef struct { /* a run of nodes */
    Cloth *cloth;
    int32_t first, end;
    float margin_m;
} Nodes;

static bool keep_out_of_all(Nodes nodes, uint32_t stuffs, const BodySolids *was,
                            const BodySolids *now);
static bool keep_out_of_rod(Nodes nodes, const SolidRod *was, const SolidRod *now);
static bool keep_out_of_oval(Nodes nodes, const SolidOval *was, const SolidOval *now);
static bool keep_out_of_stack(Nodes nodes, int32_t index, const BodySolids *was,
                              const BodySolids *now);
static bool move_out_of_slices(Vec3 *at, const BodyStack *stack, float margin_m);
static BodySlice slice_at(const BodyStack *stack, float up_m);
static inline Vec3 along_axes(const BodyAxes *axes, Vec3 v);

void body_solids_at(BodySolids *solids, const BodyPose *pose, Vec3 origin, uint32_t stuffs) {
    solids->rod_count = solids->oval_count = 0;
    for (int32_t i = 0; i < BODY_ROD_COUNT; i++) {
        const BodyRod *rod = &BODY_RODS[i];
        const int32_t sides = stuffs & STUFF_BIT(rod->stuff) ? body_sides(rod->twice) : 0;
        assert(solids->rod_count + sides <= SOLID_RODS_MAX);
        for (int32_t side = 0; side < sides; side++) {
            solids->rods[solids->rod_count++] =
                (SolidRod){ vec3_sub(body_point(pose, &rod->a, side), origin),
                            vec3_sub(body_point(pose, &rod->b, side), origin), rod->radius_a_m,
                            rod->radius_b_m, STUFF_BIT(rod->stuff) };
        }
    }
    for (int32_t i = 0; i < BODY_OVAL_COUNT; i++) {
        const BodyOval *oval = &BODY_OVALS[i];
        const int32_t sides = stuffs & STUFF_BIT(oval->stuff) ? body_sides(oval->twice) : 0;
        assert(solids->oval_count + sides <= SOLID_OVALS_MAX);
        for (int32_t side = 0; side < sides; side++) {
            solids->ovals[solids->oval_count++] =
                (SolidOval){ vec3_sub(body_point(pose, &oval->middle, side), origin), oval->half,
                             pose->axes[oval->middle.turn], STUFF_BIT(oval->stuff) };
        }
    }
    for (int32_t i = 0; i < BODY_STACK_COUNT; i++) {
        solids->stack_foot[i] = vec3_sub(pose->joint[BODY_STACKS[i].joint], origin);
        solids->stack_axes[i] = pose->axes[BODY_STACKS[i].turn];
    }
}

/* First as the cloth lies there, with its thickness. The way out of the trunk may end in a
 * shoulder: from there it goes on over the bare skin until every node is free. */
void cloth_keep_out(Cloth *cloth, const ClothPiece *piece, ClothUnder under, const BodySolids *was,
                    const BodySolids *now) {
    Nodes nodes = { cloth, piece->first + piece->held_rows * piece->cols,
                    piece->first + piece->rows * piece->cols, under.margin_m };
    bool is_pushed = keep_out_of_all(nodes, under.stuffs, was, now);
    nodes.margin_m = 0;
    for (int32_t round = 0; is_pushed && round < FREEING_ROUNDS; round++) {
        is_pushed = keep_out_of_all(nodes, under.stuffs, was, now);
    }
}

/* the trunk last: a node that does not get free ends outside the trunk; whether any was inside */
static bool keep_out_of_all(Nodes nodes, uint32_t stuffs, const BodySolids *was,
                            const BodySolids *now) {
    bool is_pushed = false;
    for (int32_t i = 0; i < now->rod_count; i++) {
        if (stuffs & now->rods[i].stuff) {
            is_pushed |= keep_out_of_rod(nodes, &was->rods[i], &now->rods[i]);
        }
    }
    for (int32_t i = 0; i < now->oval_count; i++) {
        if (stuffs & now->ovals[i].stuff) {
            is_pushed |= keep_out_of_oval(nodes, &was->ovals[i], &now->ovals[i]);
        }
    }
    for (int32_t i = 0; i < BODY_STACK_COUNT; i++) {
        if (stuffs & STUFF_BIT(BODY_STACKS[i].stuff)) {
            is_pushed |= keep_out_of_stack(nodes, i, was, now);
        }
    }
    return is_pushed;
}

/* Beside the limb the cloth falls away like a tent, no steeper than 45 degrees. With no limit a
 * column that slides in front of a limb far behind it would be thrown forward. And it never hangs
 * past the middle of the limb: the back of a skirt got in front of a thigh so, and stayed there. */
#define TENT_SIN 0.707106781f
#define TENT_COS 0.707106781f
void cloth_keep_round(Cloth *cloth, const ClothPiece *piece, int32_t row, LimbRound limb) {
    const int32_t first = piece->first + row * piece->cols;
    for (int32_t col = limb.first_col; col < limb.end_col; col++) {
        const Vec2 side = limb.sides[col];
        const Vec3 out = vec3_add(vec3_scale(limb.fwd, side.x), vec3_scale(limb.left, side.y));
        Vec3 *node = &cloth->pos[first + col];
        const Vec3 off = vec3_sub(*node, limb.middle);
        const float x_m = vec3_dot(off, limb.fwd), y_m = vec3_dot(off, limb.left);
        const float beside_m = fabsf(side.x * y_m - side.y * x_m);
        const float radius_m = limb.radius_m - fmaxf(vec2_dot(side, limb.thinner), 0) +
                               fmaxf(vec2_dot(side, limb.broader), 0);
        const float on_limb_m = sqrtf(fmaxf(radius_m * radius_m - beside_m * beside_m, 0));
        const float lies_m = beside_m < radius_m * TENT_SIN
                                 ? on_limb_m
                                 : radius_m / TENT_COS - beside_m * (TENT_SIN / TENT_COS);
        const float short_m = fmaxf(lies_m, 0) - (x_m * side.x + y_m * side.y);
        if (short_m > 0) {
            *node = vec3_add(*node, vec3_scale(out, short_m));
        }
    }
}

/* PERF: most nodes are outside, and the loop that finds out has no choices in it, so that it is
 * vectorised. */
static bool keep_out_of_rod(Nodes nodes, const SolidRod *was, const SolidRod *now) {
    bool is_pushed = false;
    const Vec3 rod = vec3_sub(now->b, now->a);
    const float per_length_sq = 1 / fmaxf(vec3_dot(rod, rod), 1e-9f);
    const float radius_a_m = now->radius_a_m + nodes.margin_m;
    const float widens_m = now->radius_b_m - now->radius_a_m;
    const Vec3 *pos = nodes.cloth->pos + nodes.first;
    float along[CLOTH_NODES_MAX], radius_m[CLOTH_NODES_MAX], off_sq[CLOTH_NODES_MAX];
    const int32_t count = nodes.end - nodes.first;
    for (int32_t i = 0; i < count; i++) {
        const Vec3 from_a = vec3_sub(pos[i], now->a);
        along[i] = clampf(vec3_dot(from_a, rod) * per_length_sq, 0, 1);
        const Vec3 off = vec3_sub(from_a, vec3_scale(rod, along[i]));
        radius_m[i] = radius_a_m + widens_m * along[i];
        off_sq[i] = vec3_dot(off, off);
    }
    for (int32_t i = 0; i < count; i++) {
        if (off_sq[i] >= radius_m[i] * radius_m[i] || off_sq[i] == 0) {
            continue;
        }
        const Vec3 on_axis = vec3_add(now->a, vec3_scale(rod, along[i]));
        const Vec3 off = vec3_sub(pos[i], on_axis);
        cloth_push_out(nodes.cloth, nodes.first + i,
                       vec3_add(on_axis, vec3_scale(off, radius_m[i] / sqrtf(off_sq[i]))),
                       vec3_sub(on_axis, vec3_lerp(was->a, was->b, along[i])));
        is_pushed = true;
    }
    return is_pushed;
}

/* measured in its half sizes an oval is a ball of radius 1 */
static bool keep_out_of_oval(Nodes nodes, const SolidOval *was, const SolidOval *now) {
    bool is_pushed = false;
    const Vec3 half = { now->half.x + nodes.margin_m, now->half.y + nodes.margin_m,
                        now->half.z + nodes.margin_m };
    const float longest_m = fmaxf(fmaxf(half.x, half.y), half.z);
    for (int32_t i = nodes.first; i < nodes.end; i++) {
        const Vec3 off = vec3_sub(nodes.cloth->pos[i], now->centre);
        if (vec3_dot(off, off) >= longest_m * longest_m) {
            continue;
        }
        const Vec3 at = along_axes(&now->axes, off);
        const Vec3 ball = { at.x / half.x, at.y / half.y, at.z / half.z };
        const float radius_sq = vec3_dot(ball, ball);
        if (radius_sq >= 1 || radius_sq == 0) {
            continue;
        }
        const Vec3 out = vec3_scale(at, 1 / sqrtf(radius_sq));
        const Vec3 outside = vec3_add(now->centre, body_axes_vector(&now->axes, out));
        const Vec3 there_before = vec3_add(was->centre, body_axes_vector(&was->axes, out));
        cloth_push_out(nodes.cloth, i, outside, vec3_sub(outside, there_before));
        is_pushed = true;
    }
    return is_pushed;
}

static bool keep_out_of_stack(Nodes nodes, int32_t index, const BodySolids *was,
                              const BodySolids *now) {
    bool is_pushed = false;
    const BodyAxes *axes = &now->stack_axes[index];
    for (int32_t i = nodes.first; i < nodes.end; i++) {
        Vec3 at = along_axes(axes, vec3_sub(nodes.cloth->pos[i], now->stack_foot[index]));
        if (!move_out_of_slices(&at, &BODY_STACKS[index], nodes.margin_m)) {
            continue;
        }
        const Vec3 outside = vec3_add(now->stack_foot[index], body_axes_vector(axes, at));
        const Vec3 there_before =
            vec3_add(was->stack_foot[index], body_axes_vector(&was->stack_axes[index], at));
        cloth_push_out(nodes.cloth, i, outside, vec3_sub(outside, there_before));
        is_pushed = true;
    }
    return is_pushed;
}

Vec3 body_beside_trunk(const BodyPose *pose, Vec3 at) {
    for (int32_t i = 0; i < BODY_STACK_COUNT; i++) {
        const BodyAxes *axes = &pose->axes[BODY_STACKS[i].turn];
        const Vec3 foot = pose->joint[BODY_STACKS[i].joint];
        Vec3 local = along_axes(axes, vec3_sub(at, foot));
        if (move_out_of_slices(&local, &BODY_STACKS[i], 0)) {
            at = vec3_add(foot, body_axes_vector(axes, local));
        }
    }
    return at;
}

/* Between two slices the trunk is as wide as their sizes blended. Straight out, never up or down;
 * false if `at` was outside. */
static bool move_out_of_slices(Vec3 *at, const BodyStack *stack, float margin_m) {
    if (at->z < stack->slices[0].up_m || at->z > stack->slices[stack->count - 1].up_m) {
        return false;
    }
    const BodySlice slice = slice_at(stack, at->z);
    const float fwd_m = at->x - slice.fwd_m;
    const float fwd = fwd_m / (slice.half_fwd_m + margin_m);
    const float left = at->y / (slice.half_left_m + margin_m);
    const float radius_sq = fwd * fwd + left * left;
    if (radius_sq >= 1 || radius_sq == 0) {
        return false;
    }
    const float out = 1 / sqrtf(radius_sq);
    *at = (Vec3){ slice.fwd_m + fwd_m * out, at->y * out, at->z };
    return true;
}

/* `up_m` lies between the lowest and the highest */
static BodySlice slice_at(const BodyStack *stack, float up_m) {
    int32_t above = 1;
    while (above < stack->count - 1 && stack->slices[above].up_m < up_m) {
        above++;
    }
    const BodySlice a = stack->slices[above - 1], b = stack->slices[above];
    const float t = (up_m - a.up_m) / (b.up_m - a.up_m);
    return (BodySlice){ up_m, lerpf(a.half_left_m, b.half_left_m, t),
                        lerpf(a.half_fwd_m, b.half_fwd_m, t), lerpf(a.fwd_m, b.fwd_m, t) };
}

static inline Vec3 along_axes(const BodyAxes *axes, Vec3 v) {
    return (Vec3){ vec3_dot(v, axes->fwd), vec3_dot(v, axes->left), vec3_dot(v, axes->up) };
}
