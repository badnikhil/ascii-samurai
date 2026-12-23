#include "hero_mesh.h"

#include "hero_sword_draw.h"

/* how fine the nets are */
#define ROD_COLS 12
#define ROD_CAP_RINGS 3 /* of the round end of a rod, each */
#define OVAL_COLS 20
#define OVAL_RINGS 11
#define TRUNK_COLS 28
#define TRUNK_RINGS_PER_SLICE 4
#define HAKAMA_PLEATS 18
#define HAKAMA_NET_COLS (HAKAMA_PLEATS * 6)
#define HAKAMA_NET_ROWS 20
#define SLEEVE_NET_ALONG 12
#define SLEEVE_NET_ROUND 20
#define TAIL_COLS 10
#define STRAND_RINGS 22

/* a letter on her: about half the size of one on the ground */
static const Vec2 LETTER_M = { 0.0215f, 0.0350f };
static const Vec2 FINE_LETTER_M = { 0.0150f, 0.0240f }; /* face, hands, collar */

#define PLEAT_DEEP_M 0.026f      /* at the hem */
#define PLEAT_AT_WAIST 0.25f     /* of that */
#define PLEAT_TURNS_AT 0.72f     /* a knife pleat: a long slope and a short one */
#define SLEEVE_HALF_THICK_M 0.022f /* the bag of a sleeve, in its middle */
#define SLEEVE_ARM_M 0.045f      /* it goes round the arm this wide */
#define RIBBON_HALF_WIDE_M 0.019f
#define SASH_HALF_WIDE_M 0.030f
#define STRAP_HALF_THICK_M 0.004f

typedef struct { /* what every part needs */
    SolidMesh *mesh;
    const BodyPose *pose;
    Vec3 origin;
    float alpha;
    uint32_t next_seed;
} Tailor;

/* Her legs under the hakama: seen only when it flies up. Slimmer than the cloth takes them for, or
 * they would come through it. */
#define LEGS_SLIMMER 0.82f

/* Her hair over the brow and beside her cheeks; not in hero_body.h, whose shapes are what cloth
 * lies against. Places turn with the head: forward, left, up from the middle of the skull. */
static const struct {
    Vec3 from, to;
    float from_m, to_m;
} LOCKS[] = {
    { { 0.052f, 0.000f, 0.092f }, { 0.088f, 0.030f, 0.040f }, 0.026f, 0.010f },
    { { 0.052f, 0.004f, 0.092f }, { 0.090f, -0.022f, 0.046f }, 0.026f, 0.010f },
    { { 0.040f, 0.036f, 0.085f }, { 0.070f, 0.052f, 0.020f }, 0.024f, 0.011f },
    { { 0.040f, -0.036f, 0.085f }, { 0.070f, -0.052f, 0.020f }, 0.024f, 0.011f },
    { { 0.040f, 0.062f, 0.035f }, { 0.046f, 0.062f, -0.105f }, 0.016f, 0.005f },
    { { 0.040f, -0.062f, 0.035f }, { 0.046f, -0.062f, -0.105f }, 0.016f, 0.005f },
};
#define LOCK_COUNT ((int32_t)(sizeof LOCKS / sizeof LOCKS[0]))

static void add_trunk(Tailor *t, const BodyStack *stack);
static void add_ovals(Tailor *t);
static void add_rods(Tailor *t);
static float slimmer(BodyStuff stuff);
static void add_locks(Tailor *t);
static void add_outfit(Tailor *t, const HeroCloth *outfit);
static void add_hakama(Tailor *t, const HeroCloth *outfit);
static void add_sleeve(Tailor *t, const HeroCloth *outfit, int32_t side);
static void add_tail(Tailor *t, const HeroCloth *outfit);
static void add_strap(Tailor *t, const HeroCloth *outfit, OutfitPart part, float half_wide_m);
static void add_sword(Tailor *t, const HeroSword *sword);
static void add_rod(Tailor *t, Vec3 a, Vec3 b, float radius_a_m, float radius_b_m, uint8_t stuff);
static void add_oval(Tailor *t, Vec3 middle, Vec3 half, const BodyAxes *axes, uint8_t stuff);
static void add_net(Tailor *t, MeshNet *net);
static Vec2 letter_size(uint8_t stuff);
static Vec3 any_side(Vec3 along, const BodyAxes *axes);
static Vec3 cloth_at(const Tailor *t, const HeroCloth *outfit, OutfitPart part, float col,
                     float row);
static Vec3 smooth_through(const Vec3 p[4], float t);
static float pleat(float turn);

void hero_mesh_add(SolidMesh *mesh, const HeroFigure *her, Vec3 origin, float alpha) {
    const BodyPose pose = body_pose_at(&her->gait->body, alpha);
    Tailor tailor = { mesh, &pose, origin, alpha, 1 };
    for (int32_t i = 0; i < BODY_STACK_COUNT; i++) {
        add_trunk(&tailor, &BODY_STACKS[i]);
    }
    add_ovals(&tailor);
    add_rods(&tailor);
    add_locks(&tailor);
    add_outfit(&tailor, her->outfit);
    add_sword(&tailor, her->sword);
}

/* a smooth pipe through the slices, closed at both ends */
static void add_trunk(Tailor *t, const BodyStack *stack) {
    const BodyAxes *axes = &t->pose->axes[stack->turn];
    const Vec3 foot = t->pose->joint[stack->joint];
    MeshRing rings[MESH_RINGS_MAX];
    int32_t count = 0;
    const int32_t steps = (stack->count - 1) * TRUNK_RINGS_PER_SLICE;
    for (int32_t i = -1; i <= steps + 1; i++) {
        const bool is_end = i < 0 || i > steps; /* drawn together to a point */
        const float at = clampf((float)i / TRUNK_RINGS_PER_SLICE, 0, (float)(stack->count - 1));
        const int32_t slice = at >= (float)(stack->count - 1) ? stack->count - 2 : (int32_t)at;
        Vec3 size[4], place[4]; /* the slices round it */
        for (int32_t k = 0; k < 4; k++) {
            int32_t nth = slice - 1 + k;
            nth = nth < 0 ? 0 : nth >= stack->count ? stack->count - 1 : nth;
            const BodySlice *s = &stack->slices[nth];
            size[k] = (Vec3){ s->half_left_m, s->half_fwd_m, 0 };
            place[k] = (Vec3){ s->fwd_m, 0, s->up_m };
        }
        const Vec3 half = smooth_through(size, at - (float)slice);
        const Vec3 middle = smooth_through(place, at - (float)slice);
        const float open = is_end ? 0.01f : 1;
        rings[count++] = (MeshRing){ vec3_add(foot, body_axes_vector(axes, middle)),
                                     vec3_scale(axes->left, -half.x * open),
                                     vec3_scale(axes->fwd, half.y * open) };
    }
    for (int32_t i = 0; i < count / 2; i++) { /* from the top down */
        const MeshRing ring = rings[i];
        rings[i] = rings[count - 1 - i];
        rings[count - 1 - i] = ring;
    }
    Vec3 points[MESH_RINGS_MAX * TRUNK_COLS];
    mesh_net_round(rings, count, TRUNK_COLS, points);
    const float tall_m = stack->slices[stack->count - 1].up_m - stack->slices[0].up_m;
    MeshNet net = { points, TRUNK_COLS, count, true, (uint8_t)stack->stuff,
                    { TAU_F * 0.105f, tall_m }, 0 };
    add_net(t, &net);
}

static void add_ovals(Tailor *t) {
    for (int32_t i = 0; i < BODY_OVAL_COUNT; i++) {
        const BodyOval *part = &BODY_OVALS[i];
        const bool is_face = part->stuff == STUFF_SKIN;
        for (int32_t side = 0; side < body_sides(part->twice); side++) {
            add_oval(t, body_point(t->pose, &part->middle, side),
                     vec3_scale(part->half, slimmer(part->stuff)),
                     &t->pose->axes[part->middle.turn],
                     (uint8_t)(is_face ? STUFF_FACE : part->stuff));
        }
    }
}

static void add_rods(Tailor *t) {
    for (int32_t i = 0; i < BODY_ROD_COUNT; i++) {
        const BodyRod *part = &BODY_RODS[i];
        if (part->stuff == STUFF_TAIL) {
            continue; /* the cloth has it */
        }
        for (int32_t side = 0; side < body_sides(part->twice); side++) {
            add_rod(t, body_point(t->pose, &part->a, side), body_point(t->pose, &part->b, side),
                    part->radius_a_m * slimmer(part->stuff),
                    part->radius_b_m * slimmer(part->stuff), (uint8_t)part->stuff);
        }
    }
}

static float slimmer(BodyStuff stuff) {
    return stuff == STUFF_LEGGINGS ? LEGS_SLIMMER : 1;
}

static void add_locks(Tailor *t) {
    const BodyAxes *head = &t->pose->axes[TURNS_WITH_HEAD];
    const Vec3 skull = t->pose->joint[JOINT_HEAD];
    for (int32_t i = 0; i < LOCK_COUNT; i++) {
        add_rod(t, vec3_add(skull, body_axes_vector(head, LOCKS[i].from)),
                vec3_add(skull, body_axes_vector(head, LOCKS[i].to)), LOCKS[i].from_m,
                LOCKS[i].to_m, STUFF_HAIR);
    }
}

static void add_outfit(Tailor *t, const HeroCloth *outfit) {
    add_hakama(t, outfit);
    add_tail(t, outfit);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        add_sleeve(t, outfit, side);
        add_strap(t, outfit, (OutfitPart)(OUTFIT_RIBBON_LEFT + side), RIBBON_HALF_WIDE_M);
        add_strap(t, outfit, (OutfitPart)(OUTFIT_SASH_LEFT + side), SASH_HALF_WIDE_M);
    }
}

/* The twelve columns of the cloth with knife pleats laid into it, deeper towards the hem. */
static void add_hakama(Tailor *t, const HeroCloth *outfit) {
    const ClothPiece *piece = &outfit->cloth.pieces[OUTFIT_HAKAMA];
    Vec3 points[HAKAMA_NET_COLS * HAKAMA_NET_ROWS];
    for (int32_t row = 0; row < HAKAMA_NET_ROWS; row++) {
        const float v = (float)row / (HAKAMA_NET_ROWS - 1);
        const float y = v * (float)(piece->rows - 1);
        const float deep_m = PLEAT_DEEP_M * lerpf(PLEAT_AT_WAIST, 1, v);
        for (int32_t col = 0; col < HAKAMA_NET_COLS; col++) {
            const float u = (float)col / HAKAMA_NET_COLS;
            const float x = u * (float)piece->cols;
            const Vec3 at = cloth_at(t, outfit, OUTFIT_HAKAMA, x, y);
            const Vec3 across = vec3_sub(cloth_at(t, outfit, OUTFIT_HAKAMA, x + 0.5f, y),
                                         cloth_at(t, outfit, OUTFIT_HAKAMA, x - 0.5f, y));
            const Vec3 down = vec3_sub(cloth_at(t, outfit, OUTFIT_HAKAMA, x, y + 0.5f),
                                       cloth_at(t, outfit, OUTFIT_HAKAMA, x, y - 0.5f));
            const Vec3 out = vec3_norm(vec3_cross(down, across));
            points[col + row * HAKAMA_NET_COLS] =
                vec3_add(at, vec3_scale(out, deep_m * pleat(u * HAKAMA_PLEATS)));
        }
    }
    MeshNet net = { points, HAKAMA_NET_COLS, HAKAMA_NET_ROWS, true, STUFF_HAKAMA,
                    { 1.45f, 0.86f }, 0 };
    add_net(t, &net);
}

/* A bag that hangs from the arm: down its front, round the lower edge and up its back, open to the
 * hand. The upper edge goes round the arm. */
static void add_sleeve(Tailor *t, const HeroCloth *outfit, int32_t side) {
    const OutfitPart part = (OutfitPart)(OUTFIT_SLEEVE_LEFT + side);
    const ClothPiece *piece = &outfit->cloth.pieces[part];
    Vec3 points[SLEEVE_NET_ALONG * SLEEVE_NET_ROUND];
    for (int32_t along = 0; along < SLEEVE_NET_ALONG; along++) {
        const float x = (float)along / (SLEEVE_NET_ALONG - 1) * (float)(piece->cols - 1);
        for (int32_t round = 0; round < SLEEVE_NET_ROUND; round++) {
            const float turn = TAU_F * (float)round / SLEEVE_NET_ROUND;
            const float v = 0.5f - 0.5f * cosf(turn);
            const float y = v * (float)(piece->rows - 1);
            const Vec3 across = vec3_sub(cloth_at(t, outfit, part, x + 0.5f, y),
                                         cloth_at(t, outfit, part, x - 0.5f, y));
            const Vec3 down = vec3_sub(cloth_at(t, outfit, part, x, y + 0.5f),
                                       cloth_at(t, outfit, part, x, y - 0.5f));
            const Vec3 out = vec3_norm(vec3_cross(down, across));
            const float thick_m = lerpf(SLEEVE_ARM_M, SLEEVE_HALF_THICK_M, fminf(v * 3, 1));
            const Vec3 over_arm = { 0, 0, SLEEVE_ARM_M * (1 - fminf(v * 3, 1)) };
            points[round + along * SLEEVE_NET_ROUND] =
                vec3_add(vec3_add(cloth_at(t, outfit, part, x, y), over_arm),
                         vec3_scale(out, -thick_m * sinf(turn)));
        }
    }
    /* `down` this net is along the arm, so its rows of letters go round the sleeve */
    MeshNet net = { points, SLEEVE_NET_ROUND, SLEEVE_NET_ALONG, true, STUFF_SLEEVE,
                    { 0.80f, 0.44f }, 0 };
    add_net(t, &net);
}

static void add_tail(Tailor *t, const HeroCloth *outfit) {
    const ClothPiece *piece = &outfit->cloth.pieces[OUTFIT_TAIL];
    MeshRing rings[STRAND_RINGS];
    Vec3 points[STRAND_RINGS * TAIL_COLS];
    for (int32_t i = 0; i < STRAND_RINGS; i++) {
        const float down = (float)i / (STRAND_RINGS - 1), y = down * (float)(piece->rows - 1);
        const Vec3 along = vec3_norm(vec3_sub(cloth_at(t, outfit, OUTFIT_TAIL, 0, y + 0.5f),
                                              cloth_at(t, outfit, OUTFIT_TAIL, 0, y - 0.5f)));
        const float radius_m = fmaxf(hero_strand_radius_m(HERO_TAIL_RADIUS_M, down), 0.003f);
        const Vec3 side = any_side(along, &t->pose->axes[TURNS_WITH_HEAD]);
        rings[i] = (MeshRing){ cloth_at(t, outfit, OUTFIT_TAIL, 0, y), vec3_scale(side, radius_m),
                               vec3_scale(vec3_cross(side, along), radius_m) };
    }
    mesh_net_round(rings, STRAND_RINGS, TAIL_COLS, points);
    MeshNet net = { points, TAIL_COLS, STRAND_RINGS, true, STUFF_TAIL, { 0.24f, 0.45f }, 0 };
    add_net(t, &net);
}

/* a flat ribbon; it lies square to the way her back or head faces */
static void add_strap(Tailor *t, const HeroCloth *outfit, OutfitPart part, float half_wide_m) {
    const ClothPiece *piece = &outfit->cloth.pieces[part];
    const bool is_ribbon = part == OUTFIT_RIBBON_LEFT || part == OUTFIT_RIBBON_RIGHT;
    const BodyAxes *axes = &t->pose->axes[is_ribbon ? TURNS_WITH_HEAD : TURNS_WITH_PELVIS];
    MeshRing rings[STRAND_RINGS];
    Vec3 points[STRAND_RINGS * TAIL_COLS];
    for (int32_t i = 0; i < STRAND_RINGS; i++) {
        const float y = (float)i / (STRAND_RINGS - 1) * (float)(piece->rows - 1);
        const Vec3 along = vec3_norm(
            vec3_sub(cloth_at(t, outfit, part, 0, y + 0.5f), cloth_at(t, outfit, part, 0, y - 0.5f)));
        const Vec3 side = any_side(along, axes);
        const float wide_m = half_wide_m * lerpf(0.65f, 1, (float)i / (STRAND_RINGS - 1));
        rings[i] = (MeshRing){ cloth_at(t, outfit, part, 0, y), vec3_scale(side, wide_m),
                               vec3_scale(vec3_cross(side, along), STRAP_HALF_THICK_M) };
    }
    mesh_net_round(rings, STRAND_RINGS, TAIL_COLS, points);
    MeshNet net = { points, TAIL_COLS, STRAND_RINGS, true, STUFF_SASH,
                    { 4 * half_wide_m, is_ribbon ? 0.30f : 0.45f }, 0 };
    add_net(t, &net);
}

static void add_sword(Tailor *t, const HeroSword *sword) {
    SwordRod rods[SWORD_RODS];
    const int32_t count = hero_sword_rods(sword, t->alpha, rods);
    for (int32_t i = 0; i < count; i++) {
        add_rod(t, rods[i].a, rods[i].b, rods[i].radius_m, rods[i].radius_m,
                (uint8_t)rods[i].stuff);
    }
}

/* with round ends */
static void add_rod(Tailor *t, Vec3 a, Vec3 b, float radius_a_m, float radius_b_m,
                    uint8_t stuff) {
    const Vec3 way = vec3_sub(b, a), along = vec3_norm(way);
    const Vec3 side = any_side(along, &t->pose->axes[TURNS_WITH_CHEST]);
    const Vec3 other = vec3_cross(side, along);
    MeshRing rings[2 * (ROD_CAP_RINGS + 1)];
    Vec3 points[2 * (ROD_CAP_RINGS + 1) * ROD_COLS];
    int32_t count = 0;
    for (int32_t end = 0; end < 2; end++) {
        const float radius_m = end ? radius_b_m : radius_a_m;
        for (int32_t i = 0; i <= ROD_CAP_RINGS; i++) {
            const float rise = PI_F / 2 * (float)(end ? i : ROD_CAP_RINGS - i) / ROD_CAP_RINGS;
            const float out_m = radius_m * sinf(rise) * (end ? 1.0f : -1.0f);
            const float wide_m = fmaxf(radius_m * cosf(rise), 1e-4f);
            rings[count++] =
                (MeshRing){ vec3_add(end ? b : a, vec3_scale(along, out_m)),
                            vec3_scale(side, wide_m), vec3_scale(other, wide_m) };
        }
    }
    mesh_net_round(rings, count, ROD_COLS, points);
    MeshNet net = { points, ROD_COLS, count, true, stuff,
                    { TAU_F * fmaxf(radius_a_m, radius_b_m),
                      vec3_len(way) + radius_a_m + radius_b_m },
                    0 };
    add_net(t, &net);
}

static void add_oval(Tailor *t, Vec3 middle, Vec3 half, const BodyAxes *axes, uint8_t stuff) {
    MeshRing rings[OVAL_RINGS];
    Vec3 points[OVAL_RINGS * OVAL_COLS];
    for (int32_t i = 0; i < OVAL_RINGS; i++) {
        const float turn = PI_F * (float)i / (OVAL_RINGS - 1);
        const float wide = fmaxf(sinf(turn), 1e-3f);
        rings[i] = (MeshRing){ vec3_add(middle, vec3_scale(axes->up, half.z * cosf(turn))),
                               vec3_scale(axes->left, -half.y * wide),
                               vec3_scale(axes->fwd, half.x * wide) };
    }
    mesh_net_round(rings, OVAL_RINGS, OVAL_COLS, points);
    MeshNet net = { points, OVAL_COLS, OVAL_RINGS, true, stuff,
                    { PI_F * (half.x + half.y), PI_F * half.z }, 0 };
    add_net(t, &net);
}

static void add_net(Tailor *t, MeshNet *net) {
    Vec3 *points = (Vec3 *)net->points;
    for (int32_t i = 0; i < net->cols * net->rows; i++) {
        points[i] = vec3_sub(points[i], t->origin);
    }
    net->seed = t->next_seed++;
    mesh_add_net(t->mesh, net);
    if (net->stuff != STUFF_LEGGINGS) { /* the hakama hides them */
        mesh_add_letters(t->mesh, net, letter_size(net->stuff));
    }
}

static Vec2 letter_size(uint8_t stuff) {
    const bool is_fine = stuff == STUFF_SKIN || stuff == STUFF_FACE || stuff == STUFF_COLLAR ||
                         stuff == STUFF_BLADE || stuff == STUFF_GUARD || stuff == STUFF_HILT;
    return is_fine ? FINE_LETTER_M : LETTER_M;
}

/* a unit vector square to `along`, near `left` of these axes, or near their front */
static Vec3 any_side(Vec3 along, const BodyAxes *axes) {
    const Vec3 near = fabsf(vec3_dot(along, axes->left)) < 0.9f ? axes->left : axes->fwd;
    return vec3_norm(vec3_sub(near, vec3_scale(along, vec3_dot(near, along))));
}

/* the cloth as a smooth surface through its nodes; col and row in nodes, past an open edge the
 * edge itself */
static Vec3 cloth_at(const Tailor *t, const HeroCloth *outfit, OutfitPart part, float col,
                     float row) {
    const ClothPiece *piece = &outfit->cloth.pieces[part];
    const int32_t col0 = floor_to_i32(col), row0 = floor_to_i32(row);
    Vec3 down[4];
    for (int32_t r = 0; r < 4; r++) {
        int32_t y = row0 - 1 + r;
        y = y < 0 ? 0 : y >= piece->rows ? piece->rows - 1 : y;
        Vec3 across[4];
        for (int32_t c = 0; c < 4; c++) {
            int32_t x = col0 - 1 + c;
            if (piece->closed) {
                x = (x + 2 * piece->cols) % piece->cols;
            } else {
                x = x < 0 ? 0 : x >= piece->cols ? piece->cols - 1 : x;
            }
            across[c] = hero_cloth_at(outfit, piece->first + x + y * piece->cols, t->alpha);
        }
        down[r] = smooth_through(across, col - (float)col0);
    }
    return smooth_through(down, row - (float)row0);
}

/* Catmull and Rom's curve from p[1] to p[2] */
static Vec3 smooth_through(const Vec3 p[4], float t) {
    const float t2 = t * t, t3 = t2 * t;
    const float w[4] = { 0.5f * (-t3 + 2 * t2 - t), 0.5f * (3 * t3 - 5 * t2 + 2),
                         0.5f * (-3 * t3 + 4 * t2 + t), 0.5f * (t3 - t2) };
    Vec3 sum = { 0, 0, 0 };
    for (int32_t i = 0; i < 4; i++) {
        sum = vec3_add(sum, vec3_scale(p[i], w[i]));
    }
    return sum;
}

/* -1..1: up a long slope, back down a short one */
static float pleat(float turn) {
    const float at = turn - floorf(turn);
    const float up = at < PLEAT_TURNS_AT ? at / PLEAT_TURNS_AT
                                         : (1 - at) / (1 - PLEAT_TURNS_AT);
    return 2 * up - 1;
}
