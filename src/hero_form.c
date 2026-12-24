#include "hero_form.h"

#include <assert.h>
#include <string.h>

#define FORMS_MAX 112
#define POINTS_MAX 44000
#define INDICES_MAX 250000
typedef struct {
    int32_t first, cols,
        rows; /* its points; a closed form has the seam twice: `place` jumps there */
    bool closed, lies_between;
    uint8_t stuff;
} Form;

/* Her forms never change, so there is one set of them for the whole run. */
static struct {
    bool is_cut;
    int32_t form_count, point_count, index_count;
    Form form[FORMS_MAX];
    Vec3 point[POINTS_MAX], normal[POINTS_MAX];
    Vec2 place[POINTS_MAX];
    Vec3 weave[POINTS_MAX]; /* see MeshVertex */
    float share[POINTS_MAX];
    uint32_t index[INDICES_MAX];
} F;

static void cut_indices(const Form *form);
static void normals_of(const Form *form, const Vec3 *points, Vec3 *normals);
static Vec3 normal_at_pole(const Form *form, const Vec3 *points, int32_t col, int32_t row);
static MeshVertex *take_vertices(FormFitting *fit, const Form *form);
static void add_shifted(uint32_t *restrict out, const uint32_t *restrict from, int32_t count,
                        uint32_t shift);
static void weave_of(const Form *form);
static float rows_down(const Form *form, float *out_down_m);
bool forms_are_cut(void) {
    return F.is_cut;
}

int32_t form_count(void) {
    return F.form_count;
}

void form_cut(const FormCut *cut, const Vec3 *points) {
    const int32_t cols = cut->cols + cut->closed, count = cols * cut->rows;
    assert(!F.is_cut && F.form_count < FORMS_MAX && F.point_count + count <= POINTS_MAX);
    assert(count <= FORM_POINTS_MAX);
    Form *form = &F.form[F.form_count++];
    *form = (Form){ F.point_count, cols, cut->rows, cut->closed, false, cut->stuff };
    for (int32_t row = 0; row < cut->rows; row++) {
        for (int32_t col = 0; col < cols; col++) {
            const int32_t at = form->first + col + row * cols;
            F.point[at] = points[col % cut->cols + row * cut->cols];
            F.place[at] =
                (Vec2){ (float)col / (float)(cols - 1), (float)row / (float)(cut->rows - 1) };
        }
    }
    normals_of(form, F.point + form->first, F.normal + form->first);
    F.point_count += count;
    cut_indices(form);
    weave_of(form);
}

/* for the last form, of its points without the second seam */
void form_set_shares(const float *shares) {
    Form *form = &F.form[F.form_count - 1];
    const int32_t given = form->cols - form->closed;
    form->lies_between = true;
    for (int32_t i = 0; i < form->cols * form->rows; i++) {
        F.share[form->first + i] = shares[i % form->cols % given + i / form->cols * given];
    }
}

void form_set_places(const Vec2 *places) {
    const Form *form = &F.form[F.form_count - 1];
    memcpy(F.place + form->first, places, (size_t)(form->cols * form->rows) * sizeof *places);
}

void form_set_weave(const Vec3 *weave) {
    const Form *form = &F.form[F.form_count - 1];
    memcpy(F.weave + form->first, weave, (size_t)(form->cols * form->rows) * sizeof *weave);
}

void forms_finish(void) {
    F.is_cut = true;
}

static void cut_indices(const Form *form) {
    assert(F.index_count + (form->cols - 1) * (form->rows - 1) * 6 <= INDICES_MAX);
    for (int32_t row = 0; row + 1 < form->rows; row++) {
        for (int32_t col = 0; col + 1 < form->cols; col++) {
            const uint32_t a = (uint32_t)(form->first + col + row * form->cols), b = a + 1;
            const uint32_t c = a + (uint32_t)form->cols, d = c + 1;
            const uint32_t two[6] = { a, c, b, b, c, d };
            memcpy(F.index + F.index_count, two, sizeof two);
            F.index_count += 6;
        }
    }
}

/* From the neighbours, outwards, unit. `points` has the seam twice. */
static void normals_of(const Form *form, const Vec3 *points, Vec3 *normals) {
    const int32_t cols = form->cols, last = cols - 1;
    for (int32_t row = 0; row < form->rows; row++) {
        const Vec3 *here = points + row * cols;
        const Vec3 *above = row > 0 ? here - cols : here;
        const Vec3 *below = row < form->rows - 1 ? here + cols : here;
        for (int32_t col = 0; col < cols; col++) {
            const int32_t before = col > 0 ? col - 1 : form->closed ? last - 1 : 0;
            const int32_t after = col < last ? col + 1 : form->closed ? 1 : last;
            const Vec3 across = vec3_sub(here[after], here[before]);
            const Vec3 out = vec3_cross(vec3_sub(below[col], above[col]), across);
            const float len2 = vec3_dot(out, out);
            normals[col + row * cols] = len2 > 1e-18f ? vec3_scale(out, 1 / sqrtf(len2))
                                                      : normal_at_pole(form, points, col, row);
        }
    }
}

/* Where a row is drawn together to one point the next row says which way is across; where a net has
 * no width at all, any unit vector does. */
static Vec3 normal_at_pole(const Form *form, const Vec3 *points, int32_t col, int32_t row) {
    const int32_t cols = form->cols, inner = row < form->rows / 2 ? row + 1 : row - 1;
    const Vec3 *other = points + inner * cols;
    const int32_t before = col > 0 ? col - 1 : form->closed ? cols - 2 : 0;
    const int32_t after = col < cols - 1 ? col + 1 : form->closed ? 1 : cols - 1;
    const Vec3 down = vec3_scale(vec3_sub(other[col], points[col + row * cols]),
                                 row < form->rows / 2 ? 1.0f : -1.0f);
    const Vec3 out = vec3_cross(down, vec3_sub(other[after], other[before]));
    return vec3_dot(out, out) > 0 ? vec3_norm(out) : (Vec3){ 0, 0, 1 };
}

FormFitting forms_begin(SolidMesh *mesh, Vec3 origin) {
    assert(F.is_cut);
    return (FormFitting){ mesh, origin, 0, mesh->vertex_count };
}

void form_put(FormFitting *fit, const FormFrame *frame) {
    form_put_between(fit, frame, frame);
}

void form_put_between(FormFitting *fit, const FormFrame *a, const FormFrame *b) {
    const Form *form = &F.form[fit->next];
    const Vec3 *from = F.point + form->first, *facing = F.normal + form->first;
    MeshVertex *vertex = take_vertices(fit, form);
    if (!vertex) {
        return;
    }
    const FormFrame near = { vec3_sub(a->at, fit->origin), a->axes, a->stand };
    const FormFrame far = { vec3_sub(b->at, fit->origin), b->axes, b->stand };
    const int32_t count = form->cols * form->rows;
    for (int32_t i = 0; i < count; i++) {
        vertex[i].pos = form_frame_point(&near, from[i]);
        vertex[i].normal = body_axes_vector(&near.axes, facing[i]);
    }
    const float *share = F.share + form->first;
    for (int32_t i = 0; i < count && form->lies_between; i++) {
        vertex[i].pos = vec3_lerp(vertex[i].pos, form_frame_point(&far, from[i]), share[i]);
        vertex[i].normal =
            vec3_lerp(vertex[i].normal, body_axes_vector(&far.axes, facing[i]), share[i]);
    }
}

void form_put_points(FormFitting *fit, const Vec3 *given) {
    const Form *form = &F.form[fit->next];
    const int32_t cols = form->cols - form->closed;
    Vec3 points[FORM_POINTS_MAX], normals[FORM_POINTS_MAX];
    for (int32_t row = 0; row < form->rows; row++) {
        memcpy(points + row * form->cols, given + row * cols, (size_t)cols * sizeof *points);
        points[(row + 1) * form->cols - 1] =
            given[form->closed ? row * cols : (row + 1) * cols - 1];
    }
    normals_of(form, points, normals);
    MeshVertex *vertex = take_vertices(fit, form);
    for (int32_t i = 0; vertex && i < form->cols * form->rows; i++) {
        vertex[i].pos = vec3_sub(points[i], fit->origin);
        vertex[i].normal = normals[i];
    }
}

void form_put_nothing(FormFitting *fit, Vec3 at) {
    const Form *form = &F.form[fit->next];
    MeshVertex *vertex = take_vertices(fit, form);
    for (int32_t i = 0; vertex && i < form->cols * form->rows; i++) {
        vertex[i].pos = vec3_sub(at, fit->origin);
        vertex[i].normal = (Vec3){ 0, 0, 1 };
    }
}

/* Room for the next form in the mesh, with all in it that does not move; NULL: there is none. */
static MeshVertex *take_vertices(FormFitting *fit, const Form *form) {
    SolidMesh *mesh = fit->mesh;
    const int32_t count = form->cols * form->rows;
    fit->next++;
    if (mesh->vertex_count + count > mesh->vertex_max) {
        mesh->left_out++;
        return NULL;
    }
    MeshVertex *vertex = mesh->vertices + mesh->vertex_count;
    const uint8_t part = (uint8_t)fit->next; /* counted already */
    const Vec2 *place = F.place + form->first;
    const Vec3 *weave = F.weave + form->first;
    for (int32_t i = 0; i < count; i++) {
        vertex[i].place = place[i];
        vertex[i].weave = weave[i];
        vertex[i].stuff = form->stuff;
        vertex[i].part = part;
        memset(vertex[i].spare, 0, sizeof vertex[i].spare);
    }
    mesh->vertex_count += count;
    return vertex;
}

void forms_end(FormFitting *fit) {
    SolidMesh *mesh = fit->mesh;
    assert(fit->next == F.form_count);
    if (mesh->vertex_count - fit->first_vertex != F.point_count ||
        mesh->index_count + F.index_count > mesh->index_max) {
        mesh->left_out++;
        return;
    }
    add_shifted(mesh->indices + mesh->index_count, F.index, F.index_count,
                (uint32_t)fit->first_vertex);
    mesh->index_count += F.index_count;
}

/* PERF: `restrict` and a count that nothing can change let gcc do four at a time: 95 000 of them
 * took 0.06 ms before and take 0.02. */
static void add_shifted(uint32_t *restrict out, const uint32_t *restrict from, int32_t count,
                        uint32_t shift) {
    for (int32_t i = 0; i < count; i++) {
        out[i] = from[i] + shift;
    }
}

/* Where a point lies in the cloth when that is spread out: the letters are laid by it. */
static void weave_of(const Form *form) {
    float down_m[FORM_POINTS_MAX / 2];
    rows_down(form, down_m);
    for (int32_t row = 0; row < form->rows; row++) {
        const Vec3 *here = F.point + form->first + row * form->cols;
        Vec3 *weave = F.weave + form->first + row * form->cols;
        float right_m = 0;
        for (int32_t col = 0; col < form->cols; col++) {
            right_m += col > 0 ? vec3_len(vec3_sub(here[col], here[col - 1])) : 0;
            weave[col] = (Vec3){ right_m, down_m[row], 0 };
        }
        for (int32_t col = 0; col < form->cols; col++) {
            weave[col].z = right_m;
            weave[col].x =
                right_m > 0 ? weave[col].x / right_m : (float)col / (float)(form->cols - 1);
        }
    }
}

/* how far down each row of points lies, over the longest way there is; returns the whole length */
static float rows_down(const Form *form, float *out_down_m) {
    const Vec3 *points = F.point + form->first;
    out_down_m[0] = 0;
    for (int32_t row = 1; row < form->rows; row++) {
        float longest_m = 0;
        for (int32_t col = 0; col < form->cols; col++) {
            const Vec3 *here = points + col + row * form->cols;
            longest_m = fmaxf(longest_m, vec3_len(vec3_sub(here[0], here[-form->cols])));
        }
        out_down_m[row] = out_down_m[row - 1] + longest_m;
    }
    return out_down_m[form->rows - 1];
}
