#include "cloth_body.h"

#include <assert.h>

typedef struct { /* a run of nodes */
    Cloth *cloth;
    int32_t first, end;
    float margin_m;
} Nodes;

static bool is_inside(const Cloth *cloth, const ClothPiece *piece, int32_t first, LimbRound limb);
static void bring_back_over(Cloth *cloth, const ClothPiece *piece, int32_t first, LimbRound limb);
static void keep_out_of_rod(Nodes nodes, const SolidRod *was, const SolidRod *now);
static void keep_out_of_oval(Nodes nodes, const SolidOval *was, const SolidOval *now);
static void keep_out_of_stack(Nodes nodes, int32_t index, const BodySolids *was,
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

/* the trunk last: a node between an arm and the trunk ends outside the trunk */
void cloth_keep_out(Cloth *cloth, const ClothPiece *piece, ClothUnder under, const BodySolids *was,
                    const BodySolids *now) {
    const Nodes nodes = { cloth, piece->first + piece->held_rows * piece->cols,
                          piece->first + piece->rows * piece->cols, under.margin_m };
    for (int32_t i = 0; i < now->rod_count; i++) {
        if (under.stuffs & now->rods[i].stuff) {
            keep_out_of_rod(nodes, &was->rods[i], &now->rods[i]);
        }
    }
    for (int32_t i = 0; i < now->oval_count; i++) {
        if (under.stuffs & now->ovals[i].stuff) {
            keep_out_of_oval(nodes, &was->ovals[i], &now->ovals[i]);
        }
    }
    for (int32_t i = 0; i < BODY_STACK_COUNT; i++) {
        if (under.stuffs & STUFF_BIT(BODY_STACKS[i].stuff)) {
            keep_out_of_stack(nodes, i, was, now);
        }
    }
}

/* whether a line from the limb crosses the ring an odd number of times */
static bool is_inside(const Cloth *cloth, const ClothPiece *piece, int32_t first, LimbRound limb) {
    const Vec3 ahead = vec3_cross(limb.up, (Vec3){ 0, limb.up.z, -limb.up.y });
    const Vec3 aside = vec3_cross(limb.up, ahead);
    const Vec3 last = vec3_sub(cloth->pos[first + limb.last_col % piece->cols], limb.middle);
    float ahead_a = vec3_dot(last, ahead), aside_a = vec3_dot(last, aside);
    bool inside = false;
    for (int32_t col = limb.first_col; col <= limb.last_col; col++) {
        const Vec3 b = vec3_sub(cloth->pos[first + col % piece->cols], limb.middle);
        const float ahead_b = vec3_dot(b, ahead), aside_b = vec3_dot(b, aside);
        if ((aside_a > 0) != (aside_b > 0)) {
            const float crossing = (ahead_a * aside_b - ahead_b * aside_a) / (aside_b - aside_a);
            inside = inside != (crossing > 0);
        }
        ahead_a = ahead_b;
        aside_a = aside_b;
    }
    return inside;
}

void cloth_keep_round(Cloth *cloth, const ClothPiece *piece, int32_t row, LimbRound limb) {
    const int32_t first = piece->first + row * piece->cols;
    if (!is_inside(cloth, piece, first, limb)) {
        bring_back_over(cloth, piece, first, limb);
        return;
    }
    for (int32_t col = limb.first_col; col <= limb.last_col; col++) {
        Vec3 *node = &cloth->pos[first + col % piece->cols];
        const Vec3 off = vec3_sub(*node, limb.middle);
        const Vec3 out = vec3_sub(off, vec3_scale(limb.up, vec3_dot(off, limb.up)));
        const float out_sq = vec3_dot(out, out);
        if (out_sq < limb.radius_m * limb.radius_m && out_sq > 0) {
            *node = vec3_add(*node, vec3_scale(out, limb.radius_m / sqrtf(out_sq) - 1));
        }
    }
}

/* The limb has stepped over an edge of the ring: over the nearest of those that it is beyond. That
 * one goes back to the other side of it. */
static void bring_back_over(Cloth *cloth, const ClothPiece *piece, int32_t first, LimbRound limb) {
    Vec3 push = { 0, 0, 0 };
    int32_t node_a = first, node_b = first;
    float nearest_m = INFINITY, at_b = 0;
    for (int32_t col = limb.first_col; col < limb.last_col; col++) {
        const int32_t a = first + col % piece->cols, b = first + (col + 1) % piece->cols;
        const Vec3 to_limb = vec3_sub(limb.middle, cloth->pos[a]);
        const Vec3 out = vec3_cross(vec3_sub(cloth->pos[b], cloth->pos[a]), limb.up);
        const float across_sq = vec3_dot(out, out);
        const float along = vec3_dot(vec3_cross(limb.up, out), to_limb);
        const float beyond = vec3_dot(out, to_limb);
        if (along < 0 || along > across_sq || beyond < 0 || across_sq == 0) {
            continue; /* the limb is not beside this edge, or on its right side */
        }
        const float per_m = 1 / sqrtf(across_sq);
        if (beyond * per_m < nearest_m) {
            nearest_m = beyond * per_m;
            push = vec3_scale(out, (nearest_m + limb.radius_m) * per_m);
            at_b = along / across_sq;
            node_a = a;
            node_b = b;
        }
    }
    const float at_a = 1 - at_b, share = 1 / (at_a * at_a + at_b * at_b);
    cloth->pos[node_a] = vec3_add(cloth->pos[node_a], vec3_scale(push, at_a * share));
    cloth->pos[node_b] = vec3_add(cloth->pos[node_b], vec3_scale(push, at_b * share));
}

/* PERF: most nodes are outside, and the loop that finds out has no choices in it, so that it is
 * vectorised. */
static void keep_out_of_rod(Nodes nodes, const SolidRod *was, const SolidRod *now) {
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
    }
}

/* measured in its half sizes an oval is a ball of radius 1 */
static void keep_out_of_oval(Nodes nodes, const SolidOval *was, const SolidOval *now) {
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
    }
}

static void keep_out_of_stack(Nodes nodes, int32_t index, const BodySolids *was,
                              const BodySolids *now) {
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
    }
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
