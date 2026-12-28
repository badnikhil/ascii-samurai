#include "wood.h"
#include "wood_lantern.h"

#include <math.h>

#include "fnv.h"
#include "village_faces.h"

#define PARTS_MAX 6       /* of one cut */
#define PUSHED 0.5f       /* the drag of the blade on each of the two sides of its way */
#define WAKES_M 2.5f      /* what lies so near to a cut may have leant on it */
#define CORD_TUGS_MPS 0.45f /* TASTE: so that a lantern falls on an edge */
#define HER_HEAD_M 1.6f
#define GROOVE_M 0.02f
#define GROOVE_HOLDS_M 0.12f /* less of it slips out; estimated */
#define LIES_STEPS 10 /* it has not moved for so long: soon it sleeps */
/* TASTE: some twenty times what the push of the blade does to so heavy a thing, to be seen */
#define SHAKES_PER_J 0.04f /* rad/s */

static void feel_blade(Wood *wood, const WoodAround *around);
static int32_t prop_of(const Wood *wood, const Village *village, ColliderId id);
static int32_t piece_of(const Wood *wood, ColliderId id);
static bool goes_on(const WoodBlow *blow);
static Vec3 first_place(const WoodAround *around, const BladeThrough *cut);
static void note_swept(WoodBlow *blow, const BladeLine *blade);
static void end_blow(Wood *wood, WoodBlow *blow, const WoodAround *around);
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

void wood_step(Wood *wood, const WoodAround *around, float dt_s) {
    wood->is_struck = false;
    if (around->strike) {
        feel_blade(wood, around);
    }
    if (around->cut && around->cut->count > 0) {
        wood_log_feel_blade(wood, around);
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
        for (int32_t i = 0; i < wood_count(wood); i++) {
            wood_lantern_swing(&wood->pieces[i]);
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
            prop >= 0 ? wood_take_prop(wood, around, prop) : piece_of(wood, cut->collider);
        if (piece >= 0 && wood_is_trunk(&wood->pieces[piece])) {
            continue; /* wood_log.c */
        }
        if (piece < 0) {
            if (wood_tree_feel_blade(wood, around, cut)) {
                wood->is_struck = true;
                bites_j += cut->energy_j;
            }
            continue;
        }
        WoodBlow *blow = wood_blow_through(wood, piece);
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

WoodBlow *wood_blow_through(Wood *wood, int32_t piece) {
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
    WoodPiece parts[PARTS_MAX];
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
    const WoodShove shove = wood_shove_by(blow->blade_mps, middle, blow->energy_j);
    blow->stays = wood_leave_parts(wood, blow->piece, parts, count, &shove, around);
}

/* A force that does the work E at the speed v leaves the push E / v. */
WoodShove wood_shove_by(Vec3 blade_mps, Vec3 at, float energy_j) {
    const float per_mps2 = 1 / fmaxf(vec3_dot(blade_mps, blade_mps), 1);
    return (WoodShove){ at, vec3_scale(blade_mps, PUSHED * energy_j * per_mps2) };
}

bool wood_leave_parts(Wood *wood, int32_t number, WoodPiece *parts, int32_t count,
                      const WoodShove *shove, const WoodAround *around) {
    WoodPiece from = wood->pieces[number];
    bool stays = false;
    if (from.prop != WOOD_NO_PROP) {
        wood->props_cut[from.prop] = true;
    }
    wake_near(wood, shove->at, around->colliders);
    for (int32_t i = 0; i < count; i++) {
        parts[i].is_fast = from.is_fast && is_held(wood, &parts[i], around->terrain);
        if (parts[i].is_fast) {
            stays = true;
            parts[i].tilts = from.tilts;
            parts[i].tilt_rate = from.tilt_rate;
            parts[i].foot = from.foot;
            wood_stand_blocks(wood, &parts[i], from.blocks, from.block_count, around->colliders);
        } else if (parts[i].is_parted) {
            push(&parts[i], shove->at, shove->push_ns);
        } else if (parts[i].has_flame) {
            tug_lantern(&parts[i], shove->at);
        }
    }
    wood_take_blocks(&from, around->colliders); /* after the new ones are there, see wood_step */
    wood->pieces[number] = parts[0];
    for (int32_t i = 1; i < count; i++) {
        *wood_next_place(wood, around->colliders) = parts[i];
    }
    return stays;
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
    return wood_split(from, &(WoodPlane){ along, reached, count, 0 }, parts, PARTS_MAX);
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

int32_t wood_take_prop(Wood *wood, const WoodAround *around, int32_t prop) {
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

void wood_stand_door(Wood *wood, const VillageLook *built, Timber timber, int32_t door, Vec3 along,
                     Colliders *colliders) {
    wood_count_from(wood, built->at);
    WoodPiece *out = wood_next_place(wood, colliders);
    *out = (WoodPiece){ .is_fast = true,
                        .prop = WOOD_NO_PROP,
                        .door = door,
                        .timber = timber,
                        .face_count = built->face_count,
                        .axes = { along, { -along.y, along.x, 0 }, { 0, 0, 1 } } };
    for (int32_t i = 0; i < built->face_count; i++) {
        out->faces[i] = (FacePart){ .face = built->faces[i],
                                    .part = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } } };
        for (int32_t k = 0; k < 4; k++) {
            out->faces[i].face.corner[k] = wood_along_piece(out, built->faces[i].corner[k]);
        }
    }
    out->at = vec3_sub(built->at, wood->origin);
    out->foot = (Vec3){ out->at.x, out->at.y, out->at.z - HOUSE_DOOR_UP_M };
    wood_weigh(out);
    out->was_at = out->at;
    out->was_axes = out->axes;
}

bool wood_door_is_there(const Wood *wood, int32_t door, Vec3 at) {
    bool is_there = false;
    for (int32_t i = 0; i < wood_count(wood) && !is_there; i++) {
        const WoodPiece *piece = &wood->pieces[i];
        const Vec3 p = wood_to_piece(piece, vec3_sub(at, wood->origin));
        for (int32_t k = 0; k < piece->face_count && piece->door == door && piece->is_fast; k++) {
            const FacePart *part = &piece->faces[k];
            if (part->face.stuff != FACE_SHOJI) {
                continue;
            }
            static const int32_t ROUND[5] = { 0, 1, 3, 2, 0 };
            int32_t left_of = 0, right_of = 0;
            for (int32_t n = 0; n < 4; n++) {
                const Vec3 a = face_part_corner(part, ROUND[n]);
                const Vec3 b = face_part_corner(part, ROUND[n + 1]);
                const float side = (b.x - a.x) * (p.z - a.z) - (b.z - a.z) * (p.x - a.x);
                left_of += side > 0;
                right_of += side < 0;
            }
            is_there = is_there || left_of == 0 || right_of == 0;
        }
    }
    return is_there;
}

void wood_char_door(Wood *wood, int32_t door, float black) {
    for (int32_t i = 0; i < wood_count(wood); i++) {
        WoodFire *fire = &wood->pieces[i].fire;
        if (wood->pieces[i].door == door && fire->charred < black) {
            fire->charred = black;
            fire->up_m = 2 * HOUSE_DOOR_UP_M;
        }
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

/* A part of a paper door is held as long as enough of it is in the groove above or below. */
static bool is_in_groove(const WoodPiece *piece) {
    float low[2] = { INFINITY, INFINITY }, high[2] = { -INFINITY, -INFINITY };
    for (int32_t i = 0; i < piece->corner_count; i++) {
        const Vec3 at = wood_from_piece(piece, piece->corners[i]);
        const float up_m = at.z - piece->foot.z, along = vec3_dot(at, piece->axes.fwd);
        const int32_t groove = up_m < GROOVE_M ? 0 : up_m > HOUSE_DOOR_UP_M - GROOVE_M ? 1 : -1;
        if (groove >= 0) {
            low[groove] = fminf(low[groove], along);
            high[groove] = fmaxf(high[groove], along);
        }
    }
    return fmaxf(high[0] - low[0], high[1] - low[1]) > GROOVE_HOLDS_M;
}

static bool is_held(const Wood *wood, const WoodPiece *piece, const Terrain *terrain) {
    if (piece->door > 0) {
        return is_in_groove(piece);
    }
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
    for (int32_t i = 0; i < wood_count(wood); i++) {
        if (wood->pieces[i].face_count == 0) { /* it crumbled away */
            return &wood->pieces[i];
        }
    }
    WoodPiece *place = &wood->pieces[wood->made++ % WOOD_PIECES_MAX];
    wood_take_blocks(place, colliders);
    return place;
}

WoodPiece *wood_drop(Wood *wood, const VillageLook *built, Timber timber, Colliders *colliders) {
    wood_count_from(wood, built->at);
    WoodPiece *piece = wood_next_place(wood, colliders);
    *piece = (WoodPiece){ .prop = WOOD_NO_PROP,
                          .timber = timber,
                          .face_count = built->face_count,
                          .at = vec3_sub(built->at, wood->origin),
                          .axes = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } } };
    for (int32_t i = 0; i < built->face_count; i++) {
        piece->faces[i] = (FacePart){ .face = built->faces[i],
                                      .part = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } } };
    }
    wood_weigh(piece);
    piece->was_at = piece->at;
    piece->was_axes = piece->axes;
    return piece;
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
        if (piece->tree.is_there && still_falls(piece)) {
            way = vec2_add(way, wood_tree_way_off(wood, piece, her));
        }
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
        if (piece->fire.burnt > 0) {
            hash = fnv1a_bytes(hash, &piece->fire.burnt, sizeof piece->fire.burnt);
        }
    }
    return hash;
}
