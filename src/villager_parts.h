/* villager_parts: what villager_mesh.c and villager_things.c share: a figure that is being put
 * together, and the forms it is made of. Only for them. */
#ifndef VILLAGER_PARTS_H
#define VILLAGER_PARTS_H
#include "hero_body.h"
#include "villager_mesh.h"

#define FIRST_PART 100 /* hers end before that */
#define PARTS_EACH 24
#define ROWS_MAX 12
#define COLS_MAX 16
#define ROUND_BOTH                                                                 \
    0.71f /* of the way between the legs: an oval that has both in it, also aslant \
           */

typedef struct {
    SolidMesh *mesh;
    const Villager *v;
    BodyPose pose;
    Vec3 origin, fwd, left; /* level */
    float size;             /* times hers */
    int32_t part;
} Figure;

typedef struct { /* one ring of a pipe: where, half its size, and the way round it at rest */
    Vec3 middle;
    Vec2 half_m;
    float round_m;
} Hoop;

typedef struct {
    int32_t rows, cols;
    FolkStuff stuff;
    float long_m; /* at rest */
    Vec3 side;    /* column 0 is on this side; the front is a quarter further */
    float from;   /* MeshVertex.place.y begins here */
} Pipe;

void figure_add_pipe(Figure *f, const Pipe *pipe, const Hoop *hoops);
void figure_add_rod(Figure *f, Vec3 from, Vec3 to, Vec2 radius_m, FolkStuff stuff);
Vec3 figure_on_chest(const Figure *f, Vec3 at); /* forward, left and up from the neck */
Vec3 figure_from_head(const Figure *f, Vec3 at);

void figure_add_hat(Figure *f);
void figure_add_pack(Figure *f);
void figure_add_cape(Figure *f); /* of straw, against the rain */
void figure_add_broom(Figure *f, float alpha);
void figure_add_pole(Figure *f, float alpha);
void figure_add_pail(Figure *f, float alpha);
#endif
