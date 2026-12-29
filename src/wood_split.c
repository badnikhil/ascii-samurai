/* A piece of wood and a plane: which boards and beams the plane parts, what still holds together,
 * and the fresh faces where the blade went. */
#include <math.h>
#include <string.h>

#include "hash.h"
#include "village_faces.h"
#include "wood.h"

#define STRAW_KG_PER_M3 80.0f /* a bundle of it */
#define SOLIDS_MAX 48
#define JOINTS_M 0.025f   /* so near to each other they are nailed or glued together */
#define BREAKS_M 0.42f   /* so far beyond the blade the rest of a board breaks along with it */
#define ON_PLANE_M 1e-4f
#define LEAST_KG 0.03f   /* a chip: not worth a piece */
#define SAME_CORNER_M 2e-3f
#define RING_MAX 24
#define ALONG_EDGE_M 0.12f

typedef struct { /* a board or a beam, or what is on one side of the cut of it */
    uint8_t solid;
    float side; /* 1 over the plane, -1 under it, 0 it goes through but the blade did not */
    bool is_parted;
    Vec3 low, high;
    int32_t group; /* parts that hold together have the same */
} Part;

typedef struct { /* corners round a flat convex shape */
    Vec3 at[RING_MAX];
    int32_t count;
} Ring;

static int32_t find_parts(const WoodPiece *from, const WoodPlane *cut, Part *parts);
static bool is_reached(const Ring *section, const WoodPlane *cut);
static void box_of(const WoodPiece *from, const Plane *plane, Part *part);
static void join_parts(Part *parts, int32_t count);
static void add_part(WoodPiece *to, const WoodPiece *from, const Plane *plane, const Part *part);
static Ring ring_of(const FacePart *of);
static Ring clip(const Ring *ring, const Plane *plane, float side);
static Ring section_of(const WoodPiece *from, const Plane *plane, uint8_t solid);
static void put_in_order(Ring *ring, Vec3 out);
static void add_ring(WoodPiece *to, const VillageFace *face, const Ring *ring);
static void add_fresh_face(WoodPiece *to, const Ring *section, Vec3 out, VillageFace face);
static uint8_t stuff_inside(const WoodPiece *from, uint8_t solid);
static Vec3 out_of(const VillageFace *face);
static void add_side(WoodPiece *piece, const VillageFace *face, const Ring *ring);
static WoodBoard *board_of(WoodPiece *piece, uint8_t solid);
static void add_corner(WoodPiece *piece, Vec3 at);
static void add_edge(WoodPiece *piece, Vec3 from, Vec3 to);
static bool is_among(const Vec3 *places, int32_t count, Vec3 at);

int32_t wood_split(const WoodPiece *from, const WoodPlane *cut, WoodPiece *out, int32_t max) {
    Part parts[2 * SOLIDS_MAX];
    const int32_t count = find_parts(from, cut, parts);
    join_parts(parts, count);
    int32_t made = 0;
    const bool is_tree = from->tree.is_there;
    for (int32_t group = 0; group < count && made < max; group++) {
        WoodPiece *piece = &out[made];
        *piece = (WoodPiece){
            .at = from->at, .axes = from->axes, .prop = from->prop, .timber = from->timber,
            .door = from->door, .foot = from->foot
        };
        for (int32_t i = 0; i < count; i++) {
            if (parts[i].group == group) {
                add_part(piece, from, &cut->plane, &parts[i]);
                if (is_tree && !piece->tree.is_there && parts[i].side != 0) {
                    felled_part(&piece->tree, &from->tree, &cut->plane, parts[i].side);
                }
            }
        }
        wood_weigh(piece);
        made += piece->mass_kg > LEAST_KG;
    }
    return made;
}

static int32_t find_parts(const WoodPiece *from, const WoodPlane *cut, Part *parts) {
    int32_t count = 0;
    bool is_known[UINT8_MAX + 1] = { false };
    for (int32_t i = 0; i < from->face_count && count < 2 * SOLIDS_MAX - 1; i++) {
        const uint8_t solid = from->faces[i].face.solid;
        if (is_known[solid] || solid == SOLID_CORD) {
            continue;
        }
        is_known[solid] = true;
        const Ring section = section_of(from, &cut->plane, solid);
        const bool is_crossed = section.count > (solid == 0 ? 1 : 2);
        if (is_crossed && is_reached(&section, cut)) {
            for (int32_t side = -1; side <= 1; side += 2) {
                parts[count] = (Part){ .solid = solid, .side = (float)side, .is_parted = true };
                box_of(from, &cut->plane, &parts[count++]);
            }
        } else {
            Part whole = { .solid = solid };
            box_of(from, &cut->plane, &whole);
            const Vec3 middle = vec3_lerp(whole.low, whole.high, 0.5f);
            whole.side = is_crossed ? 0 : copysignf(1, plane_over(&cut->plane, middle));
            parts[count++] = whole;
        }
    }
    return count;
}

/* the blade came by everywhere near the place where the plane goes through this board */
static bool is_reached(const Ring *section, const WoodPlane *cut) {
    bool all = true;
    for (int32_t i = 0; i < section->count && all; i++) {
        float nearest_m = INFINITY;
        for (int32_t k = 0; k < cut->count; k++) {
            nearest_m = fminf(nearest_m, vec3_len(vec3_sub(section->at[i], cut->reached[k])));
        }
        all = nearest_m < (cut->breaks_m > 0 ? cut->breaks_m : BREAKS_M);
    }
    return all;
}

static void grow_box(Vec3 *low, Vec3 *high, Vec3 p) {
    *low = (Vec3){ fminf(low->x, p.x), fminf(low->y, p.y), fminf(low->z, p.z) };
    *high = (Vec3){ fmaxf(high->x, p.x), fmaxf(high->y, p.y), fmaxf(high->z, p.z) };
}

static void box_of(const WoodPiece *from, const Plane *plane, Part *part) {
    part->low = (Vec3){ INFINITY, INFINITY, INFINITY };
    part->high = (Vec3){ -INFINITY, -INFINITY, -INFINITY };
    for (int32_t i = 0; i < from->face_count; i++) {
        if (from->faces[i].face.solid != part->solid) {
            continue;
        }
        const Ring whole = ring_of(&from->faces[i]);
        const Ring ring = part->side == 0 ? whole : clip(&whole, plane, part->side);
        for (int32_t k = 0; k < ring.count; k++) {
            const Vec3 p = ring.at[k];
            grow_box(&part->low, &part->high, p);
        }
    }
}

static bool hold_together(const Part *a, const Part *b) {
    return a->side * b->side >= 0 && a->low.x < b->high.x + JOINTS_M &&
           b->low.x < a->high.x + JOINTS_M && a->low.y < b->high.y + JOINTS_M &&
           b->low.y < a->high.y + JOINTS_M && a->low.z < b->high.z + JOINTS_M &&
           b->low.z < a->high.z + JOINTS_M;
}

static void join_parts(Part *parts, int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        parts[i].group = i;
    }
    for (int32_t i = 0; i < count; i++) {
        for (int32_t k = 0; k < i; k++) {
            const int32_t old = parts[i].group, joined = parts[k].group;
            if (old == joined || !hold_together(&parts[i], &parts[k])) {
                continue;
            }
            for (int32_t n = 0; n < count; n++) {
                parts[n].group = parts[n].group == old ? joined : parts[n].group;
            }
        }
    }
}

static void add_part(WoodPiece *to, const WoodPiece *from, const Plane *plane, const Part *part) {
    const bool is_parted = part->is_parted;
    to->is_parted = to->is_parted || is_parted;
    to->fire = from->fire;
    for (int32_t i = 0; i < from->face_count; i++) {
        const VillageFace *face = &from->faces[i].face;
        const bool runs_out = face->stuff == FACE_DARK; /* the water in a bucket */
        if (face->solid == part->solid && !runs_out) {
            const Ring whole = ring_of(&from->faces[i]);
            const Ring ring = is_parted ? clip(&whole, plane, part->side) : whole;
            add_ring(to, face, &ring);
            /* it goes with its paper, and out when the blade goes through that */
            to->has_flame |= from->has_flame && face->stuff == FACE_LANTERN && !is_parted;
        }
    }
    if (is_parted && part->solid != 0) {
        const Ring section = section_of(from, plane, part->solid);
        const uint8_t stuff = stuff_inside(from, part->solid);
        add_fresh_face(to, &section, vec3_scale(plane->out, -part->side),
                       (VillageFace){ .stuff = stuff, .solid = part->solid });
    }
}

static Ring ring_of(const FacePart *of) {
    return (Ring){ { face_part_corner(of, 0), face_part_corner(of, 1), face_part_corner(of, 3),
                     face_part_corner(of, 2) },
                   4 };
}

/* what is on that side of the plane */
static Ring clip(const Ring *ring, const Plane *plane, float side) {
    Ring left = { .count = 0 };
    for (int32_t i = 0; i < ring->count; i++) {
        const Vec3 a = ring->at[i], b = ring->at[(i + 1) % ring->count];
        const float over_a = side * plane_over(plane, a), over_b = side * plane_over(plane, b);
        if (over_a >= 0 && left.count < RING_MAX) {
            left.at[left.count++] = a;
        }
        if (over_a * over_b < 0 && left.count < RING_MAX) {
            left.at[left.count++] = vec3_lerp(a, b, over_a / (over_a - over_b));
        }
    }
    return left;
}

/* where the plane goes through a board or beam */
static Ring section_of(const WoodPiece *from, const Plane *plane, uint8_t solid) {
    Ring section = { .count = 0 };
    for (int32_t i = 0; i < from->face_count; i++) {
        if (from->faces[i].face.solid != solid) {
            continue;
        }
        const Ring ring = ring_of(&from->faces[i]);
        for (int32_t k = 0; k < 4 && section.count < RING_MAX; k++) {
            const Vec3 a = ring.at[k], b = ring.at[(k + 1) % 4];
            const float over_a = plane_over(plane, a), over_b = plane_over(plane, b);
            if (over_a * over_b < 0 && fabsf(over_a - over_b) > ON_PLANE_M) {
                section.at[section.count++] = vec3_lerp(a, b, over_a / (over_a - over_b));
            }
        }
    }
    put_in_order(&section, plane->out);
    return section;
}

/* round their middle, each once: two faces meet at every one of them */
static void put_in_order(Ring *ring, Vec3 out) {
    Vec3 middle = { 0, 0, 0 };
    for (int32_t i = 0; i < ring->count; i++) {
        middle = vec3_add(middle, vec3_scale(ring->at[i], 1 / (float)ring->count));
    }
    const Vec3 hint = fabsf(out.z) > 0.9f ? (Vec3){ 1, 0, 0 } : (Vec3){ 0, 0, 1 };
    const Vec3 across = vec3_norm(vec3_cross(hint, out)), up = vec3_cross(out, across);
    float turn[RING_MAX];
    int32_t count = 0;
    for (int32_t i = 0; i < ring->count; i++) {
        const Vec3 at = ring->at[i], off = vec3_sub(at, middle);
        const float angle = atan2f(vec3_dot(off, up), vec3_dot(off, across));
        bool is_new = true;
        for (int32_t k = 0; k < count; k++) {
            is_new = is_new && vec3_len(vec3_sub(ring->at[k], at)) > ON_PLANE_M;
        }
        if (!is_new) {
            continue;
        }
        int32_t place = count++;
        for (; place > 0 && turn[place - 1] > angle; place--) {
            turn[place] = turn[place - 1];
            ring->at[place] = ring->at[place - 1];
        }
        turn[place] = angle;
        ring->at[place] = at;
    }
    ring->count = count;
}

/* the share across and down a face at which face_part_corner gives this place on it */
static Vec2 part_at(const VillageFace *face, Vec3 at) {
    const Vec3 *c = face->corner;
    const Vec3 above = vec3_sub(c[1], c[0]), below = vec3_sub(c[3], c[2]);
    const Vec3 across = vec3_norm(vec3_add(above, below)), left = vec3_sub(c[2], c[0]);
    const Vec3 down = vec3_sub(left, vec3_scale(across, vec3_dot(left, across)));
    const float y = vec3_dot(vec3_sub(at, c[0]), down) / vec3_dot(down, down);
    const float wide_m = lerpf(vec3_len(above), vec3_len(below), y);
    const Vec3 from_left = vec3_sub(at, vec3_lerp(c[0], c[2], y));
    return (Vec2){ wide_m > 0 ? vec3_dot(from_left, across) / wide_m : 0, y };
}

/* the shape as faces of four corners each; a last one of three has two in one place */
static void add_ring(WoodPiece *to, const VillageFace *face, const Ring *ring) {
    Vec2 part[RING_MAX];
    for (int32_t i = 0; i < ring->count; i++) {
        part[i] = part_at(face, ring->at[i]);
    }
    for (int32_t i = 1; i + 1 < ring->count && to->face_count < WOOD_FACES_MAX; i += 2) {
        const Vec2 last = part[i + 2 < ring->count ? i + 2 : i + 1];
        to->faces[to->face_count++] =
            (FacePart){ .face = *face, .part = { part[0], part[i], last, part[i + 1] } };
    }
}

/* `face`: its stuff and its solid; the rest comes from the section */
static void add_fresh_face(WoodPiece *to, const Ring *section, Vec3 out, VillageFace face) {
    const Vec3 hint = fabsf(out.z) > 0.9f ? (Vec3){ 0, 1, 0 } : (Vec3){ 0, 0, 1 };
    const Vec3 across = vec3_norm(vec3_cross(hint, out)), down = vec3_cross(across, out);
    float low_x = INFINITY, high_x = -INFINITY, low_y = INFINITY, high_y = -INFINITY;
    for (int32_t i = 0; i < section->count; i++) {
        const float x = vec3_dot(section->at[i], across), y = vec3_dot(section->at[i], down);
        low_x = fminf(low_x, x);
        high_x = fmaxf(high_x, x);
        low_y = fminf(low_y, y);
        high_y = fmaxf(high_y, y);
    }
    const Vec3 on_plane = vec3_scale(out, vec3_dot(section->at[0], out));
    face.seed = hash2_u32(to->face_count, face.solid, FACE_FRESH);
    for (int32_t i = 0; i < 4; i++) {
        const float x = i & 1 ? high_x : low_x, y = i & 2 ? high_y : low_y;
        face.corner[i] =
            vec3_add(on_plane, vec3_add(vec3_scale(across, x), vec3_scale(down, y)));
    }
    face_count_letters(&face);
    add_ring(to, &face, section);
}

/* straw is straw all through, and stone stone; everything else is wood */
static uint8_t stuff_inside(const WoodPiece *from, uint8_t solid) {
    uint8_t stuff = FACE_FRESH;
    for (int32_t i = 0; i < from->face_count; i++) {
        const VillageFace *face = &from->faces[i].face;
        const bool is_same = face->stuff == FACE_THATCH_END || face->stuff == FACE_STONE;
        stuff = face->solid == solid && is_same ? face->stuff : stuff;
    }
    return stuff;
}

/* unit */
static Vec3 out_of(const VillageFace *face) {
    return vec3_norm(vec3_cross(vec3_sub(face->corner[2], face->corner[0]),
                                vec3_sub(face->corner[1], face->corner[0])));
}

/* The sums over all tetrahedra from the origin to a triangle of the surface: what lies outside
 * counts once for and once against. They are of the mass, for not all of it is as heavy. */
void wood_weigh(WoodPiece *piece) {
    float mass_kg = 0;
    Vec3 middle = { 0, 0, 0 };
    float spread[3][3] = { { 0 } }; /* of x x, x y .. z z over the mass */
    for (int32_t i = 0; i < piece->face_count; i++) {
        if (piece->faces[i].face.solid == 0) {
            continue;
        }
        const Ring ring = ring_of(&piece->faces[i]);
        const Vec3 out = out_of(&piece->faces[i].face);
        const float kg_per_m3 = piece->faces[i].face.stuff == FACE_THATCH_END
                                    ? STRAW_KG_PER_M3
                                    : piece->timber.kg_per_m3;
        for (int32_t k = 1; k < 3; k++) {
            const Vec3 a = ring.at[0], b = ring.at[k], c = ring.at[k + 1];
            const Vec3 area2 = vec3_cross(vec3_sub(b, a), vec3_sub(c, a));
            const float part_kg =
                kg_per_m3 * vec3_dot(a, out) * fabsf(vec3_dot(area2, out)) / 6;
            const Vec3 sum = vec3_add(a, vec3_add(b, c));
            mass_kg += part_kg;
            middle = vec3_add(middle, vec3_scale(sum, part_kg / 4));
            const float all[4][3] = { { a.x, a.y, a.z },
                                      { b.x, b.y, b.z },
                                      { c.x, c.y, c.z },
                                      { sum.x, sum.y, sum.z } };
            for (int32_t n = 0; n < 36; n++) {
                const int32_t row = n / 4 / 3, col = n / 4 % 3;
                spread[row][col] += part_kg / 20 * all[n % 4][row] * all[n % 4][col];
            }
        }
    }
    for (int32_t i = 0; i < piece->tree.bough_count; i++) {
        const FelledBough *bough = &piece->tree.boughs[i];
        const float at[3] = { bough->at.x, bough->at.y, bough->at.z };
        mass_kg += bough->kg;
        middle = vec3_add(middle, vec3_scale(bough->at, bough->kg));
        for (int32_t n = 0; n < 9; n++) {
            spread[n / 3][n % 3] += bough->kg * at[n / 3] * at[n % 3];
        }
    }
    piece->mass_kg = mass_kg;
    if (piece->mass_kg <= LEAST_KG) {
        return;
    }
    middle = vec3_scale(middle, 1 / mass_kg);
    const float m[3] = { middle.x, middle.y, middle.z };
    for (int32_t n = 0; n < 9; n++) {
        spread[n / 3][n % 3] -= mass_kg * m[n / 3] * m[n % 3];
    }
    const float round_all = spread[0][0] + spread[1][1] + spread[2][2];
    Vec3 inertia[3];
    for (int32_t i = 0; i < 3; i++) {
        inertia[i] = (Vec3){ (i == 0 ? round_all : 0) - spread[i][0],
                             (i == 1 ? round_all : 0) - spread[i][1],
                             (i == 2 ? round_all : 0) - spread[i][2] };
    }
    const float per_det = 1 / vec3_dot(inertia[0], vec3_cross(inertia[1], inertia[2]));
    for (int32_t i = 0; i < 3; i++) {
        piece->turns[i] =
            vec3_scale(vec3_cross(inertia[(i + 1) % 3], inertia[(i + 2) % 3]), per_det);
    }
    piece->at = wood_from_piece(piece, middle);
    felled_move_middle(&piece->tree, middle);
    for (int32_t i = 0; i < piece->face_count; i++) {
        VillageFace *face = &piece->faces[i].face;
        for (int32_t k = 0; k < 4; k++) {
            face->corner[k] = vec3_sub(face->corner[k], middle);
        }
        if (face->solid != 0) {
            const Ring ring = ring_of(&piece->faces[i]);
            add_side(piece, face, &ring);
            for (int32_t k = 0; k < 4; k++) {
                add_corner(piece, ring.at[k]);
                add_edge(piece, ring.at[k], ring.at[(k + 1) % 4]);
            }
        }
    }
}

static void add_side(WoodPiece *piece, const VillageFace *face, const Ring *ring) {
    const Vec3 out = out_of(face);
    const Plane plane = { out, vec3_dot(out, face->corner[0]) };
    WoodBoard *board = board_of(piece, face->solid);
    if (!board) {
        return;
    }
    piece->sides[piece->side_count++] = (WoodSide){ plane, face->stuff == FACE_FRESH };
    board->end = piece->side_count;
    for (int32_t i = 0; i < ring->count; i++) {
        grow_box(&board->low, &board->high, ring->at[i]);
    }
}

/* the faces of one board come one after the other; NULL: there is no room for one more */
static WoodBoard *board_of(WoodPiece *piece, uint8_t solid) {
    if (piece->board_count > 0 && piece->boards[piece->board_count - 1].solid == solid) {
        return &piece->boards[piece->board_count - 1];
    }
    if (piece->board_count == WOOD_BOARDS_MAX) {
        return NULL;
    }
    WoodBoard *board = &piece->boards[piece->board_count++];
    *board = (WoodBoard){ .solid = solid,
                          .first = piece->side_count,
                          .low = { INFINITY, INFINITY, INFINITY },
                          .high = { -INFINITY, -INFINITY, -INFINITY } };
    return board;
}

static void add_corner(WoodPiece *piece, Vec3 at) {
    if (piece->corner_count < WOOD_CORNERS_MAX &&
        !is_among(piece->corners, piece->corner_count, at)) {
        piece->corners[piece->corner_count++] = at;
        piece->reach_m = fmaxf(piece->reach_m, vec3_len(at));
    }
}

/* even steps: from either end the places are the same */
static void add_edge(WoodPiece *piece, Vec3 from, Vec3 to) {
    const int32_t parts = (int32_t)(vec3_len(vec3_sub(to, from)) / ALONG_EDGE_M);
    for (int32_t i = 1; i < parts && piece->edge_count < WOOD_EDGES_MAX; i++) {
        const Vec3 at = vec3_lerp(from, to, (float)i / (float)parts);
        if (!is_among(piece->edges, piece->edge_count, at)) {
            piece->edges[piece->edge_count++] = at;
        }
    }
}

static bool is_among(const Vec3 *places, int32_t count, Vec3 at) {
    bool is = false;
    for (int32_t i = 0; i < count && !is; i++) {
        is = vec3_len(vec3_sub(places[i], at)) < SAME_CORNER_M;
    }
    return is;
}
