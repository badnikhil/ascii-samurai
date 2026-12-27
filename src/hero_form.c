#include "hero_form.h"

#include <assert.h>
#include <string.h>

#define POINTS_MAX 46000
#define INDICES_MAX 260000
#define FAR_INDICES_MAX 110000
#define FORM_COLS_MAX 512
typedef struct {
    int32_t first, cols,
        rows; /* its points; a closed form has the seam twice: `place` jumps there */
    int32_t every_col, every_row, strand_rows; /* form_set_far */
    bool closed, lies_between;
    uint8_t stuff;
} Form;

/* Her forms never change, so there is one set of them for the whole run. */
static struct {
    bool is_cut;
    int32_t form_count, point_count, index_count, far_count;
    Form form[FORMS_MAX];
    Vec3 point[POINTS_MAX], normal[POINTS_MAX];
    Vec2 place[POINTS_MAX];
    Vec3 weave[POINTS_MAX]; /* see MeshVertex */
    float share[POINTS_MAX];
    uint32_t index[INDICES_MAX], far_index[FAR_INDICES_MAX];
} F;

static void cut_indices(const Form *form);
static void cut_far_indices(const Form *form);
static int32_t next_kept(int32_t at, int32_t step, int32_t run, int32_t count);
static void add_square(uint32_t *index, int32_t *count, const uint32_t corner[4]);
static void carry(FormFitting *fit, const FormFrame *a, const FormFrame *b);
static FormBone bone_of(const FormFrame *frame, Vec3 origin);
static void set_still(MeshVertex *vertex, const Form *form, uint8_t part);
static void stand_still(FormFitting *fit);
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

const uint32_t *forms_indices(bool is_far, int32_t *out_count) {
    *out_count = is_far ? F.far_count : F.index_count;
    return is_far ? F.far_index : F.index;
}

void form_cut(const FormCut *cut, const Vec3 *points) {
    const int32_t cols = cut->cols + cut->closed, count = cols * cut->rows;
    assert(!F.is_cut && F.form_count < FORMS_MAX && F.point_count + count <= POINTS_MAX);
    assert(count <= FORM_POINTS_MAX && cut->cols + cut->closed <= FORM_COLS_MAX);
    Form *form = &F.form[F.form_count++];
    *form =
        (Form){ F.point_count, cols, cut->rows, 1, 1, cut->rows, cut->closed, false, cut->stuff };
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

void form_set_far(int32_t every_col, int32_t every_row, int32_t strand_rows) {
    Form *form = &F.form[F.form_count - 1];
    form->every_col = every_col;
    form->every_row = every_row;
    form->strand_rows = strand_rows;
}

void forms_finish(void) {
    for (int32_t i = 0; i < F.form_count; i++) {
        cut_far_indices(&F.form[i]);
    }
    F.is_cut = true;
}

static void cut_indices(const Form *form) {
    assert(F.index_count + (form->cols - 1) * (form->rows - 1) * 6 <= INDICES_MAX);
    for (int32_t row = 0; row + 1 < form->rows; row++) {
        for (int32_t col = 0; col + 1 < form->cols; col++) {
            const uint32_t a = (uint32_t)(form->first + col + row * form->cols), b = a + 1;
            const uint32_t c = a + (uint32_t)form->cols, d = c + 1;
            add_square(F.index, &F.index_count, (uint32_t[4]){ a, b, c, d });
        }
    }
}

static void add_square(uint32_t *index, int32_t *count, const uint32_t corner[4]) {
    const uint32_t a = corner[0], b = corner[1], c = corner[2], d = corner[3];
    const uint32_t two[6] = { a, c, b, b, c, d };
    memcpy(index + *count, two, sizeof two);
    *count += 6;
}

/* fewer of the same points: nothing has to be worked out for them, and nothing moves */
static void cut_far_indices(const Form *form) {
    assert(F.far_count + (form->cols - 1) * (form->rows - 1) * 6 <= FAR_INDICES_MAX);
    for (int32_t row = 0, below; row + 1 < form->rows; row = below) {
        below = next_kept(row, form->every_row, form->strand_rows, form->rows);
        for (int32_t col = 0, after; col + 1 < form->cols; col = after) {
            after = next_kept(col, form->every_col, form->cols, form->cols);
            const uint32_t a = (uint32_t)(form->first + col + row * form->cols);
            const uint32_t b = a + (uint32_t)(after - col);
            const uint32_t down = (uint32_t)((below - row) * form->cols);
            add_square(F.far_index, &F.far_count, (uint32_t[4]){ a, b, a + down, b + down });
        }
    }
}

/* `step` on, but not past the last one of its run, and from that to the first of the next */
static int32_t next_kept(int32_t at, int32_t step, int32_t run, int32_t count) {
    const int32_t last = (at / run + 1) * run - 1;
    const int32_t next = at == last ? at + 1 : at + step < last ? at + step : last;
    return next < count ? next : count - 1;
}

/* From the neighbours, outwards, unit. `points` has the seam twice.
 * PERF: all of her cloth goes through here in every picture; row by row, with the three coordinates
 * side by side, four points are worked out at a time. */
static void normals_of(const Form *form, const Vec3 *points, Vec3 *normals) {
    const int32_t cols = form->cols, last = cols - 1;
    float x[2 + FORM_COLS_MAX], y[2 + FORM_COLS_MAX],
        z[2 + FORM_COLS_MAX]; /* one before, one after */
    float nx[FORM_COLS_MAX], ny[FORM_COLS_MAX], nz[FORM_COLS_MAX], len2[FORM_COLS_MAX];
    for (int32_t row = 0; row < form->rows; row++) {
        const Vec3 *here = points + row * cols;
        const Vec3 *above = row > 0 ? here - cols : here;
        const Vec3 *below = row < form->rows - 1 ? here + cols : here;
        for (int32_t col = 0; col < cols; col++) {
            x[col + 1] = here[col].x;
            y[col + 1] = here[col].y;
            z[col + 1] = here[col].z;
        }
        const Vec3 before = here[form->closed ? last - 1 : 0],
                   after = here[form->closed ? 1 : last];
        x[0] = before.x, y[0] = before.y, z[0] = before.z;
        x[cols + 1] = after.x, y[cols + 1] = after.y, z[cols + 1] = after.z;
        for (int32_t col = 0; col < cols; col++) {
            const float dx = below[col].x - above[col].x, ax = x[col + 2] - x[col];
            const float dy = below[col].y - above[col].y, ay = y[col + 2] - y[col];
            const float dz = below[col].z - above[col].z, az = z[col + 2] - z[col];
            nx[col] = dy * az - dz * ay;
            ny[col] = dz * ax - dx * az;
            nz[col] = dx * ay - dy * ax;
            len2[col] = nx[col] * nx[col] + ny[col] * ny[col] + nz[col] * nz[col];
        }
        Vec3 *out = normals + row * cols;
        for (int32_t col = 0; col < cols; col++) {
            const float by = 1 / sqrtf(len2[col] + 1e-30f);
            out[col] = (Vec3){ nx[col] * by, ny[col] * by, nz[col] * by };
        }
        for (int32_t col = 0; col < cols; col++) {
            if (len2[col] <= 1e-18f) {
                out[col] = normal_at_pole(form, points, col, row);
            }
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

FormFitting forms_begin(SolidMesh *mesh, Vec3 origin, FormBones *bones) {
    assert(F.is_cut);
    FormFitting fit = { mesh, origin, 0, bones ? 0 : mesh->vertex_count, bones, false };
    if (bones && mesh->vertex_count != F.point_count) {
        stand_still(&fit);
    }
    return fit;
}

/* all of them as they were cut, once */
static void stand_still(FormFitting *fit) {
    SolidMesh *mesh = fit->mesh;
    static const FormBone STILL = {
        { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 0 }
    };
    for (int32_t i = 0; i < 2 * (FORMS_MAX + 1); i++) {
        fit->bones->of[i / 2][i % 2] = STILL;
    }
    fit->bones->moving_first = F.point_count;
    fit->bones->moving_end = 0;
    mesh_clear(mesh);
    if (F.point_count > mesh->vertex_max) {
        mesh->left_out++;
        return;
    }
    mesh->vertex_count = F.point_count;
    for (int32_t nth = 0; nth < F.form_count; nth++) {
        const Form *form = &F.form[nth];
        MeshVertex *vertex = mesh->vertices + form->first;
        set_still(vertex, form, (uint8_t)(nth + 1));
        for (int32_t i = 0; i < form->cols * form->rows; i++) {
            const float share = form->lies_between ? F.share[form->first + i] : 0;
            vertex[i].pos = F.point[form->first + i];
            vertex[i].normal = F.normal[form->first + i];
            vertex[i].share = (uint8_t)(255 * clampf(share, 0, 1) + 0.5f);
        }
    }
}

static void carry(FormFitting *fit, const FormFrame *a, const FormFrame *b) {
    FormBone *bone = fit->bones->of[++fit->next];
    bone[0] = bone_of(a, fit->origin);
    bone[1] = bone_of(b, fit->origin);
}

static FormBone bone_of(const FormFrame *frame, Vec3 origin) {
    const BodyAxes *axes = &frame->axes;
    const Vec3 x = axes->fwd, y = axes->left, z = axes->up;
    const Vec3 at = vec3_sub(form_frame_point(frame, (Vec3){ 0, 0, 0 }), origin);
    return (FormBone){
        { x.x, x.y, x.z, 0 }, { y.x, y.y, y.z, 0 }, { z.x, z.y, z.z, 0 }, { at.x, at.y, at.z, 0 }
    };
}

void form_put(FormFitting *fit, const FormFrame *frame) {
    form_put_between(fit, frame, frame);
}

void form_put_between(FormFitting *fit, const FormFrame *a, const FormFrame *b) {
    if (fit->bones && !fit->by_points) {
        carry(fit, a, b);
        return;
    }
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
    if (fit->bones && !fit->by_points) {
        const FormFrame nowhere = { .at = at };
        carry(fit, &nowhere, &nowhere);
        return;
    }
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
    if (fit->bones) { /* it has its place already */
        FormBones *bones = fit->bones;
        const int32_t first = form->first, end = first + count;
        bones->moving_first = first < bones->moving_first ? first : bones->moving_first;
        bones->moving_end = end > bones->moving_end ? end : bones->moving_end;
        return mesh->vertex_count > 0 ? mesh->vertices + first : NULL;
    }
    if (mesh->vertex_count + count > mesh->vertex_max) {
        mesh->left_out++;
        return NULL;
    }
    MeshVertex *vertex = mesh->vertices + mesh->vertex_count;
    set_still(vertex, form, (uint8_t)fit->next); /* counted already */
    mesh->vertex_count += count;
    return vertex;
}

/* all of a vertex that does not move */
static void set_still(MeshVertex *vertex, const Form *form, uint8_t part) {
    const Vec2 *place = F.place + form->first;
    const Vec3 *weave = F.weave + form->first;
    for (int32_t i = 0; i < form->cols * form->rows; i++) {
        vertex[i].place = place[i];
        vertex[i].weave = weave[i];
        vertex[i].stuff = form->stuff;
        vertex[i].part = part;
        vertex[i].share = vertex[i].spare = 0;
    }
}

void forms_end(FormFitting *fit) {
    SolidMesh *mesh = fit->mesh;
    assert(fit->next == F.form_count);
    if (fit->bones) {
        return;
    }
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
