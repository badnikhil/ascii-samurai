#include "wood.h"
#include "wood_lantern.h"

#include <math.h>

#include "fnv.h"
#include "village_faces.h"

#define PARTS_MAX 6       /* of one cut */
#define PUSHED 0.5f       /* the drag of the blade on each of the two sides of its way */
#define WAKES_M 2.5f      /* what lies so near to a cut may have leant on it */
#define BLOCK_M 0.37f     /* she steps onto nothing narrower: is_wide_enough in world.c */
#define LOOKS_IN_BLOCK 4  /* places each way, for the height of a block */
#define INTO_GROUND_M 0.3f
#define CORD_TUGS_MPS 0.45f /* TASTE: so that a lantern falls on an edge */
#define HER_HEAD_M 1.6f
#define LIES_STEPS 10 /* it has not moved for so long: soon it sleeps */
/* TASTE: some twenty times what the push of the blade does to so heavy a thing, to be seen */
#define SHAKES_PER_J 0.04f /* rad/s */

static void feel_blade(Wood *wood, const WoodAround *around);
static int32_t prop_of(const Wood *wood, const Village *village, ColliderId id);
static int32_t piece_of(const Wood *wood, ColliderId id);
static WoodBlow *blow_through(Wood *wood, int32_t piece);
static bool goes_on(const WoodBlow *blow);
static Vec3 first_place(const WoodAround *around, const BladeThrough *cut);
static void note_swept(WoodBlow *blow, const BladeLine *blade);
static void end_blow(Wood *wood, WoodBlow *blow, const WoodAround *around);
static int32_t take_prop(Wood *wood, const WoodAround *around, int32_t prop);
static Vec3 on_middle_of(const Wood *wood, const WoodBlow *blow, Vec3 at);
static void shake(WoodPiece *piece, Vec3 blade_mps, float joules);
static int32_t split_along(const Wood *wood, const WoodBlow *blow, const Plane *plane,
                           WoodPiece parts[PARTS_MAX]);
static void wake_near(Wood *wood, Vec3 at, Colliders *colliders);
static bool is_being_cut(const Wood *wood, int32_t piece);
static Plane plane_of(const WoodBlow *blow, Vec3 origin, Vec3 *out_middle);
static bool is_held(const Wood *wood, const WoodPiece *piece, const Terrain *terrain);
static void push(WoodPiece *piece, Vec3 at, Vec3 impulse_ns);
static void tug_lantern(WoodPiece *lantern, Vec3 post);
static void stand_blocks(const Wood *wood, WoodPiece *piece, const ColliderId *old, int32_t count,
                         Colliders *colliders);
static void add_block(WoodPiece *piece, const Shape *block, Colliders *colliders);
static float top_over(const WoodPiece *piece, Vec2 at);
static float top_round(const WoodPiece *piece, Vec2 middle);

void wood_step(Wood *wood, const WoodAround *around, float dt_s) {
    wood->is_struck = false;
    if (around->strike) {
        feel_blade(wood, around);
    }
    for (int32_t i = 0; i < WOOD_BLOWS; i++) {
        WoodBlow *blow = &wood->blows[i];
        blow->steps++;
        if (goes_on(blow) && blow->steps > 1) { /* no touch: it is through, or it sticks */
            blow->is_over = true;
            if (blow->count > 0) {
                note_swept(blow, &around->blade);
                end_blow(wood, blow, around);
            }
        }
    }
    if (wood->made > 0) {
        for (int32_t i = 0; i < WOOD_KNOCKS; i++) {
            wood->knocks[i].steps++;
        }
        wood_fall_step(wood, around, dt_s);
        wood_lantern_break_arms(wood, around);
    }
}

/* It takes the blade some steps to get through a thing; what it did on the way is gathered here. */
static void feel_blade(Wood *wood, const WoodAround *around) {
    float bites_j = 0;
    for (int32_t i = 0; i < around->strike->through_count; i++) {
        const BladeThrough *cut = &around->strike->through[i];
        const int32_t prop = prop_of(wood, around->village, cut->collider);
        const int32_t piece =
            prop >= 0 ? take_prop(wood, around, prop) : piece_of(wood, cut->collider);
        if (piece < 0) {
            continue;
        }
        WoodBlow *blow = blow_through(wood, piece);
        wood->is_struck = true;
        if (blow->energy_j == 0) {
            note_swept(blow, &around->blade_was);
            blow->line[blow->line_count++] = on_middle_of(wood, blow, first_place(around, cut));
        }
        if (blow->steps > 0 || blow->energy_j == 0) { /* its first touch in this step */
            note_swept(blow, &around->blade);
        }
        blow->steps = 0;
        blow->energy_j += cut->energy_j;
        bites_j += cut->energy_j;
        blow->blade_mps = around->blade_mps;
        shake(&wood->pieces[piece], around->blade_mps, cut->energy_j);
        if (cut->is_out && blow->count < WOOD_BLOW_PLACES) {
            blow->line[blow->line_count++] = on_middle_of(wood, blow, cut->at);
            blow->at[blow->count++] = cut->at;
            blow->normals = vec3_add(blow->normals, cut->normal);
        }
    }
    if (bites_j > 0) {
        wood_tell(wood, &(WoodKnock){ .kind = WOOD_BITE,
                                      .at_m = around->strike->at,
                                      .hard = bites_j });
    }
}

/* the one that is in this piece already, or a new one */
static WoodBlow *blow_through(Wood *wood, int32_t piece) {
    WoodBlow *longest_over = &wood->blows[0];
    for (int32_t i = 0; i < WOOD_BLOWS; i++) {
        WoodBlow *blow = &wood->blows[i];
        if (goes_on(blow) && blow->piece == piece) {
            return blow;
        }
        longest_over = blow->steps > longest_over->steps ? blow : longest_over;
    }
    const WoodPiece *of = &wood->pieces[piece];
    *longest_over = (WoodBlow){ .piece = piece, .across = of->axes.left, .stays = of->is_fast };
    return longest_over;
}

/* Where the blade went in. It is known of the last thing it met in the step only; for the others
 * the place at the end of the step will do. */
static Vec3 first_place(const WoodAround *around, const BladeThrough *cut) {
    return around->strike->collider == cut->collider ? around->strike->at : cut->at;
}

static bool goes_on(const WoodBlow *blow) {
    return blow->energy_j > 0 && !blow->is_over;
}

static void note_swept(WoodBlow *blow, const BladeLine *blade) {
    enum { ALONG = 4 }; /* the blade is 0.7 m long: 0.23 m apart */
    for (int32_t i = 0; i < ALONG && blow->swept_count < WOOD_SWEPT_PLACES; i++) {
        blow->swept[blow->swept_count++] =
            vec3_lerp(blade->base, blade->tip, (float)i / (ALONG - 1));
    }
}

/* the place beside it on the long middle of a thing that still stands: `at` is behind it */
static Vec3 on_middle_of(const Wood *wood, const WoodBlow *blow, Vec3 at) {
    const Vec3 across = blow->across, foot = wood->pieces[blow->piece].foot;
    const Vec3 off = vec3_sub(vec3_sub(at, wood->origin), foot);
    return vec3_add(foot, vec3_sub(off, vec3_scale(across, vec3_dot(off, across))));
}

/* the way the blade goes */
static void shake(WoodPiece *piece, Vec3 blade_mps, float joules) {
    const Vec3 way = vec3_norm((Vec3){ blade_mps.x, blade_mps.y, 0 });
    const Vec3 over = { -way.y, way.x, 0 };
    piece->tilt_rate = vec3_add(piece->tilt_rate, vec3_scale(over, SHAKES_PER_J * joules));
}

static int32_t prop_of(const Wood *wood, const Village *village, ColliderId id) {
    for (int32_t i = 0; i < village->prop_count; i++) {
        const PlacedProp *prop = &village->props[i];
        if (prop->what->timber.share > 0 && id >= prop->first_collider && id < prop->end_collider &&
            !wood->props_gone[i]) {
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

static void end_blow(Wood *wood, WoodBlow *blow, const WoodAround *around) {
    WoodPiece from = wood->pieces[blow->piece], parts[PARTS_MAX];
    Vec3 middle;
    const Plane plane = plane_of(blow, wood->origin, &middle);
    const int32_t count = split_along(wood, blow, &plane, parts);
    wood_tell(wood, &(WoodKnock){ .kind = WOOD_CUT,
                                  .at_m = vec3_add(wood->origin, blow->line[0]),
                                  .to_m = vec3_add(wood->origin, blow->line[blow->line_count - 1]),
                                  .hard = blow->energy_j });
    if (count < 2) {
        return;
    }
    wood->props_cut[from.prop] = true;
    wake_near(wood, middle, around->colliders);
    /* A force that does the work E at the speed v leaves the push E / v. */
    const float per_mps2 = 1 / vec3_dot(blow->blade_mps, blow->blade_mps);
    const Vec3 push_ns = vec3_scale(blow->blade_mps, PUSHED * blow->energy_j * per_mps2);
    blow->stays = false;
    for (int32_t i = 0; i < count; i++) {
        parts[i].is_fast = from.is_fast && is_held(wood, &parts[i], around->terrain);
        if (parts[i].is_fast) {
            blow->stays = true;
            parts[i].tilts = from.tilts;
            parts[i].tilt_rate = from.tilt_rate;
            parts[i].foot = from.foot;
            stand_blocks(wood, &parts[i], from.blocks, from.block_count, around->colliders);
        } else if (parts[i].is_parted) {
            push(&parts[i], middle, push_ns);
        } else if (parts[i].has_flame) {
            tug_lantern(&parts[i], middle);
        }
    }
    wood_take_blocks(&from, around->colliders); /* after the new ones are there, see wood_step */
    wood->pieces[blow->piece] = parts[0];
    for (int32_t i = 1; i < count; i++) {
        *wood_next_place(wood, around->colliders) = parts[i];
    }
}

/* the plane is measured from Wood.origin, a split along the axes of the piece */
static int32_t split_along(const Wood *wood, const WoodBlow *blow, const Plane *plane,
                           WoodPiece parts[PARTS_MAX]) {
    const WoodPiece *from = &wood->pieces[blow->piece];
    Vec3 reached[WOOD_BLOW_PLACES + WOOD_SWEPT_PLACES];
    const int32_t count = blow->count + blow->swept_count;
    for (int32_t i = 0; i < count; i++) {
        const Vec3 at = i < blow->count ? blow->at[i] : blow->swept[i - blow->count];
        reached[i] = wood_to_piece(from, vec3_sub(at, wood->origin));
    }
    const Plane along = { wood_along_piece(from, plane->out),
                          plane->off_m - vec3_dot(plane->out, from->at) };
    return wood_split(from, &(WoodPlane){ along, reached, count }, parts, PARTS_MAX);
}

/* but not what is being cut: the blade still asks for its blocks */
static void wake_near(Wood *wood, Vec3 at, Colliders *colliders) {
    for (int32_t i = 0; i < wood_count(wood); i++) {
        WoodPiece *piece = &wood->pieces[i];
        if (!is_being_cut(wood, i) && !piece->is_fast &&
            vec3_len(vec3_sub(piece->at, at)) < WAKES_M) {
            wood_take_blocks(piece, colliders);
            piece->is_asleep = false;
            piece->still_steps = 0;
        }
    }
}

static bool is_being_cut(const Wood *wood, int32_t piece) {
    bool is = false;
    for (int32_t i = 0; i < WOOD_BLOWS; i++) { /* a blow that ends in this step has 2 steps */
        const WoodBlow *blow = &wood->blows[i];
        is = is || (blow->energy_j > 0 && blow->steps <= 2 && blow->piece == piece);
    }
    return is;
}

/* A prop as it was built becomes one piece that stands fast. Returns its number. */
static int32_t take_prop(Wood *wood, const WoodAround *around, int32_t prop) {
    if (wood->made == 0) {
        const Vec2 middle = around->village->middle_m;
        wood->origin =
            (Vec3){ middle.x, middle.y, terrain_height(around->terrain, middle.x, middle.y) };
    }
    WoodPiece *out = wood_next_place(wood, around->colliders);
    const PlacedProp *placed = &around->village->props[prop];
    const Vec2 at = placed->plot.at_m;
    const float turn = placed->plot.turn_rad;
    VillageFace faces[WOOD_FACES_MAX];
    VillageLook built = { .faces = faces, .room = WOOD_FACES_MAX };
    built.at = (Vec3){ at.x, at.y, terrain_height(around->terrain, at.x, at.y) };
    prop_add_faces(&built, placed, around->terrain);
    *out = (WoodPiece){ .is_fast = true,
                        .prop = prop,
                        .timber = placed->what->timber,
                        .has_flame = built.lamp_count > 0,
                        .face_count = built.face_count,
                        .axes = { { cosf(turn), sinf(turn), 0 },
                                  { -sinf(turn), cosf(turn), 0 },
                                  { 0, 0, 1 } } };
    for (int32_t i = 0; i < built.face_count; i++) {
        out->faces[i] = (FacePart){ .face = faces[i],
                                    .part = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } } };
        for (int32_t k = 0; k < 4; k++) {
            out->faces[i].face.corner[k] = wood_along_piece(out, faces[i].corner[k]);
        }
    }
    out->at = out->foot = vec3_sub(built.at, wood->origin);
    wood_weigh(out);
    for (ColliderId id = placed->first_collider; id < placed->end_collider; id++) {
        out->blocks[out->block_count++] = id;
    }
    wood->props_gone[prop] = true;
    return (int32_t)(out - wood->pieces);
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

/* The cord holds for a moment, at the upper corner next to the post, before it tears. */
static void tug_lantern(WoodPiece *lantern, Vec3 post) {
    Vec3 corner = lantern->at;
    float best_m = INFINITY;
    for (int32_t i = 0; i < lantern->corner_count; i++) {
        const Vec3 at = wood_from_piece(lantern, lantern->corners[i]);
        const float far_m = hypotf(at.x - post.x, at.y - post.y) - (at.z - lantern->at.z);
        if (far_m < best_m) {
            best_m = far_m;
            corner = at;
        }
    }
    push(lantern, corner, (Vec3){ 0, 0, CORD_TUGS_MPS * lantern->mass_kg });
}

WoodPiece *wood_next_place(Wood *wood, Colliders *colliders) {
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

/* The middle of block i of a row from low to high. None reaches out of the row, unless it is one
 * alone and too wide. */
static float block_middle(float low, float high, int32_t i, int32_t count) {
    const float first = low + 0.5f * BLOCK_M, last = high - 0.5f * BLOCK_M;
    return count > 1 ? lerpf(first, last, (float)i / (float)(count - 1)) : 0.5f * (low + high);
}

void wood_lay_blocks(const Wood *wood, WoodPiece *piece, const WoodAround *around) {
    Vec2 low = { INFINITY, INFINITY }, high = { -INFINITY, -INFINITY };
    for (int32_t i = 0; i < piece->corner_count; i++) {
        const Vec3 p = wood_from_piece(piece, piece->corners[i]);
        low = (Vec2){ fminf(low.x, p.x), fminf(low.y, p.y) };
        high = (Vec2){ fmaxf(high.x, p.x), fmaxf(high.y, p.y) };
    }
    const int32_t cols = (int32_t)ceilf((high.x - low.x) / BLOCK_M);
    const int32_t rows = (int32_t)ceilf((high.y - low.y) / BLOCK_M);
    for (int32_t i = 0; i < cols * rows; i++) {
        const Vec2 at = { block_middle(low.x, high.x, i % cols, cols),
                          block_middle(low.y, high.y, i / cols, rows) };
        const float x = wood->origin.x + at.x, y = wood->origin.y + at.y;
        const float foot_m = terrain_height(around->terrain, x, y) - INTO_GROUND_M;
        Shape block = shape_post((Vec3){ x, y, foot_m }, 0.5f * BLOCK_M, 0);
        block.z1 = wood->origin.z + top_round(piece, at);
        add_block(piece, &block, around->colliders);
    }
}

/* the highest place of the piece over a block; -INFINITY when none of it is there */
static float top_round(const WoodPiece *piece, Vec2 middle) {
    float top_m = -INFINITY;
    for (int32_t i = 0; i < LOOKS_IN_BLOCK * LOOKS_IN_BLOCK; i++) {
        const Vec2 share = { ((float)(i % LOOKS_IN_BLOCK) + 0.5f) / LOOKS_IN_BLOCK - 0.5f,
                             ((float)(i / LOOKS_IN_BLOCK) + 0.5f) / LOOKS_IN_BLOCK - 0.5f };
        top_m = fmaxf(top_m, top_over(piece, vec2_add(middle, vec2_scale(share, BLOCK_M))));
    }
    return top_m;
}

/* one without any height is not there */
static void add_block(WoodPiece *piece, const Shape *block, Colliders *colliders) {
    if (block->z1 <= block->z0 || piece->block_count == WOOD_BLOCKS_MAX) {
        return;
    }
    const SurfaceProps surface = surface_of_timber(&piece->timber);
    const ColliderId id = colliders_add(colliders, block, &surface);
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

static bool still_falls(const WoodPiece *piece) {
    return !piece->is_fast && !piece->is_asleep && piece->still_steps < LIES_STEPS;
}

bool wood_falls_near(const Wood *wood, Vec3 at, float far_m) {
    bool any = false;
    for (int32_t i = 0; i < wood_count(wood) && !any; i++) {
        const WoodPiece *piece = &wood->pieces[i];
        const Vec3 off = vec3_sub(vec3_add(wood->origin, piece->at), at);
        any = still_falls(piece) && vec3_len(off) < far_m + piece->reach_m;
    }
    return any;
}

Vec2 wood_way_off(const Wood *wood, Vec3 her, float reach_m) {
    Vec2 way = { 0, 0 };
    float nearest_m = reach_m;
    for (int32_t i = 0; i < wood_count(wood); i++) {
        const WoodPiece *piece = &wood->pieces[i];
        for (int32_t k = 0; k < piece->corner_count && still_falls(piece); k++) {
            const Vec3 at = vec3_add(wood->origin, wood_from_piece(piece, piece->corners[k]));
            const Vec2 off = { her.x - at.x, her.y - at.y };
            const float far_m = vec2_len(off);
            if (far_m < nearest_m && at.z < her.z + HER_HEAD_M) {
                nearest_m = far_m;
                way = vec2_scale(vec2_norm(off), reach_m - far_m);
            }
        }
    }
    return way;
}

bool wood_has_flame(const Wood *wood, int32_t prop) {
    bool any = false;
    for (int32_t i = 0; i < wood_count(wood); i++) {
        any = any || (wood->pieces[i].prop == prop && wood->pieces[i].has_flame &&
                      wood->pieces[i].torn_steps == 0);
    }
    return any;
}

void wood_tell(Wood *wood, const WoodKnock *knock) {
    wood->knocks[wood->knocked++ % WOOD_KNOCKS] = *knock;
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
