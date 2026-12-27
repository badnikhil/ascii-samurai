#include "tree_dress.h"

#include "hash.h"

static float smooth(float v, float from, float to);

TreeDress tree_dress(const Tree *tree, int32_t day_of_year) {
    static const Vec3 PINE = { 0.16f, 0.72f, 0.58f }, CEDAR = { 0.52f, 0.68f, 0.18f },
                      MAPLE = { 0.50f, 0.86f, 0.20f }, MAPLE_RED = { 1.30f, 0.20f, 0.06f },
                      CHERRY = { 0.40f, 0.74f, 0.30f }, CHERRY_RUST = { 0.95f, 0.40f, 0.10f },
                      BLOSSOM = { 1.0f, 0.70f, 0.81f };
    const float shade = lerpf(0.82f, 1.15f, hash_unit(3, 0, tree->seed));
    /* no two turn on the same day */
    const float day = (float)day_of_year + 14 * (hash_unit(4, 0, tree->seed) - 0.5f);
    TreeDress dress = { PINE, 1, false };
    switch ((TreeKind)tree->kind) {
    case TREE_PINE:
    case TREE_KINDS: break;
    case TREE_CEDAR: dress.colour = CEDAR; break;
    case TREE_MAPLE: /* in the south of Japan red about the 20th of November, day 324 */
        dress.colour = vec3_lerp(MAPLE, MAPLE_RED, smooth(day, 296, 322));
        dress.leaves = day < 200 ? smooth(day, 88, 112) : 1 - smooth(day, 334, 352);
        break;
    case TREE_WEEPING:
    case TREE_CHERRY: /* in bloom about the 5th of April, day 95, before its leaves */
        dress.colour = vec3_lerp(vec3_lerp(BLOSSOM, CHERRY, smooth(day, 101, 112)), CHERRY_RUST,
                                 smooth(day, 285, 312));
        dress.in_bloom = day < 106;
        dress.leaves = day < 200 ? smooth(day, 80, 92) : 1 - smooth(day, 318, 336);
        break;
    }
    dress.colour = vec3_scale(dress.colour, shade);
    return dress;
}

static float smooth(float v, float from, float to) {
    const float t = clampf((v - from) / (to - from), 0, 1);
    return t * t * (3 - 2 * t);
}
