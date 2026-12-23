/* hero_form: her shapes, cut once and put on her in every picture. A form is a net of points with
 * normals, surface coordinates and places for its letters, all worked out when it is cut; a picture
 * only moves the points and lets the letters follow them. What is rigid goes with one frame, what
 * bends at a joint lies between two, cloth and fingers bring their points along.
 *
 * Forms are put on in the order they were cut in, all of them, in every picture: so a letter keeps
 * its number and its seed for good, and never jumps. */
#ifndef HERO_FORM_H
#define HERO_FORM_H
#include <stdbool.h>
#include <stdint.h>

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
    float letter; /* the size of its letters against those on her clothes; 0: it has none */
    bool (*has_letter)(Vec2 place); /* NULL: everywhere */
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
void forms_finish(void);
int32_t form_count(void);

/* Putting on, for one picture. */
typedef struct {
    SolidMesh *mesh;
    Vec3 origin;
    int32_t next;         /* the form whose turn it is */
    int32_t first_vertex; /* of all, in the mesh */
    int32_t unseen;       /* a form without letters in this picture, -1: none */
} FormFitting;
FormFitting forms_begin(SolidMesh *mesh, Vec3 origin);
void form_put(FormFitting *fit, const FormFrame *frame);
void form_put_between(FormFitting *fit, const FormFrame *a, const FormFrame *b);
/* cols * rows places in the world */
void form_put_points(FormFitting *fit, const Vec3 *points);
/* out of sight: all of it at one place, without letters */
void form_put_nothing(FormFitting *fit, Vec3 at);
/* after the last form: the triangles and the letters */
void forms_end(FormFitting *fit);

/* where a point of the standing figure is now */
static inline Vec3 form_frame_point(const FormFrame *frame, Vec3 stand) {
    return vec3_add(frame->at, body_axes_vector(&frame->axes, vec3_sub(stand, frame->stand)));
}
#endif
