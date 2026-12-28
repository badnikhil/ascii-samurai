#include "cloth.h"

#include <assert.h>

#include "fnv.h"
#include "physics_constants.h"

/* Pleat on pleat, of a closed piece: a swing hardly feels it, a tremble dies of it. */
#define PLEATS_RUB_MPS2 2.0f
#define BOWL_COEFFICIENT 1.42f /* of half a hollow ball, open to the wind (Hoerner 1965) */
#define STRAND_STRETCH 1.015f  /* hair and silk give more before they tear */
#define SHORTEST_LINK_M 1e-6f  /* two nodes in one place have no direction to be pushed apart */

static void weigh_nodes(Cloth *cloth, const ClothPiece *piece);
static void face_nodes(Cloth *cloth, const ClothPiece *piece);
static Vec3 along_strand(const Cloth *cloth, const ClothPiece *piece, int32_t row);
static Vec3 across_sheet(const Cloth *cloth, const ClothPiece *piece, int32_t col, int32_t row);
static void fall_piece(Cloth *cloth, int32_t index, float dt_s);
static void haul_strand(Cloth *cloth, const ClothPiece *piece);

static inline int32_t node_of(const ClothPiece *piece, int32_t col, int32_t row) {
    return piece->first + col + row * piece->cols;
}

static inline int32_t node_end(const ClothPiece *piece) {
    return node_of(piece, 0, piece->rows);
}

void cloth_add(Cloth *cloth, ClothPiece piece, const Vec3 *open) {
    const int32_t nodes = piece.cols * piece.rows;
    piece.first = cloth->node_count;
    assert(cloth->piece_count < CLOTH_PIECES_MAX && piece.first + nodes <= CLOTH_NODES_MAX);
    for (int32_t i = 0; i < nodes; i++) {
        const int32_t node = piece.first + i;
        cloth->pos[node] = cloth->prev[node] = cloth->held_to[node] = open[i];
        cloth->vel_mps[node] = cloth->air_mps[node] = (Vec3){ 0 };
    }
    cloth->link_count += cloth_links_of(&piece, cloth->pos, cloth->links + cloth->link_count);
    cloth->node_count += nodes;
    cloth->pieces[cloth->piece_count++] = piece;
    weigh_nodes(cloth, &piece);
}

/* a node carries the cloth half way to its neighbours: at an edge only on one side */
static void weigh_nodes(Cloth *cloth, const ClothPiece *piece) {
    for (int32_t node = piece->first; node < node_end(piece); node++) {
        const int32_t col = (node - piece->first) % piece->cols;
        const int32_t row = (node - piece->first) / piece->cols;
        const bool side_edge =
            piece->cols > 1 && !piece->closed && (col == 0 || col == piece->cols - 1);
        const float share = (side_edge ? 0.5f : 1) * (row == piece->rows - 1 ? 0.5f : 1);
        cloth->lightness[node] = row < piece->held_rows ? 0 : 1 / share;
        cloth->open_m2[node] = piece->cols > 1 ? vec3_len(across_sheet(cloth, piece, col, row)) : 0;
        cloth->below_m[node] =
            row > 0 ? vec3_len(vec3_sub(cloth->pos[node], cloth->pos[node - piece->cols])) : 0;
    }
}

void cloth_begin_step(Cloth *cloth) {
    for (int32_t i = 0; i < cloth->node_count; i++) {
        cloth->prev[i] = cloth->pos[i];
    }
    for (int32_t i = 0; i < cloth->piece_count; i++) {
        face_nodes(cloth, &cloth->pieces[i]);
    }
}

/* once a step: how the cloth lies to the wind changes little within one */
static void face_nodes(Cloth *cloth, const ClothPiece *piece) {
    for (int32_t node = piece->first; node < node_end(piece); node++) {
        const int32_t col = (node - piece->first) % piece->cols;
        const int32_t row = (node - piece->first) / piece->cols;
        if (piece->cols == 1) {
            cloth->facing[node] = vec3_norm(along_strand(cloth, piece, row));
            cloth->spread[node] = 1;
            continue;
        }
        const Vec3 square = across_sheet(cloth, piece, col, row);
        cloth->facing[node] = vec3_norm(square);
        cloth->spread[node] = fminf(vec3_len(square) / cloth->open_m2[node], 1);
    }
}

static Vec3 along_strand(const Cloth *cloth, const ClothPiece *piece, int32_t row) {
    const int32_t above = row > 0 ? row - 1 : row;
    const int32_t below = row + 1 < piece->rows ? row + 1 : row;
    return vec3_sub(cloth->pos[node_of(piece, 0, below)], cloth->pos[node_of(piece, 0, above)]);
}

/* As long as the area between the neighbours. Out of a closed piece whose columns go round
 * counter-clockwise, seen from above. */
static Vec3 across_sheet(const Cloth *cloth, const ClothPiece *piece, int32_t col, int32_t row) {
    int32_t back = col > 0 ? col - 1 : col, on = col + 1 < piece->cols ? col + 1 : col;
    if (piece->closed) {
        back = col > 0 ? col - 1 : piece->cols - 1;
        on = col + 1 < piece->cols ? col + 1 : 0;
    }
    const int32_t above = row > 0 ? row - 1 : row;
    const int32_t below = row + 1 < piece->rows ? row + 1 : row;
    const Vec3 *pos = cloth->pos;
    return vec3_cross(vec3_sub(pos[node_of(piece, on, row)], pos[node_of(piece, back, row)]),
                      vec3_sub(pos[node_of(piece, col, above)], pos[node_of(piece, col, below)]));
}

/* Held nodes go their way at an even pace, the others fall freely for the length of a substep. */
void cloth_fall(Cloth *cloth, int32_t substep, float dt_s) {
    const float way = (float)(substep + 1) / CLOTH_SUBSTEPS;
    for (int32_t i = 0; i < cloth->piece_count; i++) {
        const ClothPiece *piece = &cloth->pieces[i];
        for (int32_t node = piece->first; node < node_of(piece, 0, piece->held_rows); node++) {
            cloth->before[node] = cloth->pos[node];
            cloth->pos[node] = vec3_lerp(cloth->prev[node], cloth->held_to[node], way);
            cloth->vel_mps[node] =
                vec3_scale(vec3_sub(cloth->held_to[node], cloth->prev[node]), 1 / dt_s);
        }
        fall_piece(cloth, i, dt_s / CLOTH_SUBSTEPS);
    }
}

/* Only the wind across a strand, or square to a sheet, pushes it. The push grows with the square of
 * that wind; taken with the speed at the end of the substep it can never overshoot. */
static void fall_piece(Cloth *cloth, int32_t index, float dt_s) {
    const ClothPiece *piece = &cloth->pieces[index];
    const Vec3 holder_mps = cloth->vel_mps[piece->first];
    const float settle = fminf(piece->damping_per_s * (1 + cloth->soaked) * dt_s, 1);
    const float drag_m = piece->drag_per_m / (1 + cloth->soaked) * dt_s;
    const float streams_m = piece->streams_per_m / (1 + cloth->soaked) * dt_s;
    const float rubs_mps = piece->closed ? PLEATS_RUB_MPS2 * dt_s : 0;
    const float caught_mps = cloth->caught_mps[index];
    const float inside =
        drag_m * (BOWL_COEFFICIENT / CLOTH_DRAG_COEFFICIENT) * caught_mps * caught_mps;
    const float whole = piece->cols == 1 ? 1 : 0, part = piece->cols == 1 ? -1 : 1;
    for (int32_t i = node_of(piece, 0, piece->held_rows); i < node_end(piece); i++) {
        const Vec3 facing = cloth->facing[i];
        Vec3 vel = cloth->vel_mps[i];
        const Vec3 wind = vec3_sub(cloth->air_mps[i], vel);
        const Vec3 across =
            vec3_add(vec3_scale(wind, whole), vec3_scale(facing, part * vec3_dot(wind, facing)));
        const float push = drag_m * cloth->spread[i] * vec3_len(across);
        vel = vec3_add(vel, vec3_scale(across, push / (1 + push)));
        const Vec3 along = vec3_sub(wind, across);
        const float draws = streams_m * vec3_len(along);
        vel = vec3_add(vel, vec3_scale(along, draws / (1 + draws)));
        vel = vec3_add(vel, vec3_scale(facing, inside * cloth->spread[i]));
        vel = vec3_add(vel, vec3_scale(vec3_sub(holder_mps, vel), settle));
        const Vec3 slides = vec3_sub(vel, holder_mps);
        const float rubbed = rubs_mps / fmaxf(vec3_len(slides), 1e-6f);
        vel = vec3_sub(vel, vec3_scale(slides, fminf(rubbed, 1)));
        vel.z -= GRAVITY_MPS2 * dt_s;
        cloth->vel_mps[i] = vel;
        cloth->before[i] = cloth->pos[i];
        cloth->pos[i] = vec3_add(cloth->pos[i], vec3_scale(vel, dt_s));
    }
}

void cloth_hold_links(Cloth *cloth) {
    for (int32_t i = 0; i < cloth->link_count; i++) {
        const ClothLink link = cloth->links[i];
        const Vec3 apart = vec3_sub(cloth->pos[link.b], cloth->pos[link.a]);
        const float length_sq = vec3_dot(apart, apart);
        const bool is_long = length_sq > link.longest_m * link.longest_m;
        if (!is_long && length_sq >= link.shortest_m * link.shortest_m) {
            continue;
        }
        const float length_m = sqrtf(length_sq + SHORTEST_LINK_M * SHORTEST_LINK_M);
        const float wanted_m = is_long ? link.longest_m : link.shortest_m;
        const float a = cloth->lightness[link.a], b = cloth->lightness[link.b];
        const Vec3 pull = vec3_scale(apart, (length_m - wanted_m) / (length_m * (a + b)));
        cloth->pos[link.a] = vec3_add(cloth->pos[link.a], vec3_scale(pull, a));
        cloth->pos[link.b] = vec3_sub(cloth->pos[link.b], vec3_scale(pull, b));
    }
    for (int32_t i = 0; i < cloth->piece_count; i++) {
        if (cloth->pieces[i].cols == 1) {
            haul_strand(cloth, &cloth->pieces[i]);
        }
    }
}

/* A jerk at one end needs a pass of the links for every node to reach the other end. Until then
 * each node goes after the one above it, as the cars of a train do. */
static void haul_strand(Cloth *cloth, const ClothPiece *piece) {
    for (int32_t node = piece->first + piece->held_rows; node < node_end(piece); node++) {
        const Vec3 off = vec3_sub(cloth->pos[node], cloth->pos[node - 1]);
        const float reach_m = STRAND_STRETCH * cloth->below_m[node];
        const float off_sq = vec3_dot(off, off);
        if (off_sq > reach_m * reach_m) {
            cloth->pos[node] =
                vec3_add(cloth->pos[node - 1], vec3_scale(off, reach_m / sqrtf(off_sq)));
        }
    }
}

void cloth_end_substep(Cloth *cloth, float dt_s) {
    const float per_s = CLOTH_SUBSTEPS / dt_s;
    for (int32_t i = 0; i < cloth->node_count; i++) {
        if (cloth->lightness[i] > 0) {
            cloth->vel_mps[i] = vec3_scale(vec3_sub(cloth->pos[i], cloth->before[i]), per_s);
        }
    }
}

uint32_t cloth_hash(const Cloth *cloth) {
    const size_t nodes = (size_t)cloth->node_count;
    uint32_t h = fnv1a_bytes(FNV1A_OFFSET_BASIS, cloth->pos, nodes * sizeof cloth->pos[0]);
    h = fnv1a_bytes(h, cloth->vel_mps, nodes * sizeof cloth->vel_mps[0]);
    return fnv1a_bytes(h, cloth->prev, nodes * sizeof cloth->prev[0]);
}
