/* What lightning leaves on a tree that it struck. */
#include "look_blow_letters.h"
#include "look_storm.h"
#include "sim.h"

#define SCAR_GLOWS_S 14.0f
#define SCAR_SEEN_M 80.0f
#define SCAR_LETTER_M 0.13f
#define SCAR_APART_M 0.07f
#define SCAR_WIDE_UP 0.40f /* of the height of the tree */
#define SCAR_RIM 0.45f /* its light, against the middle */
#define SCAR_SALT 0x5703u

/* The bark is blown off in a strip down the trunk: it glows for a while, then the pale wood shows */
void look_storm_scar(LookScene *look, const Sim *sim) {
    const int32_t i = sim->storm.scorched_tree;
    const TreeShapes *shapes = &look->trees.shapes;
    if (i == STRIKE_NO_TREE || i >= shapes->made_count ||
        !wood_tree_stands(&sim->wood, &sim->trees, i)) {
        return;
    }
    const Vec3 foot = sim->trees.items[i].foot;
    if (vec3_len(vec3_sub(foot, look->camera.eye)) > SCAR_SEEN_M) {
        return;
    }
    const Vec3 along = vec3_scale(look->camera.right, 0.5f * LETTER_BROAD * SCAR_LETTER_M);
    const float glows = expf(-sim->storm.scorched_s / SCAR_GLOWS_S);
    for (int32_t k = shapes->first_wood[i]; k < shapes->first_wood[i + 1]; k++) {
        const TreeWood *wood = &shapes->wood[k];
        if (wood->from_swing > 0 || wood->to_swing > 0) { /* a bough */
            continue;
        }
        const float long_m = vec3_len(vec3_sub(wood->to, wood->from));
        const int32_t letters = 1 + (int32_t)(long_m / (0.8f * SCAR_LETTER_M));
        for (int32_t n = 0; n < letters; n++) {
            const float share = ((float)n + 0.5f) / (float)letters;
            Vec3 at = vec3_add(foot, vec3_lerp(wood->from, wood->to, share));
            const Vec3 to_eye = vec3_norm(vec3_sub(look->camera.eye, at));
            const float turns = 0.7f * sinf(1.3f * at.z); /* it winds round the trunk */
            const Vec3 out = vec3_add(to_eye, vec3_scale(look->camera.right, turns));
            at = vec3_add(at, vec3_scale(vec3_norm(out),
                                         1.1f * lerpf(wood->from_m, wood->to_m, share)));
            const float beat = 0.7f + 0.3f * sinf(5 * look->time_s + 7 * at.z);
            const int32_t aside = wood->from.z < SCAR_WIDE_UP * shapes->made_from[i].height_m;
            for (int32_t side = -aside; side <= aside; side++) { /* wide where the slab came off */
                const Vec3 by = vec3_scale(look->camera.right, (float)side * SCAR_APART_M);
                const uint32_t own = hash2_u32(3 * n + side, k, SCAR_SALT);
                add_letter(look, (BlowLetter){ .pos = vec3_add(at, by),
                                               .along = along,
                                               .over = { 0, 0, 0.5f * SCAR_LETTER_M },
                                               .light = glows * beat * (side ? SCAR_RIM : 1),
                                               .white = BLOW_SCAR,
                                               .glyph = sign_of("/|%!", own) });
            }
        }
    }
}
