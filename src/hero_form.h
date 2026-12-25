/* hero_form: her shapes, cut once and put on her in every picture. A form is a net of points with
 * normals, surface coordinates and the weave that its letters are laid by (her.glsl), all worked
 * out when it is cut; a picture only moves the points, and the letters stay where they are. What is
 * rigid goes with one frame, what bends at a joint lies between two, cloth and fingers bring their
 * points along.
 *
 * Forms are put on in the order they were cut in, all of them, in every picture: so a form
 * keeps its number (MeshVertex.part) for good, and with it the signs on it. */
#ifndef HERO_FORM_H
#define HERO_FORM_H
#include <stdbool.h>
#include <stdint.h>

#include "mat4.h"
#include "skeleton.h"
#include "solid_mesh.h"

#define FORM_POINTS_MAX 4096 /* of one form */

typedef struct { /* a part of her body: `stand` of the standing figure is at `at` now */
    Vec3 at;
    BodyAxes axes;
    Vec3 stand;
} FormFrame;

typedef struct {
    int32_t cols, rows; /* seen from outside, columns go to the right and rows go down */
    bool closed;        /* the last column is joined to the first */
    uint8_t stuff;
} FormCut;

/* Cutting: once, at the first picture. */
bool forms_are_cut(void);
/* The points as (forward, left, up) of the standing figure. For a form of cloth they are only the
 * pattern that its letters are counted by. */
void form_cut(const FormCut *cut, const Vec3 *points);
/* the last one lies between two frames: for each point 0 all with the first .. 1 all with the other
 */
void form_set_shares(const float *shares);
/* Surface coordinates of the last one in place of those that count columns and rows. A closed form
 * needs them for one column more: at its seam the first one comes again, with other coordinates. */
void form_set_places(const Vec2 *places);
/* Where each point of the last one lies in the cloth, in place of what its own net would say: see
 * MeshVertex.weave. As many as form_set_places. Forms cut out of one cloth go on in each other. */
void form_set_weave(const Vec3 *weave);
/* Seen from afar only every so many columns and rows of the last one have triangles. Where one net
 * holds many strands, `strand_rows` are the rows of one: its ends stay; else all of its rows. */
void form_set_far(int32_t every_col, int32_t every_row, int32_t strand_rows);
void forms_finish(void);
int32_t form_count(void);
/* the triangles of all of them, as cut or as seen from afar */
const uint32_t *forms_indices(bool is_far, int32_t *out_count);

/* What carries her forms on the card: a point p of one that is rigid is at x * p.x + y * p.y +
 * z * p.z + at. Two for each, the second one for its share between two frames. */
#define FORMS_MAX 112
typedef struct {
    Vec4 x, y, z, at;
} FormBone;
typedef struct {
    FormBone of[FORMS_MAX + 1]
               [2]; /* by MeshVertex.part; those that bring their points stand still */
    int32_t moving_first, moving_end; /* the vertices that are new in each picture */
} FormBones;

/* Putting on, for one picture. */
typedef struct {
    SolidMesh *mesh;
    Vec3 origin;
    int32_t next;         /* the form whose turn it is */
    int32_t first_vertex; /* of all, in the mesh */
    FormBones *bones;     /* or NULL */
    bool by_points;       /* from here on the points are worked out in spite of them */
} FormFitting;
/* Without `bones` every point is worked out and added to the mesh. With them the mesh holds her
 * forms as they were cut, without triangles; only what bends freely is written anew. */
FormFitting forms_begin(SolidMesh *mesh, Vec3 origin, FormBones *bones);
void form_put(FormFitting *fit, const FormFrame *frame);
void form_put_between(FormFitting *fit, const FormFrame *a, const FormFrame *b);
/* cols * rows places in the world */
void form_put_points(FormFitting *fit, const Vec3 *points);
/* out of sight: all of it at one place */
void form_put_nothing(FormFitting *fit, Vec3 at);
/* after the last form: the triangles */
void forms_end(FormFitting *fit);

/* Where the bones carry a vertex, from the origin: what carried() and turned() in common.glsl do.
 * `is_place` 1: `v` is a place, 0: a direction. */
static inline Vec3 form_carried(const FormBones *bones, const MeshVertex *vertex, Vec3 v,
                                float is_place) {
    Vec3 to[2];
    for (int32_t i = 0; i < 2; i++) {
        const FormBone *b = &bones->of[vertex->part][i];
        to[i] = (Vec3){ b->x.x * v.x + b->y.x * v.y + b->z.x * v.z + b->at.x * is_place,
                        b->x.y * v.x + b->y.y * v.y + b->z.y * v.z + b->at.y * is_place,
                        b->x.z * v.x + b->y.z * v.y + b->z.z * v.z + b->at.z * is_place };
    }
    return vec3_lerp(to[0], to[1], (float)vertex->share / 255);
}

/* where a point of the standing figure is now */
static inline Vec3 form_frame_point(const FormFrame *frame, Vec3 stand) {
    return vec3_add(frame->at, body_axes_vector(&frame->axes, vec3_sub(stand, frame->stand)));
}
#endif
