/* Fire on trees, standing and felled. It climbs from twig to twig and takes the leaves; the trunk and
 * the boughs are too thick to burn away and stay black. */
#include "wood_burn.h"

/* so long they take to catch in full heat. TASTE, as fast as other wood (wood_burn.h) */
#define GREEN_CATCHES_S 18.0f
#define RESIN_CATCHES_S 11.0f /* pine and cedar */
#define DEAD_CATCHES_S 1.4f   /* a crown that lies there */
#define LOG_CATCHES_S 12.0f   /* bare and green */
#define CROWN_BURNS_S 9.0f
#define LOG_BURNS_S 14.0f
#define FLARES_UP_S 0.8f
#define SINKS_FROM 0.7f /* of its leaves or bark */
#define OUT_BELOW 0.05f
#define CLIMBS_MPS 1.1f
#define BLACKENS_S 2.5f
#define EACH_BURNS 0.45f /* one bough, as a share of the whole time */
#define TOUCHES_M 0.9f   /* a flame so near to the middle of a bough is among its twigs */
#define TOUCHED_CATCHES_S 1.2f
#define HEATS_WITHIN_M 40.0f

static bool has_resin(const Tree *tree) {
    return tree->kind == TREE_PINE || tree->kind == TREE_CEDAR;
}

void wood_tree_heat(Wood *wood, const WoodAround *around, const Flames *flames) {
    if (wood->fire_steps % WOOD_FELT_EVERY != 0 || !around->her || around->trees->count == 0) {
        return;
    }
    Trees *trees = around->trees;
    const TreeSquares near =
        trees_squares(trees, (Vec2){ around->her->x, around->her->y }, HEATS_WITHIN_M);
    for (int32_t y = near.y0; y <= near.y1 && near.x0 <= near.x1; y++) {
        const int32_t *first = &trees->first_in_square[y * trees->squares_x];
        for (int32_t i = first[near.x0]; i < first[near.x1 + 1]; i++) {
            Tree *tree = &trees->items[i];
            const Plot foot = { .at_m = { tree->foot.x, tree->foot.y } };
            if (tree->is_felled) {
                continue;
            }
            tree->heat = wood_heated(tree->heat, flames, &foot,
                                     has_resin(tree) ? RESIN_CATCHES_S : GREEN_CATCHES_S);
            wood->is_hot |= tree->heat > 0;
            if (tree->heat >= 1) {
                wood->pieces[wood_take_tree(wood, around, i)].fire.heat = 1;
            }
        }
    }
}

/* the ground under it, from end to end if it lies */
static Plot plot_of(const Wood *wood, const WoodPiece *piece) {
    const Vec3 along = piece->axes.up; /* as it grew */
    const float lies = hypotf(along.x, along.y);
    return (Plot){ .at_m = { wood->origin.x + piece->at.x, wood->origin.y + piece->at.y },
                   .turn_rad = atan2f(along.y, along.x),
                   .half_m = { 0.8f * lies * piece->reach_m, 0 } };
}

static float catches_s(const WoodPiece *piece, const Tree *tree) {
    return piece->tree.bough_count == 0 ? LOG_CATCHES_S
           : !piece->is_fast            ? DEAD_CATCHES_S
           : has_resin(tree)            ? RESIN_CATCHES_S
                                        : GREEN_CATCHES_S;
}

void wood_tree_burn(Wood *wood, int32_t number, const WoodAround *around, const Flames *flames,
                    float dt_s) {
    WoodPiece *piece = &wood->pieces[number];
    WoodFire *fire = &piece->fire;
    if (fire->burnt >= 1) {
        fire->charred = fminf(fire->charred + dt_s / BLACKENS_S, 1);
        return;
    }
    if (!fire->burns && (wood->fire_steps + number) % WOOD_FELT_EVERY == 0) {
        const Tree *tree = &around->trees->items[piece->tree.number];
        const Plot plot = plot_of(wood, piece);
        fire->heat = fire->heat < 1 ? wood_heated(fire->heat, flames, &plot, catches_s(piece, tree))
                                    : 1;
        fire->burns = fire->heat >= 1;
    }
    wood->is_hot |= fire->heat > 0;
    if (!fire->burns) {
        return;
    }
    /* the rain takes some seconds to win over what a bolt has boiled dry */
    const float dry = fmaxf(1 - flames->grass->soaked, fire->by_bolt ? 1 - fire->burnt : 0);
    const float most = smoothf(1, SINKS_FROM, fire->burnt) * dry * dry;
    fire->foot_m = terrain_height(around->terrain, wood->origin.x + piece->at.x,
                                  wood->origin.y + piece->at.y) - wood->origin.z;
    fire->flames = fminf(fire->flames + dt_s / FLARES_UP_S, most);
    fire->burnt += dt_s * dry / (piece->tree.bough_count > 0 ? CROWN_BURNS_S : LOG_BURNS_S);
    fire->charred = fminf(fire->charred + dt_s / BLACKENS_S, 1);
    fire->up_m += dt_s * CLIMBS_MPS;
    if (fire->burnt >= 1 || dry * dry < OUT_BELOW) {
        fire->burns = false;
        fire->heat = fire->flames = 0;
        fire->burnt = fminf(fire->burnt, 1);
    }
}

/* One bough after the other: from below in a tree that stands, from the thick end in one that lies. */
int32_t wood_tree_flames(const Wood *wood, const WoodPiece *piece, Vec3 out_feet[WOOD_FLAMES]) {
    const Felled *tree = &piece->tree;
    const int32_t every = 1 + (tree->bough_count - 1) / WOOD_FLAMES;
    int32_t count = 0;
    for (int32_t i = 0; i < tree->bough_count && count < WOOD_FLAMES; i += every) {
        const float begins = (1 - EACH_BURNS) * (float)i / (float)tree->bough_count;
        const float gone = piece->fire.by_bolt ? piece->fire.burnt
                                               : (piece->fire.burnt - begins) / EACH_BURNS;
        if (gone >= 0 && gone < 1) {
            out_feet[count++] =
                vec3_add(wood->origin, wood_from_piece(piece, tree->boughs[i].at));
        }
    }
    return count;
}

void wood_burn_touch_crown(Wood *wood, Vec3 at, float dt_s) {
    const Vec3 from = vec3_sub(at, wood->origin);
    for (int32_t i = 0; i < wood_count(wood); i++) {
        WoodPiece *piece = &wood->pieces[i];
        bool is_in = false;
        for (int32_t k = 0; k < piece->tree.bough_count && wood_is_trunk(piece) && !is_in; k++) {
            is_in = vec3_len(vec3_sub(wood_from_piece(piece, piece->tree.boughs[k].at), from)) <
                    TOUCHES_M;
        }
        if (is_in && piece->fire.burnt < 1) {
            piece->fire.heat = fminf(piece->fire.heat + dt_s / TOUCHED_CATCHES_S, 1);
            wood->is_hot = true;
        }
    }
}
