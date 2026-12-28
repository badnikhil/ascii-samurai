/* Lightning in wood. The sap under the bark boils at once: it tears a long slab off the trunk, from
 * the crown down, and flings splinters about. A thin trunk breaks there. */
#include "wood_bolt.h"

#include "hash.h"
#include "village_faces.h"

/* TASTE, all of it */
#define BREAKS_UP 0.30f /* so far up, of its height */
#define BREAKS_ASLANT 0.6f
#define BREAKS_J 60.0f
#define BREAKS_MPS 7.0f
#define SLAB_FROM 0.12f /* of the height of the trunk */
#define SLAB_TO 0.42f
#define SLAB_WIDE 0.45f /* its half breadth, against the radius of the trunk */
#define SLAB_MPS 2.6f
#define SLAB_TURNS_RADPS 0.9f /* it topples */
#define SPLINTERS 11
#define SPLINTER_LEAST_M 0.35f
#define SPLINTER_MOST_M 1.10f
#define SPLINTER_HALF_M 0.028f
#define SPLINTER_LEAST_MPS 3.5f
#define SPLINTER_MOST_MPS 7.0f
#define SPLINTER_RISES 0.45f
#define SPLINTER_TURNS_RADPS 9.0f
#define BURNS_EVERY 3 /* one splinter in so many is alight */

typedef struct {
    Vec3 low, high; /* its ends, in the world */
    float half_m;
    Vec3 mps;
    float turns_radps; /* end over end, the upper end first */
    bool burns;
} Slat;

static void fling(Wood *wood, const WoodAround *around, const Timber *timber, const Slat *slat) {
    const Vec3 middle = vec3_lerp(slat->low, slat->high, 0.5f);
    VillageFace faces[6];
    VillageLook built = { .faces = faces, .room = 6, .at = middle };
    Site3 site = { .look = &built, .seed = wood->made };
    add_beam(&site, slat->low, slat->high, slat->half_m, FACE_FRESH);
    WoodPiece *piece = wood_drop_burning(wood, &built, *timber, around->colliders);
    if (!slat->burns) {
        piece->fire = (WoodFire){ 0 };
    }
    const Vec3 along = vec3_sub(slat->high, slat->low);
    const float inertia_kgm2 = piece->mass_kg * vec3_dot(along, along) / 12; /* of a thin rod */
    const Vec3 axis = vec3_norm(vec3_cross(along, slat->mps));
    wood_push(piece, vec3_scale(slat->mps, piece->mass_kg),
              vec3_scale(axis, slat->turns_radps * inertia_kgm2));
}

void wood_splinter(Wood *wood, const WoodAround *around, const Timber *timber,
                   const WoodStem *stem) {
    for (int32_t i = 0; i < SPLINTERS; i++) {
        const uint32_t own = stem->seed;
        const float turn = TAU_F * ((float)i + hash_unit(i, 1, own)) / SPLINTERS;
        const Vec3 out = { cosf(turn), sinf(turn), 0 };
        const float half_m =
            0.5f * lerpf(SPLINTER_LEAST_M, SPLINTER_MOST_M, hash_unit(i, 2, own));
        Vec3 at = vec3_lerp(stem->low, stem->high, hash_unit(i, 3, own));
        at = vec3_add(at, vec3_scale(out, stem->radius_m + 2 * SPLINTER_HALF_M));
        const Vec3 up = { 0, 0, half_m };
        Vec3 way = vec3_add(out, (Vec3){ 0, 0, SPLINTER_RISES * hash_unit(i, 4, own) });
        way = vec3_scale(way, lerpf(SPLINTER_LEAST_MPS, SPLINTER_MOST_MPS, hash_unit(i, 5, own)));
        fling(wood, around, timber,
              &(Slat){ .low = vec3_sub(at, up),
                       .high = vec3_add(at, up),
                       .half_m = SPLINTER_HALF_M * (0.6f + 0.8f * hash_unit(i, 6, own)),
                       .mps = way,
                       .turns_radps = SPLINTER_TURNS_RADPS * (2 * hash_unit(i, 7, own) - 1),
                       .burns = i % BURNS_EVERY == 0 });
    }
}

static void tear_slab_off(Wood *wood, const WoodAround *around, const Timber *timber,
                          const WoodStem *stem) {
    const float turn = TAU_F * hash_unit(0, 8, stem->seed);
    const Vec3 out = { cosf(turn), sinf(turn), 0 };
    const float half_m = SLAB_WIDE * stem->radius_m;
    const Vec3 aside = vec3_scale(out, stem->radius_m + 1.5f * half_m);
    fling(wood, around, timber,
          &(Slat){ .low = vec3_add(stem->low, aside),
                   .high = vec3_add(stem->high, aside),
                   .half_m = half_m,
                   .mps = vec3_scale(out, SLAB_MPS),
                   .turns_radps = SLAB_TURNS_RADPS });
}

void wood_tree_struck(Wood *wood, const WoodAround *around, int32_t number) {
    const Tree tree = around->trees->items[number]; /* as it stood */
    const Timber timber = tree_timber(&tree);
    const float turn = TAU_F * hash_unit(0, 9, tree.seed);
    if (tree.trunk_m < WOOD_THIN_TREE_M) {
        const Vec3 way = { cosf(turn), sinf(turn), 0 };
        const Vec3 at = vec3_add(tree.foot, (Vec3){ 0, 0, BREAKS_UP * tree.height_m });
        const Vec3 across = { BREAKS_ASLANT * way.x, BREAKS_ASLANT * way.y, 1 };
        WoodAround bolt = *around;
        bolt.blade_mps = vec3_scale(way, BREAKS_MPS);
        around->trees->items[number].paid_j += BREAKS_J;
        wood_fell_tree(wood, &bolt, number,
                       &(BladeThrough){ .at = at, .normal = vec3_norm(across) });
    } else {
        (void)wood_take_tree(wood, around, number);
    }
    for (int32_t i = 0; i < wood_count(wood); i++) {
        WoodPiece *piece = &wood->pieces[i];
        if (piece->tree.number == number && piece->tree.bough_count > 0) {
            piece->fire.heat = 1;
            piece->fire.by_bolt = true;
        }
    }
    wood->is_hot = true;
    const WoodStem stem = { vec3_add(tree.foot, (Vec3){ 0, 0, SLAB_FROM * tree.height_m }),
                            vec3_add(tree.foot, (Vec3){ 0, 0, SLAB_TO * tree.height_m }),
                            tree.trunk_m, tree.seed };
    tear_slab_off(wood, around, &timber, &stem);
    wood_splinter(wood, around, &timber, &stem);
}
