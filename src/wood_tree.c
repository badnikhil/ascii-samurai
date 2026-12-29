/* What her blade does to a standing tree: it leaves a notch, or it parts the trunk. Then stump and
 * tree are pieces of wood like any other, but for the crown (wood_crown.c). */
#include "wood.h"

#include "village_faces.h"

#define NEAR_BLADE_M 0.6f   /* the foot of a tree is so near to where it is struck at most */
#define NOTCHED_LEAST 0.15f /* of what a whole trunk needs: so much is always left */
#define FACE_STEEPEST 0.35f /* the least height of the way square to a cut: 70 degrees */
#define ROOT_M 0.45f        /* of the trunk goes on in the ground */
#define FAR_M 100.0f        /* from Wood.origin: from there on a float is too coarse */
/* she keeps out of the way of a trunk that leans over her */
#define LEANS_FROM 0.04f
#define KEEPS_OFF_M 1.0f

static int32_t tree_at(const Trees *trees, const BladeThrough *cut);
static void notch(Wood *wood, const WoodAround *around, const Tree *tree, const BladeThrough *cut,
                  float share);
static void stand_as_piece(WoodPiece *out, const Tree *tree, int32_t number, Vec3 origin);
static void add_stump_block(Wood *wood, const Tree *tree, int32_t number, float top_m,
                            Colliders *colliders);

bool wood_tree_feel_blade(Wood *wood, const WoodAround *around, const BladeThrough *cut) {
    const int32_t number = tree_at(around->trees, cut);
    if (number < 0) {
        return false;
    }
    Tree *tree = &around->trees->items[number];
    const Timber timber = tree_timber(tree);
    const float whole_j =
        surface_of_timber(&timber).cut_j_per_m2 * PI_F * tree->trunk_m * tree->trunk_m;
    tree->paid_j += cut->energy_j;
    const bool sticks =
        around->strike->kind == STRIKE_STUCK && around->strike->collider == cut->collider;
    if (cut->is_out && cut->is_severed) {
        wood_fell_tree(wood, around, number, cut);
    } else if (cut->is_out || sticks) { /* the blow is over */
        const float share = tree->paid_j / whole_j;
        if (share > WOOD_BREAKS_AT) {
            wood_fell_tree(wood, around, number, cut);
        } else {
            notch(wood, around, tree, cut, share);
        }
    }
    return true;
}

/* -1: none */
static int32_t tree_at(const Trees *trees, const BladeThrough *cut) {
    if (trees->count == 0) {
        return -1;
    }
    const TreeSquares near = trees_squares(trees, (Vec2){ cut->at.x, cut->at.y }, NEAR_BLADE_M);
    for (int32_t y = near.y0; y <= near.y1 && near.x0 <= near.x1; y++) {
        const int32_t *first = &trees->first_in_square[y * trees->squares_x];
        for (int32_t i = first[near.x0]; i < first[near.x1 + 1]; i++) {
            if (!trees->items[i].is_felled && trees->items[i].solid == cut->collider) {
                return i;
            }
        }
    }
    return -1;
}

/* The next cut finds the less to do. ponytail: at any height, as with bamboo */
static void notch(Wood *wood, const WoodAround *around, const Tree *tree, const BladeThrough *cut,
                  float share) {
    const Timber timber = tree_timber(tree);
    around->colliders->items[tree->solid].surface.cut_j_per_m2 =
        fmaxf(1 - share, NOTCHED_LEAST) * surface_of_timber(&timber).cut_j_per_m2;
    wood->notches[wood->notched++ % WOOD_NOTCHES] =
        (WoodNotch){ .tree = (int32_t)(tree - around->trees->items),
                     .at_m = { tree->foot.x, tree->foot.y, cut->at.z },
                     .radius_m = tree->trunk_m,
                     .from = vec2_scale(vec2_norm((Vec2){ around->blade_mps.x,
                                                          around->blade_mps.y }), -1) };
}

void wood_fell_tree(Wood *wood, const WoodAround *around, int32_t number,
                    const BladeThrough *cut) {
    Tree *tree = &around->trees->items[number];
    wood_count_from(wood, tree->foot);
    WoodPiece *whole = wood_next_place(wood, around->colliders);
    stand_as_piece(whole, tree, number, wood->origin);
    Vec3 face = cut->normal;
    face.z = fmaxf(face.z, FACE_STEEPEST);
    face = vec3_norm(face);
    const Vec3 at = vec3_sub(cut->at, wood->origin), on = wood_to_piece(whole, at);
    WoodPiece parts[2];
    const Plane plane = { face, vec3_dot(face, on) };
    if (wood_split(whole, &(WoodPlane){ plane, &on, 1, 0 }, parts, 2) < 2) {
        whole->face_count = 0; /* too near to its end: its place is free again */
        return;
    }
    const int32_t place = (int32_t)(whole - wood->pieces);
    const WoodShove shove = wood_shove_by(around->blade_mps, at, tree->paid_j);
    (void)wood_leave_parts(wood, place, parts, 2, &shove, around);
    add_stump_block(wood, tree, number, cut->at.z, around->colliders);
    colliders_remove(around->colliders, tree->solid); /* after the new one: blow.c reads it still */
    tree->solid = COLLIDER_NONE;
    tree->is_felled = true;
    wood_note_cut(wood, place, cut->at, tree->paid_j);
}

void wood_note_cut(Wood *wood, int32_t piece, Vec3 at, float energy_j) {
    WoodBlow *blow = wood_blow_through(wood, piece);
    blow->energy_j = energy_j;
    blow->is_over = blow->stays = true;
    blow->count = 1;
    blow->line_count = 2;
    wood_tell(wood, &(WoodKnock){ .kind = WOOD_CUT, .at_m = at, .to_m = at, .hard = energy_j });
}

int32_t wood_take_tree(Wood *wood, const WoodAround *around, int32_t number) {
    Tree *tree = &around->trees->items[number];
    wood_count_from(wood, tree->foot);
    WoodPiece *whole = wood_next_place(wood, around->colliders);
    stand_as_piece(whole, tree, number, wood->origin);
    wood_weigh(whole);
    whole->blocks[whole->block_count++] = tree->solid;
    tree->solid = COLLIDER_NONE;
    tree->is_felled = true;
    return (int32_t)(whole - wood->pieces);
}

bool wood_tree_stands(const Wood *wood, const Trees *trees, int32_t number) {
    bool stands = !trees->items[number].is_felled;
    for (int32_t i = 0; i < wood_count(wood) && !stands; i++) { /* it may be a piece, whole */
        const Felled *tree = &wood->pieces[i].tree;
        stands = tree->is_there && tree->number == number && tree->cut_count == 0;
    }
    return stands;
}

void wood_count_from(Wood *wood, Vec3 foot) {
    const Vec3 by = vec3_sub(foot, wood->origin);
    if (wood->made > 0 && hypotf(by.x, by.y) < FAR_M) {
        return;
    }
    wood->origin = foot;
    for (int32_t i = 0; i < wood_count(wood); i++) {
        WoodPiece *piece = &wood->pieces[i];
        piece->at = vec3_sub(piece->at, by);
        piece->was_at = vec3_sub(piece->was_at, by);
        piece->foot = vec3_sub(piece->foot, by);
        piece->rested_at = vec3_sub(piece->rested_at, by);
        piece->fire.foot_m -= by.z;
    }
}

/* round beams, one on the other, as crooked as it grew */
static void stand_as_piece(WoodPiece *out, const Tree *tree, int32_t number, Vec3 origin) {
    static TreeForm form; /* too large for the stack */
    static VillageFace faces[WOOD_FACES_MAX];
    tree_form(tree, &form);
    VillageLook built = { .faces = faces, .room = WOOD_FACES_MAX };
    Site3 site = { .look = &built, .seed = tree->seed };
    for (int32_t i = 0; i < form.wood_count; i++) {
        const TreeWood *wood = &form.wood[i];
        if (tree_wood_is_trunk(wood)) {
            const Vec3 root = { 0, 0, built.face_count == 0 ? ROOT_M : 0 };
            add_round_beam(&site, vec3_sub(wood->from, root), wood->to,
                           (Vec2){ wood->from_m, wood->to_m }, FACE_WOOD);
        }
    }
    const Vec3 foot = vec3_sub(tree->foot, origin);
    *out = (WoodPiece){ .is_fast = true,
                        .prop = WOOD_NO_PROP,
                        .timber = tree_timber(tree),
                        .face_count = built.face_count,
                        .at = foot,
                        .foot = foot,
                        .axes = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } } };
    felled_begin(&out->tree, tree, number, &form);
    for (int32_t i = 0; i < built.face_count; i++) {
        out->faces[i] =
            (FacePart){ .face = faces[i], .part = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } } };
    }
}

/* It is where the trunk was solid, which stands straight, and not where the crooked stump is. */
static void add_stump_block(Wood *wood, const Tree *tree, int32_t number, float top_m,
                            Colliders *colliders) {
    for (int32_t i = 0; i < wood_count(wood); i++) {
        WoodPiece *piece = &wood->pieces[i];
        if (piece->is_fast && piece->tree.is_there && piece->tree.number == number) {
            const Vec3 root = vec3_sub(tree->foot, (Vec3){ 0, 0, ROOT_M });
            const Shape block = shape_post(root, tree->trunk_m, top_m - root.z);
            wood_add_block(piece, &block, colliders);
        }
    }
}

/* aside of the line that the trunk makes over the ground */
Vec2 wood_tree_way_off(const Wood *wood, const WoodPiece *piece, Vec3 her) {
    const Vec3 axis = piece->axes.up;
    const Vec2 leans = { axis.x, axis.y };
    if (vec2_len(leans) < LEANS_FROM) {
        return (Vec2){ 0, 0 };
    }
    const Vec2 way = vec2_norm(leans);
    const Vec2 off = { her.x - wood->origin.x - piece->at.x, her.y - wood->origin.y - piece->at.y };
    const Vec2 side = { -way.y, way.x };
    const float along_m = vec2_dot(off, way), aside_m = vec2_dot(off, side);
    /* the middle of the piece is over its butt at first and far from it when it lies */
    const float butt_m = vec2_len(leans) * piece->tree.foot.z;
    if (along_m < butt_m || fabsf(aside_m) > KEEPS_OFF_M) {
        return (Vec2){ 0, 0 };
    }
    return vec2_scale(side, copysignf(KEEPS_OFF_M - fabsf(aside_m), aside_m));
}
