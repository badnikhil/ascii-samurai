#include "hero_form.h"

#include <assert.h>
#include <string.h>

#include "hash.h"

#define FORMS_MAX 96
#define POINTS_MAX 24000
#define INDICES_MAX 130000
#define SPOTS_MAX 60000

/* a letter on her clothes: about half the size of one on the ground */
static const Vec2 LETTER_M = { 0.0250f, 0.0420f };
#define LETTER_LEAST \
    0.45f /* a row this much shorter than a letter gets none: the tip of a strand */

typedef struct {
    int32_t first, cols,
        rows; /* its points; a closed form has the seam twice: `place` jumps there */
    bool closed, lies_between;
    uint8_t stuff;
    float letter;
    bool (*has_letter)(Vec2 place);
} Form;

typedef struct { /* where a letter is in the net: right and below of a point */
    uint32_t point, seed;
    float right, down;
    Vec2 half_m, place;
    int16_t cols; /* to the point below */
    uint8_t stuff;
} LetterSpot;

/* Her forms never change, so there is one set of them for the whole run. */
static struct {
    bool is_cut;
    int32_t form_count, point_count, index_count, spot_count, spots_left_out;
    float letter_scale; /* that the spots are made for */
    Form form[FORMS_MAX];
    Vec3 point[POINTS_MAX], normal[POINTS_MAX];
    Vec2 place[POINTS_MAX];
    float share[POINTS_MAX];
    uint32_t index[INDICES_MAX];
    LetterSpot spot[SPOTS_MAX];
} F;

static void cut_indices(const Form *form);
static void normals_of(const Form *form, const Vec3 *points, Vec3 *normals);
static Vec3 normal_at_pole(const Form *form, const Vec3 *points, int32_t col, int32_t row);
static MeshVertex *take_vertices(FormFitting *fit, const Form *form);
static void add_shifted(uint32_t *restrict out, const uint32_t *restrict from, int32_t count,
                        uint32_t shift);
static void lay_letters(float letter_scale);
static void lay_letters_on(const Form *form, uint32_t salt);
static float rows_down(const Form *form, float *out_down_m);
static float place_in(const float *way_m, int32_t count, float at_m);
static void lay_row(const Form *form, float row, float tall_m, int32_t nth, uint32_t salt);
static void put_letters(const FormFitting *fit);
static void blend(MeshLetter *letter, const MeshVertex *const v[4], const float weight[4]);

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
    *form = (Form){ F.point_count, cols,       cut->rows,   cut->closed,
                    false,         cut->stuff, cut->letter, cut->has_letter };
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
    return (FormFitting){ mesh, origin, 0, mesh->vertex_count, -1 };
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
    fit->unseen = fit->next;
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
    const Vec2 *place = F.place + form->first;
    for (int32_t i = 0; i < count; i++) {
        vertex[i].place = place[i];
        vertex[i].stuff = form->stuff;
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
    if (F.letter_scale != mesh->letter_scale) {
        lay_letters(mesh->letter_scale);
    }
    put_letters(fit);
}

/* PERF: `restrict` and a count that nothing can change let gcc do four at a time: 95 000 of them
 * took 0.06 ms before and take 0.02. */
static void add_shifted(uint32_t *restrict out, const uint32_t *restrict from, int32_t count,
                        uint32_t shift) {
    for (int32_t i = 0; i < count; i++) {
        out[i] = from[i] + shift;
    }
}

/* The camera came nearer or went away: her letters are counted anew. */
static void lay_letters(float letter_scale) {
    F.letter_scale = letter_scale;
    F.spot_count = F.spots_left_out = 0;
    for (int32_t i = 0; i < F.form_count; i++) {
        if (F.form[i].letter > 0) {
            lay_letters_on(&F.form[i], (uint32_t)i + 1);
        }
    }
}

/* Rows of equal height, and in each as many letters as it is long: they are all of one size,
 * whether the form gets narrow there or not. */
static void lay_letters_on(const Form *form, uint32_t salt) {
    float down_m[FORM_POINTS_MAX / 2];
    const float long_m = rows_down(form, down_m);
    const float letter_m = LETTER_M.y * form->letter * F.letter_scale;
    const int32_t rows = (int32_t)fmaxf(roundf(long_m / letter_m), 1);
    const float tall_m = long_m / (float)rows;
    for (int32_t i = 0; i < rows; i++) {
        lay_row(form, place_in(down_m, form->rows, ((float)i + 0.5f) * tall_m), tall_m, i, salt);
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

/* the place, in points, that lies `at_m` along a way whose points lie at way_m */
static float place_in(const float *way_m, int32_t count, float at_m) {
    int32_t i = 1;
    while (i < count - 1 && way_m[i] < at_m) {
        i++;
    }
    const float step_m = fmaxf(way_m[i] - way_m[i - 1], 1e-9f);
    return (float)(i - 1) + clampf((at_m - way_m[i - 1]) / step_m, 0, 1);
}

/* Every other row starts half a letter further on, like bricks: columns of letters would read as
 * stripes. */
static void lay_row(const Form *form, float row, float tall_m, int32_t nth, uint32_t salt) {
    float right_m[FORM_POINTS_MAX / 2];
    const int32_t row0 = (int32_t)fminf(row, (float)(form->rows - 2));
    const float down = row - (float)row0;
    const int32_t first = form->first + row0 * form->cols;
    right_m[0] = 0;
    for (int32_t col = 1; col < form->cols; col++) {
        const int32_t at = first + col;
        const Vec3 here = vec3_lerp(F.point[at], F.point[at + form->cols], down);
        const Vec3 before = vec3_lerp(F.point[at - 1], F.point[at - 1 + form->cols], down);
        right_m[col] = right_m[col - 1] + vec3_len(vec3_sub(here, before));
    }
    const float long_m = right_m[form->cols - 1];
    const float letter_m = LETTER_M.x * form->letter * F.letter_scale;
    if (long_m < LETTER_LEAST * letter_m) {
        return;
    }
    const int32_t count = (int32_t)fmaxf(roundf(long_m / letter_m), 1);
    const float shift = form->closed && nth % 2 ? 0.25f : 0;
    for (int32_t i = 0; i < count; i++) {
        const float at_m = long_m * ((float)i + 0.5f + shift) / (float)count;
        const float col = place_in(right_m, form->cols, at_m);
        const int32_t col0 = (int32_t)fminf(col, (float)(form->cols - 2));
        const float right = col - (float)col0;
        const int32_t point = first + col0;
        const Vec2 *p = F.place + point;
        const Vec2 place = vec2_lerp(vec2_lerp(p[0], p[1], right),
                                     vec2_lerp(p[form->cols], p[form->cols + 1], right), down);
        if (form->has_letter && !form->has_letter(place)) {
            continue;
        }
        if (F.spot_count == SPOTS_MAX) {
            F.spots_left_out++;
            return;
        }
        F.spot[F.spot_count++] =
            (LetterSpot){ .point = (uint32_t)point,
                          .cols = (int16_t)form->cols,
                          .right = right,
                          .down = down,
                          .half_m = { 0.5f * long_m / (float)count, 0.5f * tall_m },
                          .place = place,
                          .seed = hash2_u32(i, nth, salt),
                          .stuff = form->stuff };
    }
}

static void put_letters(const FormFitting *fit) {
    SolidMesh *mesh = fit->mesh;
    int32_t count = F.spot_count;
    if (mesh->letter_count + count > mesh->letter_max) {
        count = mesh->letter_max - mesh->letter_count;
    }
    mesh->left_out += F.spot_count - count + F.spots_left_out;
    const MeshVertex *vertices = mesh->vertices + fit->first_vertex;
    MeshLetter *letter = mesh->letters + mesh->letter_count;
    const int32_t skip_from = fit->unseen < 0 ? F.point_count : F.form[fit->unseen].first;
    const int32_t skip_to = fit->unseen < 0 || fit->unseen + 1 == F.form_count
                                ? F.point_count
                                : F.form[fit->unseen + 1].first;
    for (int32_t i = 0; i < count; i++) {
        const LetterSpot *spot = &F.spot[i];
        if ((int32_t)spot->point >= skip_from && (int32_t)spot->point < skip_to) {
            continue;
        }
        const MeshVertex *a = vertices + spot->point, *b = a + 1;
        const MeshVertex *c = a + spot->cols, *d = c + 1;
        const float x = spot->right, y = spot->down;
        blend(letter, (const MeshVertex *[4]){ a, b, c, d },
              (const float[4]){ (1 - x) * (1 - y), x * (1 - y), (1 - x) * y, x * y });
        letter->grain =
            vec3_norm(vec3_sub(vec3_lerp(c->pos, d->pos, x), vec3_lerp(a->pos, b->pos, x)));
        letter->half_m = spot->half_m;
        letter->place = spot->place;
        letter->seed = spot->seed;
        letter->stuff = spot->stuff;
        memset(letter->spare, 0, sizeof letter->spare);
        letter++;
    }
    mesh->letter_count = (int32_t)(letter - mesh->letters);
}

/* The place and the normal between four points. PERF: six numbers in one loop without a call: with
 * vec3_lerp and a root for the normal a letter took 12 ns, so it takes 8. */
static void blend(MeshLetter *letter, const MeshVertex *const v[4], const float weight[4]) {
    const float *a = &v[0]->pos.x, *b = &v[1]->pos.x, *c = &v[2]->pos.x, *d = &v[3]->pos.x;
    float sum[6];
    for (int32_t i = 0; i < 6; i++) {
        sum[i] = a[i] * weight[0] + b[i] * weight[1] + c[i] * weight[2] + d[i] * weight[3];
    }
    letter->pos = (Vec3){ sum[0], sum[1], sum[2] };
    const Vec3 normal = { sum[3], sum[4], sum[5] };
    /* one over the root of a number near 1; the sum of unit vectors that differ is shorter */
    letter->normal = vec3_scale(normal, 1.5f - 0.5f * vec3_dot(normal, normal));
}
