/* look_fall: the waterfall as the 3D picture needs it: the faces of its columns that can be seen,
 * and the ways of the foam on its pool. Worked out once for a fall. Drawing only. */
#ifndef LOOK_FALL_H
#define LOOK_FALL_H
#include "fall_flow.h"
#include "fall_rock.h"
#include "look_land.h"
#include "mat4.h"
#include "waterfall.h"

typedef struct { /* a corner of a face, as the vertex shader reads it */
    Vec3 pos;    /* metres from the lip */
    Vec3 normal;
    Vec2 on;   /* metres across the face and down from its upper edge; on a top: x along the
                * edge, y from the edge inwards */
    Vec2 size; /* of the face; on a top: y is 0 */
    uint32_t bits;
} FallVertex;

#define LOOK_FALL_VERTICES (FALL_COLUMNS_MAX * (FALL_CORNERS * 3 + FALL_CORNERS * 6))

typedef struct {    /* one sign of a fern or of hanging grass, as the vertex shader reads it */
    Vec3 at;        /* its middle, metres from the lip */
    Vec3 along;     /* the way it points, unit */
    Vec2 size;      /* metres, across and along */
    Vec2 sways;     /* how far it is from its root, 0..1, and how bright it is by itself */
    uint32_t glyph; /* code - 32; above 255: a number of its plant */
} FallLeaf;
#define LOOK_FALL_LEAVES 16000

/* On the pool: where foam is that so many moments ago came up at the foot of the fall. */
#define POOL_WAYS 64
#define POOL_MOMENTS 128
#define POOL_MOMENT_S 0.25f
typedef struct {
    Vec2 at;  /* metres from the lip, x east and y north */
    Vec2 mps; /* how fast it goes there */
} PoolMoment;

#define LOOK_FALL_STONES 6

typedef struct {
    FallVertex *rock; /* owned: triangles */
    int32_t rock_count;
    FallLeaf *leaves; /* owned */
    int32_t leaf_count;
    PoolMoment *pool;              /* owned: POOL_WAYS rows of POOL_MOMENTS */
    Vec4 stones[LOOK_FALL_STONES]; /* columns that stand out of the stream: waterfall_local, how
                                    * wide; 0: no more */
    uint32_t made_of;              /* the hash of the rock it was made from */
    bool is_there;
} LookFall;

/* does nothing when it knows this one; without memory (with a message) there is none */
void look_fall_collect(LookFall *out, const Waterfall *fall, const FallRock *rock);
void look_fall_free(LookFall *fall); /* safe on a zeroed one */
/* writes the water of the fall into the map of the land that was just made */
void look_fall_wet_land(LookLand *land, const Waterfall *fall, const Terrain *t);
/* how fast the water of the pool goes at a point of waterfall_local, m/s, local too */
Vec2 look_fall_current(const Waterfall *fall, Vec2 local);
#endif
