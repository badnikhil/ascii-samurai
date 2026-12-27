#include "wood.h"

#include <math.h>

#include "fnv.h"
#include "village_faces.h"

#define BLOW_ENDS_STEPS 3 /* the edge passes from one post to the next in less */
#define PARTS_MAX 6       /* of one cut */
#define PUSHED 0.5f       /* the drag of the blade on each of the two sides of its way */
#define WAKES_M 2.5f      /* what lies so near to a cut may have leant on it */
#define BLOCK_LEAST_M 0.1f
#define INTO_GROUND_M 0.3f

static void feel_blade(Wood *wood, const WoodAround *around);
static int32_t prop_of(const Wood *wood, const Village *village, ColliderId id);
static int32_t piece_of(const Wood *wood, ColliderId id);
static void end_blow(Wood *wood, const WoodAround *around);
static void take_prop(const Wood *wood, const WoodAround *around, int32_t prop, WoodPiece *out);
static int32_t split_along(const Wood *wood, const WoodPiece *from, const Plane *plane,
                           WoodPiece parts[PARTS_MAX]);
static void wake_near(Wood *wood, Vec3 at, Colliders *colliders);
static Plane plane_of(const WoodBlow *blow, Vec3 origin, Vec3 *out_middle);
static bool is_held(const Wood *wood, const WoodPiece *piece, const Terrain *terrain);
static void push(WoodPiece *piece, Vec3 at, Vec3 impulse_ns);
static WoodPiece *next_place(Wood *wood, Colliders *colliders);
static void stand_blocks(const Wood *wood, WoodPiece *piece, const ColliderId *old, int32_t count,
                         Colliders *colliders);
static void add_block(WoodPiece *piece, const Shape *block, Colliders *colliders);
static float top_over(const WoodPiece *piece, Vec2 at);

void wood_step(Wood *wood, const WoodAround *around, float dt_s) {
    if (around->strike) {
        feel_blade(wood, around);
    }
    if (wood->blow.count > 0 && ++wood->blow.steps > BLOW_ENDS_STEPS) {
        end_blow(wood, around);
        wood->blow.count = 0;
    }
    if (wood->made > 0) {
        wood_fall_step(wood, around, dt_s);
    }
}

/* It takes the blade some steps to get through a thing; what it did on the way is gathered here. */
static void feel_blade(Wood *wood, const WoodAround *around) {
    WoodBlow *blow = &wood->blow;
    for (int32_t i = 0; i < around->strike->through_count; i++) {
        const BladeThrough *cut = &around->strike->through[i];
        const int32_t prop = prop_of(wood, around->village, cut->collider);
        const int32_t piece = piece_of(wood, cut->collider);
        if (!cut->is_out || (prop < 0 && piece < 0)) {
            continue;
        }
        if (blow->count == 0 || prop != blow->prop || piece != blow->piece) {
            *blow = (WoodBlow){ .prop = prop, .piece = piece };
        }
        blow->steps = 0;
        blow->energy_j += cut->energy_j;
        blow->blade_mps = around->blade_mps;
        blow->normals = vec3_add(blow->normals, cut->normal);
        if (blow->count < WOOD_BLOW_PLACES) {
            blow->at[blow->count++] = cut->at;
        }
    }
}

static int32_t prop_of(const Wood *wood, const Village *village, ColliderId id) {
    for (int32_t i = 0; i < village->prop_count; i++) {
        const PlacedProp *prop = &village->props[i];
        if (prop->what->wood > 0 && id >= prop->first_collider && id < prop->end_collider &&
            !(wood->props_gone & (1u << i))) {
            return i;
        }
    }
    return -1;
}

static int32_t piece_of(const Wood *wood, ColliderId id) {
    for (int32_t i = 0; i < wood_count(wood); i++) {
        for (int32_t k = 0; k < wood->pieces[i].block_count; k++) {
            if (wood->pieces[i].blocks[k] == id) {
                return i;
            }
        }
    }
    return -1;
}

static void end_blow(Wood *wood, const WoodAround *around) {
    const WoodBlow *blow = &wood->blow;
    if (wood->made == 0) {
        const Vec2 middle = around->village->middle_m;
        wood->origin =
            (Vec3){ middle.x, middle.y, terrain_height(around->terrain, middle.x, middle.y) };
    }
    WoodPiece from, parts[PARTS_MAX];
    if (blow->prop >= 0) {
        take_prop(wood, around, blow->prop, &from);
    } else {
        from = wood->pieces[blow->piece];
    }
    Vec3 middle;
    const Plane plane = plane_of(blow, wood->origin, &middle);
    const int32_t count = split_along(wood, &from, &plane, parts);
    wood_tell(wood, WOOD_CUT, middle, blow->energy_j);
    if (count < 2) {
        return;
    }
    wake_near(wood, middle, around->colliders);
    /* A force that does the work E at the speed v leaves the push E / v. */
    const float per_mps2 = 1 / vec3_dot(blow->blade_mps, blow->blade_mps);
    const Vec3 push_ns = vec3_scale(blow->blade_mps, PUSHED * blow->energy_j * per_mps2);
    for (int32_t i = 0; i < count; i++) {
        parts[i].is_fast = from.is_fast && is_held(wood, &parts[i], around->terrain);
        if (parts[i].is_fast) {
            stand_blocks(wood, &parts[i], from.blocks, from.block_count, around->colliders);
        } else {
            push(&parts[i], middle, push_ns);
        }
    }
    wood_take_blocks(&from, around->colliders); /* after the new ones are there, see wood_step */
    if (blow->prop >= 0) {
        wood->props_gone |= 1u << blow->prop;
    }
    for (int32_t i = 0; i < count; i++) {
        const bool is_in_its_place = i == 0 && blow->piece >= 0;
        *(is_in_its_place ? &wood->pieces[blow->piece] : next_place(wood, around->colliders)) =
            parts[i];
    }
}

/* the plane is measured from Wood.origin, a split along the axes of the piece */
static int32_t split_along(const Wood *wood, const WoodPiece *from, const Plane *plane,
                           WoodPiece parts[PARTS_MAX]) {
    const WoodBlow *blow = &wood->blow;
    Vec3 reached[WOOD_BLOW_PLACES];
    for (int32_t i = 0; i < blow->count; i++) {
        reached[i] = wood_to_piece(from, vec3_sub(blow->at[i], wood->origin));
    }
    const Plane along = { wood_along_piece(from, plane->out),
                          plane->off_m - vec3_dot(plane->out, from->at) };
    return wood_split(from, &(WoodPlane){ along, reached, blow->count }, parts, PARTS_MAX);
}

/* but not what is being cut */
static void wake_near(Wood *wood, Vec3 at, Colliders *colliders) {
    for (int32_t i = 0; i < wood_count(wood); i++) {
        WoodPiece *piece = &wood->pieces[i];
        if (i != wood->blow.piece && !piece->is_fast &&
            vec3_len(vec3_sub(piece->at, at)) < WAKES_M) {
            wood_take_blocks(piece, colliders);
            piece->is_asleep = false;
            piece->still_steps = 0;
        }
    }
}

/* A prop as it was built, as one piece that stands fast. */
static void take_prop(const Wood *wood, const WoodAround *around, int32_t prop, WoodPiece *out) {
    const PlacedProp *placed = &around->village->props[prop];
    const Vec2 at = placed->plot.at_m;
    const float turn = placed->plot.turn_rad;
    VillageFace faces[WOOD_FACES_MAX];
    VillageLook built = { .faces = faces, .room = WOOD_FACES_MAX };
    built.at = (Vec3){ at.x, at.y, terrain_height(around->terrain, at.x, at.y) };
    prop_add_faces(&built, placed, around->terrain);
    *out = (WoodPiece){ .is_fast = true,
                        .wood = placed->what->wood,
                        .face_count = built.face_count,
                        .axes = { { cosf(turn), sinf(turn), 0 },
                                  { -sinf(turn), cosf(turn), 0 },
                                  { 0, 0, 1 } } };
    for (int32_t i = 0; i < built.face_count; i++) {
        out->faces[i] = (FacePart){ faces[i], { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } } };
        for (int32_t k = 0; k < 4; k++) {
            out->faces[i].face.corner[k] = wood_along_piece(out, faces[i].corner[k]);
        }
    }
    out->at = vec3_sub(built.at, wood->origin);
    wood_weigh(out);
    for (ColliderId id = placed->first_collider; id < placed->end_collider; id++) {
        out->blocks[out->block_count++] = id;
    }
}

/* Through the middle of all places where the blade came out, along the line from the first to the
 * last: that is truer than the way of the blade at any one of them. */
static Plane plane_of(const WoodBlow *blow, Vec3 origin, Vec3 *out_middle) {
    Vec3 middle = { 0, 0, 0 };
    for (int32_t i = 0; i < blow->count; i++) {
        const Vec3 at = vec3_sub(blow->at[i], origin);
        middle = vec3_add(middle, vec3_scale(at, 1 / (float)blow->count));
    }
    const Vec3 along = vec3_norm(vec3_sub(blow->at[blow->count - 1], blow->at[0]));
    const Vec3 normal = vec3_norm(blow->normals);
    const Vec3 out = vec3_norm(vec3_sub(normal, vec3_scale(along, vec3_dot(normal, along))));
    *out_middle = middle;
    return (Plane){ out, vec3_dot(out, middle) };
}

static bool is_held(const Wood *wood, const WoodPiece *piece, const Terrain *terrain) {
    bool held = false;
    for (int32_t i = 0; i < piece->corner_count && !held; i++) {
        const Vec3 p = vec3_add(wood->origin, wood_from_piece(piece, piece->corners[i]));
        held = p.z < terrain_height(terrain, p.x, p.y) - WOOD_FAST_M;
    }
    return held;
}

static void push(WoodPiece *piece, Vec3 at, Vec3 impulse_ns) {
    piece->vel_mps = vec3_scale(impulse_ns, 1 / piece->mass_kg);
    piece->momentum = vec3_cross(vec3_sub(at, piece->at), impulse_ns);
}

static WoodPiece *next_place(Wood *wood, Colliders *colliders) {
    WoodPiece *place = &wood->pieces[wood->made++ % WOOD_PIECES_MAX];
    wood_take_blocks(place, colliders);
    return place;
}

/* what is left of the posts that stood there */
static void stand_blocks(const Wood *wood, WoodPiece *piece, const ColliderId *old, int32_t count,
                         Colliders *colliders) {
    for (int32_t i = 0; i < count; i++) {
        Shape block = colliders_get(colliders, old[i])->shape;
        block.z1 = wood->origin.z + top_over(piece, (Vec2){ block.at.x - wood->origin.x,
                                                            block.at.y - wood->origin.y });
        add_block(piece, &block, colliders);
    }
}

void wood_lay_blocks(const Wood *wood, WoodPiece *piece, const WoodAround *around) {
    Vec2 low = { INFINITY, INFINITY }, high = { -INFINITY, -INFINITY };
    for (int32_t i = 0; i < piece->corner_count; i++) {
        const Vec3 p = wood_from_piece(piece, piece->corners[i]);
        low = (Vec2){ fminf(low.x, p.x), fminf(low.y, p.y) };
        high = (Vec2){ fmaxf(high.x, p.x), fmaxf(high.y, p.y) };
    }
    const Vec2 wide = vec2_sub(high, low);
    const float step_m = fmaxf(sqrtf(wide.x * wide.y / WOOD_BLOCKS_MAX), BLOCK_LEAST_M);
    for (float y = low.y + 0.5f * step_m; y < high.y; y += step_m) {
        for (float x = low.x + 0.5f * step_m; x < high.x; x += step_m) {
            const Vec2 at = { wood->origin.x + x, wood->origin.y + y };
            const float foot_m = terrain_height(around->terrain, at.x, at.y) - INTO_GROUND_M;
            Shape block = shape_post((Vec3){ at.x, at.y, foot_m }, 0.5f * step_m, 0);
            block.z1 = wood->origin.z + top_over(piece, (Vec2){ x, y });
            add_block(piece, &block, around->colliders);
        }
    }
}

/* one without any height is not there */
static void add_block(WoodPiece *piece, const Shape *block, Colliders *colliders) {
    if (block->z1 <= block->z0 || piece->block_count == WOOD_BLOCKS_MAX) {
        return;
    }
    const SurfaceProps boards = surface_of_boards(piece->wood);
    const ColliderId id = colliders_add(colliders, block, &boards);
    if (id != COLLIDER_NONE) {
        piece->blocks[piece->block_count++] = id;
    }
}

void wood_take_blocks(WoodPiece *piece, Colliders *colliders) {
    for (int32_t i = 0; i < piece->block_count; i++) {
        colliders_remove(colliders, piece->blocks[i]);
    }
    piece->block_count = 0;
}

/* the height of the piece over a place, -INFINITY beside it */
static float top_over(const WoodPiece *piece, Vec2 at) {
    float top_m = -INFINITY;
    for (int32_t i = 0; i < piece->face_count; i++) {
        Vec3 c[4];
        for (int32_t k = 0; k < 4; k++) {
            c[k] = wood_from_piece(piece, face_part_corner(&piece->faces[i], k));
        }
        for (int32_t half = 0; half < 2; half++) { /* 0 1 2 and 1 2 3 */
            const Vec3 a = c[half], ab = vec3_sub(c[half + 1], a), ac = vec3_sub(c[half + 2], a);
            const Vec2 to = { at.x - a.x, at.y - a.y };
            const float all = ab.x * ac.y - ab.y * ac.x;
            const float b = (to.x * ac.y - to.y * ac.x) / all;
            const float d = (ab.x * to.y - ab.y * to.x) / all;
            if (b >= 0 && d >= 0 && b + d <= 1) { /* never of a triangle on its edge: NAN */
                top_m = fmaxf(top_m, a.z + b * ab.z + d * ac.z);
            }
        }
    }
    return top_m;
}

void wood_tell(Wood *wood, WoodKnockKind kind, Vec3 at, float hard) {
    wood->knocks[wood->knocked++ % WOOD_KNOCKS] =
        (WoodKnock){ kind, vec3_add(wood->origin, at), hard };
}

uint32_t wood_hash(const Wood *wood, uint32_t hash) {
    for (int32_t i = 0; i < wood_count(wood); i++) {
        const WoodPiece *piece = &wood->pieces[i];
        const Vec3 now[] = { piece->at,      piece->vel_mps,   piece->momentum, piece->axes.fwd,
                             piece->axes.up, piece->rested_at, piece->turns[0] };
        const int32_t steps[] = { piece->is_fast, piece->is_asleep, piece->still_steps };
        hash = fnv1a_bytes(hash, now, sizeof now);
        hash = fnv1a_bytes(hash, steps, sizeof steps);
    }
    return hash;
}
