/* solid_mesh: triangles with smooth normals, and the letters that sit on them. Every form is a net
 * of points, `across` by `down`: a pipe, an egg, a skirt. mesh_add_net turns one into triangles;
 * mesh_add_letters lays characters on it at places that belong to the surface, so that they move
 * with it. Memory is taken once; what does not fit is left out and counted. */
#ifndef SOLID_MESH_H
#define SOLID_MESH_H
#include <stdbool.h>
#include <stdint.h>

#include "grid.h"
#include "must_check.h"
#include "vec.h"

typedef struct { /* as the vertex shader reads it */
    Vec3 pos;    /* metres from the mesh's origin */
    Vec3 normal; /* unit, outwards */
    Vec2 place;  /* across and down the net, 0..1 */
    uint8_t stuff, spare[3];
} MeshVertex;

typedef struct { /* a letter on a surface, the same */
    Vec3 pos;
    Vec3 normal;
    Vec3 grain;  /* unit: down the net, the way folds and hair run */
    Vec2 half_m; /* of its cell, across and down */
    Vec2 place;
    uint32_t seed;
    uint8_t stuff, spare[3];
} MeshLetter;

#define MESH_KEPT 96 /* nets whose letters keep their number */

typedef struct {
    int32_t cols, rows;
} LetterCount;

typedef struct {
    MeshVertex *vertices;
    uint32_t *indices;
    MeshLetter *letters;
    int32_t vertex_count, index_count, letter_count;
    int32_t vertex_max, index_max, letter_max;
    int32_t left_out; /* nets and letters without room */
    /* Cloth stretches a little all the time. If its letters were counted anew for each picture, all
     * of them would jump whenever the count changes. */
    LetterCount kept[MESH_KEPT];
    float letter_scale; /* mesh_add_letters makes its cells this much larger; 1 from mesh_init */
} SolidMesh;

typedef struct {
    const Vec3 *points; /* [across + down * cols] */
    int32_t cols, rows;
    bool closed; /* the last column is joined to the first */
    uint8_t stuff;
    uint32_t
        seed; /* of its letters; below MESH_KEPT and not 0: the same net again in each picture */
} MeshNet;

#define MESH_NET_POINTS 4096 /* the most a net has */

typedef struct { /* an oval across a pipe: its middle, and half its size along two axes */
    Vec3 middle, right, ahead;
} MeshRing;
#define MESH_RINGS_MAX 40

MUST_CHECK bool mesh_init(SolidMesh *mesh, int32_t vertices, int32_t indices, int32_t letters);
void mesh_shutdown(SolidMesh *mesh);
void mesh_clear(SolidMesh *mesh);
/* The outside is where `down` x `across` points: seen from there the columns go to the right. */
void mesh_add_net(SolidMesh *mesh, const MeshNet *net);
/* Letters as large as asked for (1 = as the nets say), in steps of the square root of two. The step
 * changes only when it is clearly wrong: at a border the letters would jump back and forth. */
void mesh_scale_letters(SolidMesh *mesh, float wanted);
/* one letter for each cell_m * letter_scale of the spread-out net */
void mesh_add_letters(SolidMesh *mesh, const MeshNet *net, Vec2 cell_m);
/* the points of a net round the rings, `cols` to a ring, from the first ring to the last */
void mesh_net_round(const MeshRing *rings, int32_t ring_count, int32_t cols, Vec3 *out_points);
/* the net's surface between its points, u and v 0..1 */
Vec3 mesh_net_at(const MeshNet *net, float u, float v);
#endif
