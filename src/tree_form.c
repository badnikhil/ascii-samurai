#include "tree_form.h"

#include <math.h>

#include "hash.h"

#define GOLDEN_RAD 2.39996f /* from one bough to the next: none stands over the one below */
#define BUTT 1.35f          /* the trunk at the ground against the height of a breast */
#define TOP_THICK 0.16f
#define BOUGHS_UP_TO 0.65f /* of the crown of a pine */
#define OFF_GROUND_M 0.55f /* no needle or leaf hangs lower */
#define BOUGH_THICK_M 0.010f
#define BOUGH_SHARE 0.60f /* of the thickness of the trunk where it leaves it */
#define KNEE_SWINGS 0.35f
#define TUFT_CLOUDS 4

const CloudShape TREE_CLOUD_SHAPE[TREE_KINDS] = {
    [TREE_PINE] = { 0.78f, 0.44f },    [TREE_CEDAR] = { 0.72f, 0.58f },
    [TREE_MAPLE] = { 0.80f, 0.40f },   [TREE_CHERRY] = { 0.82f, 0.60f },
    [TREE_WEEPING] = { 0.80f, 1.90f },
};

typedef struct {
    const Tree *tree;
    TreeForm *out;
    Vec2 lean, sweep; /* of the trunk: how far its top is aside, and how far its middle */
    float turns;      /* of the sweep on the way up, in half circles */
} Growth;

#define FORKS_FROM 0.62f  /* the lowest limb leaves the trunk of a cherry, by where its crown begins, */
#define FORKS_UP_TO 0.86f /* and the highest */
#define LIMB_JOINTS 9
#define BARE_JOINTS 4     /* of a limb: before them no flowers and no branches */
#define CROOKED 0.18f     /* a joint lies so far aside, by the length of the limb */
#define HANGING_LIGHT 0.9f
#define HANGS_FROM_KNEE 64 /* salt: strings from the middle of a branch */
#define LIMB_HEAVY_M 0.9f /* TreeCloud.heavy_m */
#define BUSH_M 4.0f       /* a lower one is a bush: fewer limbs, no twigs, broader flowers */
typedef struct {          /* a bough of a cherry with all that grows on it: it swings as one */
    Vec3 joints[LIMB_JOINTS];
    float turn_rad, light;
    float thick_m[LIMB_JOINTS]; /* radii */
    uint32_t seed;
    int32_t cloud; /* the one at its end */
} Limb;

static void grow_pine(Growth *g);
static void grow_cedar(Growth *g);
static void grow_broadleaf(Growth *g);
static void grow_cherry(Growth *g);
static void grow_limb(Growth *g, int32_t nth, int32_t limbs);
static void add_flowers(Growth *g, const Limb *limb, Vec3 at, float half_m);
static void swings_with(Growth *g, const Limb *limb, int32_t first);
static void add_twig(Growth *g, const Limb *limb, Vec3 from, Vec3 to, float from_m, float to_m);
static void add_hanging(Growth *g, const Limb *limb, Vec3 at, int32_t nth);
static void grow_trunk(Growth *g, int32_t pieces, float up_to);
static Vec3 trunk_at(const Growth *g, float share);
static float trunk_thick_m(const Growth *g, float share);
static void add_cloud(Growth *g, Vec3 middle, float half_m, float light);
static void stands_on_rim(Growth *g, bool on_rim);
static void add_tuft(Growth *g, Vec3 middle, float half_m, float light);
static void add_bough(Growth *g, float from_share, Vec3 to, int32_t cloud);
static void add_wood(TreeForm *out, const TreeWood *piece);
static float chance(const Growth *g, int32_t which, uint32_t salt);
static Vec2 way(float turn);

void tree_form(const Tree *tree, TreeForm *out) {
    out->cloud_count = out->wood_count = out->left_out = 0;
    Growth g = { .tree = tree, .out = out };
    switch ((TreeKind)tree->kind) {
    case TREE_PINE: grow_pine(&g); break;
    case TREE_CEDAR: grow_cedar(&g); break;
    case TREE_MAPLE: grow_broadleaf(&g); break;
    case TREE_CHERRY:
    case TREE_WEEPING:
    case TREE_KINDS: grow_cherry(&g); break;
    }
}

/* It leans and turns back, and holds its needles in storeys with air between them: broad in the
 * middle, a flat cap on top. */
static void grow_pine(Growth *g) {
    const Tree *t = g->tree;
    const float h = t->height_m, side = 2 * PI_F * chance(g, 0, 1);
    g->lean = vec2_scale(way(side), h * lerpf(0.03f, 0.15f, chance(g, 1, 1)));
    g->sweep = vec2_scale(way(side + PI_F * lerpf(0.6f, 1.4f, chance(g, 2, 1))),
                          h * lerpf(0.025f, 0.060f, chance(g, 3, 1)));
    g->turns = lerpf(1.2f, 2.2f, chance(g, 4, 1));
    grow_trunk(g, 9, 0.97f);
    const float crown_high = h - t->crown_base_m;
    const int32_t storeys = 3 + (int32_t)(crown_high / 1.35f);
    int32_t bough = 0;
    for (int32_t i = 0; i < storeys; i++) {
        const float up = ((float)i + 0.35f * chance(g, i, 2)) / ((float)storeys - 0.5f);
        const float share = lerpf(t->crown_base_m, h, fminf(up, 1)) / h;
        const float reach_m = t->crown_m * lerpf(0.75f, 1, sinf(PI_F * fminf(up * 1.35f, 1))) *
                              (up > 0.8f ? 0.55f : 1);
        const int32_t boughs = i == storeys - 1 ? 1 : 3 + (chance(g, i, 3) > 0.60f);
        for (int32_t k = 0; k < boughs; k++, bough++) {
            const bool is_cap = i == storeys - 1;
            const float turn = side + GOLDEN_RAD * (float)bough + 0.7f * chance(g, bough, 4);
            const float out_m = is_cap ? 0 : reach_m * lerpf(0.55f, 0.90f, chance(g, bough, 5));
            const float half_m =
                reach_m * lerpf(0.30f, 0.46f, chance(g, bough, 6)) * (is_cap ? 1.6f : 1);
            const Vec2 aside = vec2_scale(way(turn), out_m);
            const Vec3 middle =
                vec3_add(trunk_at(g, share),
                         (Vec3){ aside.x, aside.y, 0.35f * (chance(g, bough, 7) - 0.3f) });
            const int32_t cloud = g->out->cloud_count;
            add_tuft(g, middle, half_m, lerpf(0.35f, 1, up));
            if (!is_cap && up < BOUGHS_UP_TO) {
                /* It comes in from below. Higher up there is none: seen from above, bare boughs
                 * lie over the needles like a mast. */
                const float under_m = 1.1f * TREE_CLOUD_SHAPE[TREE_PINE].high * half_m;
                add_bough(g, share - 0.07f, vec3_sub(middle, (Vec3){ 0, 0, under_m }), cloud);
            }
        }
    }
}

/* A narrow cone round a trunk like a mast. Each bough hangs and ends in a point: from above it is a
 * star of stars. */
static void grow_cedar(Growth *g) {
    const Tree *t = g->tree;
    const float h = t->height_m;
    g->lean = vec2_add(vec2_scale(way(2 * PI_F * chance(g, 0, 1)), 0.012f * h), t->leans_m);
    grow_trunk(g, 8, 0.95f);
    const float crown_high = h - t->crown_base_m;
    const int32_t storeys = (int32_t)(crown_high / 1.05f);
    int32_t bough = 0;
    for (int32_t i = 0; i < storeys; i++) {
        const float up = ((float)i + 0.3f * chance(g, i, 2)) / (float)storeys;
        const float cone = powf(1 - up, 0.75f) * lerpf(0.85f, 1.1f, chance(g, i, 3)) + 0.10f;
        const float reach_m = t->crown_m * fminf(cone, 1.05f);
        const int32_t round = 3 + (reach_m > 0.55f * t->crown_m) + (reach_m > 0.85f * t->crown_m);
        const float share = lerpf(t->crown_base_m, h, up) / h, turn = 2 * PI_F * chance(g, i, 4);
        for (int32_t k = 0; k < round; k++, bough++) {
            const Vec2 out =
                way(turn + 2 * PI_F * ((float)k + 0.4f * chance(g, bough, 5)) / (float)round);
            const float long_m = reach_m * lerpf(0.90f, 1.25f, chance(g, bough, 6));
            const float droop_m = 0.45f * reach_m + 0.25f * chance(g, bough, 7);
            for (int32_t part = 0; part < 2; part++) { /* by the trunk, and the point */
                const float along = part == 0 ? 0.36f : 0.74f;
                add_cloud(g,
                          vec3_add(trunk_at(g, share),
                                   (Vec3){ out.x * along * long_m, out.y * along * long_m,
                                           -droop_m * along }),
                          fmaxf((part == 0 ? 0.36f : 0.25f) * long_m, 0.20f),
                          lerpf(0.40f, 1, up) * (part == 0 ? 0.75f : 1));
                stands_on_rim(g, part == 1);
            }
        }
    }
    add_cloud(g, trunk_at(g, 0.985f), 0.26f, 1);
}

/* It forks low into limbs, and each limb carries leaves of its own, a level layer: between them one
 * looks into the tree. */
static void grow_broadleaf(Growth *g) {
    enum { ON_A_LIMB = 3 };
    const Tree *t = g->tree;
    const float h = t->height_m, side = 2 * PI_F * chance(g, 0, 1);
    g->lean = vec2_scale(way(side), h * lerpf(0.02f, 0.09f, chance(g, 1, 1)));
    g->sweep = vec2_scale(way(side + 2.2f), 0.03f * h);
    g->turns = 1.3f;
    const float fork = t->crown_base_m / h;
    grow_trunk(g, 6, fork + 0.30f);
    const int32_t limbs = 7 + (chance(g, 2, 1) > 0.5f);
    for (int32_t i = 0; i < limbs; i++) {
        const float up = ((float)i + 0.5f * chance(g, i, 5)) / (float)limbs; /* the lowest first */
        const float turn = side + GOLDEN_RAD * (float)i + 0.6f * chance(g, i, 6);
        const float reach_m =
            t->crown_m * sqrtf(1 - 0.92f * up * up) * lerpf(0.75f, 1.05f, chance(g, i, 7));
        const float from = fork * lerpf(0.85f, 1.10f, chance(g, i, 8)) + 0.18f * up;
        const Vec3 root = trunk_at(g, from);
        const float end_m = lerpf(t->crown_base_m + 0.25f * (h - t->crown_base_m), h, up);
        const Vec3 end = { root.x + cosf(turn) * reach_m, root.y + sinf(turn) * reach_m, end_m };
        const Vec3 inner = vec3_lerp(root, end, 0.62f);
        add_bough(g, from, (Vec3){ inner.x, inner.y, lerpf(root.z, end.z, 0.8f) },
                  g->out->cloud_count + TUFT_CLOUDS); /* the second of the limb */
        for (int32_t k = 0; k < ON_A_LIMB; k++) {
            const int32_t own = i * ON_A_LIMB + k;
            const float along = 0.42f + 0.26f * (float)k;
            const float aside_m = (k % 2 ? 1.0f : -1.0f) * 0.20f * t->crown_m * chance(g, own, 9);
            const float half_m = 0.9f * t->crown_m * lerpf(0.20f, 0.30f, chance(g, own, 10));
            const float level_m = lerpf(root.z, end.z, 0.9f);
            add_tuft(g,
                     (Vec3){ root.x + cosf(turn) * reach_m * along - sinf(turn) * aside_m,
                             root.y + sinf(turn) * reach_m * along + cosf(turn) * aside_m,
                             level_m },
                     half_m, lerpf(0.35f, 1, up) * lerpf(0.7f, 1, along));
        }
    }
}

/* An old cherry: a short thick trunk that parts low into heavy crooked limbs. The lower ones run out
 * wide and nearly level. By the trunk the wood is bare; farther out the flowers sit on its upper
 * side, so from below one sees dark wood before them. A weeping one lets its twigs hang. */
static void grow_cherry(Growth *g) {
    const Tree *t = g->tree;
    const int32_t limbs = t->height_m < BUSH_M ? 4 : 6;
    const float h = t->height_m, side = 2 * PI_F * chance(g, 0, 1);
    g->lean = vec2_add(vec2_scale(way(side), h * lerpf(0.03f, 0.10f, chance(g, 1, 1))), t->leans_m);
    g->sweep = vec2_scale(way(side + 2.2f), 0.06f * h);
    g->turns = 2.4f;
    grow_trunk(g, 6, FORKS_UP_TO * t->crown_base_m / h);
    for (int32_t i = 0; i < limbs; i++) {
        grow_limb(g, i, limbs);
    }
}

/* the lowest reach out farthest, the last goes up */
static void grow_limb(Growth *g, int32_t nth, int32_t limbs) {
    const Tree *t = g->tree;
    const bool weeps = t->kind == TREE_WEEPING, is_bush = t->height_m < BUSH_M;
    const float flowers_m = t->crown_m * (is_bush ? 1.8f : 1);
    const float h = t->height_m, up = (float)nth / (float)(limbs - 1);
    const float from = t->crown_base_m / h * lerpf(FORKS_FROM, FORKS_UP_TO, up);
    const Vec3 root = trunk_at(g, from);
    const float reach_m = t->crown_m * (1 - 0.75f * up * up) * lerpf(0.85f, 1, chance(g, nth, 5));
    const float level = weeps ? 0.45f : 0.12f; /* a weeping one lifts its limbs, to hang from */
    const float top_m =
        lerpf(t->crown_base_m + level * (h - t->crown_base_m), 0.92f * h, powf(up, 1.3f));
    Limb limb = { .turn_rad = GOLDEN_RAD * (float)nth + 0.5f * chance(g, nth, 6) + chance(g, 0, 7),
                  .light = lerpf(0.45f, 1, up),
                  .seed = hash2_u32(nth, 33, t->seed) };
    const Vec2 out = way(limb.turn_rad), across = { -out.y, out.x };
    for (int32_t i = 0; i < LIMB_JOINTS; i++) {
        const int32_t own = 8 * nth + i;
        const float along = (float)i / (LIMB_JOINTS - 1), left = 1 - along;
        const float rises = 1 - left * left; /* from the fork, then level */
        const float crooked = fminf(2 * along, 1) * CROOKED * reach_m;
        const Vec2 at = vec2_add(vec2_scale(out, along * reach_m),
                                 vec2_scale(across, crooked * (chance(g, own, 8) - 0.5f)));
        /* it goes where the tree leans */
        const Vec2 leans = vec2_scale(t->leans_m, along * (1 - from));
        limb.joints[i] = (Vec3){ root.x + at.x + leans.x, root.y + at.y + leans.y,
                                 lerpf(root.z, top_m, rises) +
                                     0.6f * crooked * (chance(g, own, 19) - 0.5f) };
        const float knot = lerpf(0.85f, 1.2f, chance(g, own, 20));
        limb.thick_m[i] = t->trunk_m * lerpf(0.60f, 0.09f, powf(along, 0.7f)) * knot;
    }
    limb.cloud = g->out->cloud_count;
    add_flowers(g, &limb, limb.joints[LIMB_JOINTS - 1], 0.17f * flowers_m);
    for (int32_t i = 0; i + 1 < LIMB_JOINTS; i++) {
        add_twig(g, &limb, limb.joints[i], limb.joints[i + 1], limb.thick_m[i],
                 limb.thick_m[i + 1]);
        if (i >= BARE_JOINTS) {
            const float half_m = lerpf(0.12f, 0.16f, chance(g, 8 * nth + i, 9)) * flowers_m;
            Vec3 on = vec3_lerp(limb.joints[i], limb.joints[i + 1], 0.3f);
            on.z += 0.6f * TREE_CLOUD_SHAPE[t->kind].high * half_m;
            add_flowers(g, &limb, on, half_m);
        }
    }
    for (int32_t i = 0; i < 6 && !is_bush; i++) { /* branches, to the left and to the right */
        const int32_t joint = BARE_JOINTS + 2 * i / 3, own = 8 * nth + i;
        const Vec3 at = limb.joints[joint];
        const float turn = limb.turn_rad + (i % 2 ? 1 : -1) * lerpf(0.6f, 1.2f, chance(g, own, 10));
        const float long_m =
            0.45f * t->crown_m * lerpf(0.7f, 1.1f, chance(g, own, 11)) * (1 - 0.35f * up);
        const Vec2 goes = vec2_scale(way(turn), long_m);
        const Vec3 knee = { at.x + 0.5f * goes.x, at.y + 0.5f * goes.y, at.z + 0.20f * long_m };
        const Vec3 end = { at.x + goes.x, at.y + goes.y, at.z + 0.16f * long_m };
        const float thick_m = 0.6f * limb.thick_m[joint];
        add_twig(g, &limb, at, knee, thick_m, 0.6f * thick_m);
        add_twig(g, &limb, knee, end, 0.6f * thick_m, 0.3f * thick_m + 0.004f);
        add_cloud(g, vec3_add(knee, (Vec3){ 0, 0, 0.05f * t->crown_m }), 0.10f * t->crown_m,
                  limb.light);
        swings_with(g, &limb, g->out->cloud_count - 1);
        add_flowers(g, &limb, end, lerpf(0.13f, 0.18f, chance(g, own, 12)) * t->crown_m);
        if (weeps) {
            add_hanging(g, &limb, end, own);
            add_hanging(g, &limb, knee, own + HANGS_FROM_KNEE);
        }
    }
}

/* a string of flowers from a twig down towards the ground; the lower, the wider it swings */
static void add_hanging(Growth *g, const Limb *limb, Vec3 at, int32_t nth) {
    enum { PIECES = 5 };
    const float long_m = at.z - lerpf(0.7f, 1.8f, chance(g, nth, 13)), apart_m = long_m / PIECES;
    const float half_m = apart_m / (1.2f * TREE_CLOUD_SHAPE[TREE_WEEPING].high);
    for (int32_t i = 0; i < PIECES && long_m > 1.2f; i++) {
        const Vec3 to = { at.x + 0.12f * (chance(g, nth, 14) - 0.5f), at.y, at.z - apart_m };
        const int32_t cloud = g->out->cloud_count;
        add_cloud(g, to, half_m, HANGING_LIGHT); /* outside the crown */
        swings_with(g, limb, cloud);
        stands_on_rim(g, true);
        g->out->clouds[cloud].hangs_m = apart_m * (float)(i + 1);
        const TreeWood string = { at, to, 0.010f, 0.006f, hash2_u32(cloud, 34, g->tree->seed),
                                  cloud, (float)i / PIECES, 1 };
        add_wood(g->out, &string);
        at = to;
    }
}

/* a cloud on a limb, with smaller ones on its rim */
static void add_flowers(Growth *g, const Limb *limb, Vec3 at, float half_m) {
    enum { ON_RIM = 3 };
    const int32_t first = g->out->cloud_count;
    if (g->tree->kind == TREE_WEEPING) {
        half_m *= 0.55f; /* they are high for their breadth */
    }
    add_cloud(g, at, fmaxf(0.85f * half_m, 0.12f), limb->light);
    for (int32_t i = 0; i < ON_RIM; i++) {
        const float turn = TAU_F * ((float)i + 0.8f * chance(g, first + i, 15)) / ON_RIM;
        const Vec2 aside =
            vec2_scale(way(turn), half_m * lerpf(0.7f, 1.2f, chance(g, first + i, 18)));
        const float up_m = half_m * lerpf(-0.45f, 0.55f, chance(g, first + i, 16));
        add_cloud(g, vec3_add(at, (Vec3){ aside.x, aside.y, up_m }),
                  fmaxf(half_m * lerpf(0.35f, 0.80f, chance(g, first + i, 17)), 0.12f),
                  limb->light);
        stands_on_rim(g, true);
    }
    swings_with(g, limb, first);
}

/* all clouds from that one on */
static void swings_with(Growth *g, const Limb *limb, int32_t first) {
    for (int32_t i = first; i < g->out->cloud_count; i++) {
        g->out->clouds[i].bough = limb->seed;
        g->out->clouds[i].heavy_m = LIMB_HEAVY_M;
    }
}

/* wood of a limb: it swings with the limb, the more the farther out it is */
static void add_twig(Growth *g, const Limb *limb, Vec3 from, Vec3 to, float from_m, float to_m) {
    const Vec3 end = g->out->clouds[limb->cloud].out;
    const Vec3 trunk = trunk_at(g, limb->joints[0].z / g->tree->height_m);
    const float per_m = 1 / g->tree->crown_m, whole = tree_swing_at(end);
    const Vec3 near = { (from.x - trunk.x) * per_m, (from.y - trunk.y) * per_m, 0 };
    const Vec3 far = { (to.x - trunk.x) * per_m, (to.y - trunk.y) * per_m, 0 };
    add_wood(g->out,
             &(TreeWood){ from, to, from_m, to_m, hash2_u32(g->out->wood_count, 34, g->tree->seed),
                          limb->cloud, tree_swing_at(near) / whole, tree_swing_at(far) / whole });
}

static void grow_trunk(Growth *g, int32_t pieces, float up_to) {
    for (int32_t i = 0; i < pieces; i++) {
        const float from = up_to * (float)i / (float)pieces;
        const float to = up_to * (float)(i + 1) / (float)pieces;
        const TreeWood piece = { trunk_at(g, from),
                                 trunk_at(g, to),
                                 trunk_thick_m(g, from),
                                 trunk_thick_m(g, to),
                                 hash2_u32(i, 30, g->tree->seed),
                                 0,
                                 0,
                                 0 };
        add_wood(g->out, &piece);
    }
}

/* share: of the height. The foot stands where the tree does. */
static Vec3 trunk_at(const Growth *g, float share) {
    const float bow = share * sinf(PI_F * g->turns * share);
    const Vec2 aside = vec2_add(vec2_scale(g->lean, share), vec2_scale(g->sweep, 1.6f * bow));
    return (Vec3){ aside.x, aside.y, share * g->tree->height_m };
}

static float trunk_thick_m(const Growth *g, float share) {
    const float butt = share < 0.06f ? lerpf(BUTT, 1, share / 0.06f) : 1;
    return g->tree->trunk_m * butt * lerpf(1.06f, TOP_THICK, powf(share, 1.15f));
}

static void add_cloud(Growth *g, Vec3 middle, float half_m, float light) {
    TreeForm *out = g->out;
    if (out->cloud_count == TREE_CLOUDS_MAX) {
        out->left_out++;
        return;
    }
    const Vec3 trunk = trunk_at(g, clampf(middle.z / g->tree->height_m, 0, 1));
    const float per_m = 1 / g->tree->crown_m;
    middle.z = fmaxf(middle.z, OFF_GROUND_M + TREE_CLOUD_SHAPE[g->tree->kind].high * half_m);
    out->clouds[out->cloud_count] = (TreeCloud){
        .middle = middle,
        .out = { (middle.x - trunk.x) * per_m, (middle.y - trunk.y) * per_m, 0 },
        .half_m = half_m,
        .light = light,
        .seed = hash2_u32(out->cloud_count, 31, g->tree->seed),
        .bough = hash2_u32(out->cloud_count, 31, g->tree->seed),
        .heavy_m = half_m,
    };
    out->cloud_count++;
}

/* what is said of the cloud that was added last */
static void stands_on_rim(Growth *g, bool on_rim) {
    if (g->out->cloud_count > 0 && g->out->left_out == 0) {
        g->out->clouds[g->out->cloud_count - 1].on_rim = on_rim;
    }
}

/* A cloud and smaller ones on its rim, so that its outline has bays and it is no egg. */
static void add_tuft(Growth *g, Vec3 middle, float half_m, float light) {
    enum { ON_RIM = TUFT_CLOUDS - 1 };
    const int32_t nth = g->out->cloud_count;
    const float start = 2 * PI_F * chance(g, nth, 20);
    add_cloud(g, middle, 0.82f * half_m, light);
    for (int32_t i = 0; i < ON_RIM; i++) {
        const Vec2 aside =
            vec2_scale(way(start + 2 * PI_F * ((float)i + 0.5f * chance(g, nth + i, 21)) / ON_RIM),
                       half_m * lerpf(0.55f, 0.75f, chance(g, nth + i, 22)));
        /* a cushion of a pine is a heap, not a plate */
        const float heap = g->tree->kind == TREE_PINE ? 0.34f : 0.12f;
        const float up_m = half_m * lerpf(-0.18f, heap, chance(g, nth + i, 23));
        add_cloud(g, vec3_add(middle, (Vec3){ aside.x, aside.y, up_m }),
                  half_m * lerpf(0.38f, 0.56f, chance(g, nth + i, 24)), light);
        stands_on_rim(g, true);
    }
}

/* up from the trunk, then level into the cloud */
static void add_bough(Growth *g, float from_share, Vec3 to, int32_t cloud) {
    const Vec3 root = trunk_at(g, from_share);
    const float thick_m = BOUGH_SHARE * trunk_thick_m(g, from_share);
    Vec3 knee = vec3_lerp(root, to, 0.55f);
    knee.z = lerpf(root.z, to.z, 0.40f);
    const uint32_t seed = hash2_u32(g->out->wood_count, 32, g->tree->seed);
    add_wood(g->out, &(TreeWood){ root, knee, thick_m, 0.65f * thick_m + BOUGH_THICK_M, seed, cloud,
                                  0, KNEE_SWINGS });
    add_wood(g->out,
             &(TreeWood){ knee, to, 0.65f * thick_m + BOUGH_THICK_M,
                          0.25f * thick_m + BOUGH_THICK_M, hash_u32(seed), cloud, KNEE_SWINGS, 1 });
}

static void add_wood(TreeForm *out, const TreeWood *piece) {
    if (out->wood_count == TREE_WOOD_MAX) {
        out->left_out++;
        return;
    }
    out->wood[out->wood_count++] = *piece;
}

static float chance(const Growth *g, int32_t which, uint32_t salt) {
    return hash_unit(which, (int32_t)salt, g->tree->seed);
}

static Vec2 way(float turn) {
    return (Vec2){ cosf(turn), sinf(turn) };
}
