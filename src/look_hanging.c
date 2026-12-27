#include "look_hanging.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "look_scene.h"
#include "sim.h"

#define WAKE_M 20.0f /* well outside the picture of the farthest camera */
#define STAYS_AWAKE_M \
    2.0f /* so much nearer what is awake counts: none goes to sleep and wakes by turns */
#define IN_SIGHT_M 15.0f /* nearer than this it needs a history when it wakes */
#define HISTORY_STEPS 120
#define FINE_TO_M 24.0f /* so far from the eye the mesh is finer than the nodes, at full quality */
#define FINE_LEAST_M 6.0f
#define STEPS_MOST 8 /* in one picture; more is a jump in time */
#define FINER_MAX 3
#define VERTICES_MAX 9000
#define INDICES_MAX 48000
#define GRID_MAX 1024
#define TUBE_SIDES 8
#define TUBE_RINGS_MAX 15
#define ROD_M 0.022f
#define POLE_M 0.027f
#define ROPE_M 0.045f
#define CORD_M 0.012f
#define CORD_LONG_M 0.55f /* up into the roof */
#define ZIGZAG_FOLDS 4
#define ZIGZAG_M 0.055f

typedef struct {
    LookHangings *to;
    const HungCloth *hung;
    Vec3 from; /* the origin of the cloth from that of the picture */
    float alpha;
    float far_m;   /* of it from the eye */
    int32_t finer; /* so many parts of the mesh between two nodes, each way */
} Mesher;
typedef struct { /* a piece of cloth, finer than its nodes */
    Vec3 pos[GRID_MAX], normal[GRID_MAX];
    int32_t cols, rows;
} FineSheet;

static void find_all(LookHangings *hangings, const LookScene *look, const LookFrom *from);
static void choose_awake(LookHangings *hangings, const LookScene *look, const Sim *sim,
                         bool is_jump);
static HangingAir air_of(const Sim *sim);
static int32_t finer_at(const LookScene *look, float far_m);
static bool is_under_roof(const LookScene *look, const HungCloth *hung);
static bool sweep_of(const HeroSword *sword, int32_t back, CutSweep *out);
static void move_all(LookHangings *hangings, const Sim *sim, int32_t steps);
static bool is_in_picture(const LookScene *look, const Hanging *what);
static void add_hung(Mesher *mesher);
static void refine(const Mesher *mesher, const ClothPiece *piece, FineSheet *out);
static void add_sheet(Mesher *mesher, int32_t piece, const FineSheet *sheet, HungStuff stuff);
static void add_paper(Mesher *mesher, int32_t piece, const FineSheet *sheet);
static void add_tube(Mesher *mesher, const Vec3 *path, int32_t count, float radius_m,
                     HungStuff stuff);
static void add_rod(Mesher *mesher, Vec3 a, Vec3 b, float radius_m, HungStuff stuff);
static bool add_quads(LookHangings *to, int32_t cols, int32_t rows);

bool look_hangings_init(LookHangings *hangings) {
    hangings->awake = malloc(HANGINGS_AWAKE_MAX * sizeof *hangings->awake);
    hangings->vertices = malloc(VERTICES_MAX * sizeof *hangings->vertices);
    hangings->indices = malloc(INDICES_MAX * sizeof *hangings->indices);
    for (int32_t i = 0; i < HANGINGS_AWAKE_MAX; i++) {
        hangings->which[i] = -1;
    }
    return hangings->awake && hangings->vertices && hangings->indices;
}

void look_hangings_free(LookHangings *hangings) {
    free(hangings->awake);
    free(hangings->vertices);
    free(hangings->indices);
    *hangings = (LookHangings){ 0 };
}

void look_hangings_collect(LookScene *look, const LookFrom *from) {
    LookHangings *hangings = &look->hangings;
    const Sim *sim = from->sim;
    find_all(hangings, look, from);
    hangings->vertex_count = hangings->index_count = 0;
    if (hangings->count == 0 || (look->tricks_off & LOOK_CLOTH)) {
        return;
    }
    const int32_t steps = (int32_t)(sim_step_count(sim) - hangings->step);
    const bool is_jump = !hangings->has_steps || steps < 0 || steps > STEPS_MOST;
    hangings->step = sim_step_count(sim);
    hangings->has_steps = true;
    hangings->had_her = hangings->had_her && !is_jump;
    choose_awake(hangings, look, sim, is_jump);
    move_all(hangings, sim, is_jump ? 0 : steps);
    for (int32_t i = 0; i < HANGINGS_AWAKE_MAX; i++) {
        if (hangings->which[i] >= 0 && is_in_picture(look, &hangings->awake[i].what)) {
            const HungCloth *hung = &hangings->awake[i];
            Mesher mesher = { .to = hangings,
                              .hung = hung,
                              .from = vec3_sub(hung->origin, look->origin),
                              .alpha = from->alpha };
            mesher.far_m = vec3_len(vec3_sub(mesher.from, look->camera.eye));
            mesher.finer = finer_at(look, mesher.far_m);
            if (is_under_roof(look, hung)) {
                mesher.from.z += look->cut.moves.y;
            }
            add_hung(&mesher);
        }
    }
}

static int32_t finer_at(const LookScene *look, float far_m) {
    return far_m < lerpf(FINE_LEAST_M, FINE_TO_M, look->quality.of[QUALITY_FAR]) ? FINER_MAX : 1;
}

/* the curtain of the house she is in goes up with its eaves (look_house.h) */
static bool is_under_roof(const LookScene *look, const HungCloth *hung) {
    return look->set.hanging_count > 0 && hung->what.kind == HANGING_CURTAIN;
}

/* only when there is another set or village */
static void find_all(LookHangings *hangings, const LookScene *look, const LookFrom *from) {
    if (hangings->of_village == look->village.made && hangings->of_dress == from->dress) {
        return;
    }
    hangings->of_village = look->village.made;
    hangings->of_dress = from->dress;
    hangings->has_steps = false;
    const Village *village = &from->sim->village;
    hangings->count = village->hanging_count;
    memcpy(hangings->all, village->hangings, sizeof village->hangings);
    for (int32_t i = 0; from->dress && i < look->set.hanging_count; i++) {
        Hanging *what = &hangings->all[hangings->count++];
        *what = look->set.hanging[i];
        what->at = vec3_add(what->at, look->set.at);
        what->floor_m += look->set.at.z;
    }
}

static float far_from(const LookScene *look, const Hanging *what) {
    return hypotf(what->at.x - look->about.x, what->at.y - look->about.y);
}

/* the nearest ones, as many as there are places */
static void choose_awake(LookHangings *hangings, const LookScene *look, const Sim *sim,
                         bool is_jump) {
    float far_m[HUNG_MAX];
    bool wanted[HUNG_MAX] = { false }, moves[HUNG_MAX] = { false };
    for (int32_t i = 0; i < hangings->count; i++) {
        far_m[i] = far_from(look, &hangings->all[i]);
    }
    for (int32_t i = 0; i < HANGINGS_AWAKE_MAX; i++) {
        hangings->which[i] = is_jump ? -1 : hangings->which[i];
        if (hangings->which[i] >= 0) {
            far_m[hangings->which[i]] -= STAYS_AWAKE_M;
            moves[hangings->which[i]] = true;
        }
    }
    for (int32_t n = 0; n < HANGINGS_AWAKE_MAX; n++) {
        int32_t nearest = -1;
        for (int32_t i = 0; i < hangings->count; i++) {
            if (!wanted[i] && far_m[i] < WAKE_M && (nearest < 0 || far_m[i] < far_m[nearest])) {
                nearest = i;
            }
        }
        if (nearest >= 0) {
            wanted[nearest] = true;
        }
    }
    int32_t next = 0;
    for (int32_t i = 0; i < HANGINGS_AWAKE_MAX; i++) {
        if (hangings->which[i] >= 0 && wanted[hangings->which[i]]) {
            continue;
        }
        while (next < hangings->count && (!wanted[next] || moves[next])) {
            next++;
        }
        hangings->which[i] = next < hangings->count ? next : -1;
        if (next < hangings->count) {
            const Hanging *what = &hangings->all[next];
            const HangingAir air = air_of(sim);
            hanging_wake(&hangings->awake[i], what, &air,
                         far_m[next] < IN_SIGHT_M ? HISTORY_STEPS : 0);
            next++;
        }
    }
}

static HangingAir air_of(const Sim *sim) {
    return (HangingAir){ .wind = &sim->wind, .wet = sim->wetness.open.soft };
}

/* the way of her blade in one of the last steps; back: 0 the newest */
static bool sweep_of(const HeroSword *sword, int32_t back, CutSweep *out) {
    const int32_t now = (sword->trail_head - back + SWORD_TRAIL_STEPS) % SWORD_TRAIL_STEPS;
    const int32_t was = (now - 1 + SWORD_TRAIL_STEPS) % SWORD_TRAIL_STEPS;
    if (!sword->trail_cuts[now]) {
        return false;
    }
    *out = (CutSweep){ .from = { sword->trail[was][0], sword->trail[was][1] },
                       .to = { sword->trail[now][0], sword->trail[now][1] },
                       .min = { -INFINITY, -INFINITY, -INFINITY }, /* no box */
                       .max = { INFINITY, INFINITY, INFINITY } };
    return true;
}

/* When a picture holds more than one step she goes her way through all of them evenly. */
static void move_all(LookHangings *hangings, const Sim *sim, int32_t steps) {
    const bool has_her = sim->hero_entity != SIM_NO_HERO;
    Skeleton body = sim->gait.body;
    const Vec3 *now = sim->gait.body.joint;
    const Sheath worn = hero_sheath_at(&sim->sword, 1);
    const Vec3 sheath[2] = { vec3_sub(worn.mouth, vec3_scale(worn.to_tip, HILT_M)),
                             vec3_add(worn.mouth, vec3_scale(worn.to_tip, BLADE_M)) };
    const Vec3 *was_sheath = hangings->had_her ? hangings->her_sheath : sheath;
    const bool knows_way = hangings->had_her && steps > 1;
    for (int32_t k = 0; k < steps; k++) {
        Vec3 stick[4]; /* both ends before this step, both after it */
        for (int32_t i = 0; i < 4; i++) {
            const float way = (float)(k + i / 2) / (float)steps;
            stick[i] = vec3_lerp(was_sheath[i % 2], sheath[i % 2], way);
        }
        if (knows_way) {
            for (int32_t j = 0; j < JOINT_COUNT; j++) {
                const Vec3 was = hangings->her_joints[j];
                body.prev[j] = vec3_lerp(was, now[j], (float)k / (float)steps);
                body.joint[j] = vec3_lerp(was, now[j], (float)(k + 1) / (float)steps);
            }
        }
        CutSweep cut;
        HangingAir air = air_of(sim);
        air.body = has_her ? &body : NULL;
        air.has_hat = sim->hero_has_hat;
        air.stick = stick;
        air.cut = has_her && sweep_of(&sim->sword, steps - 1 - k, &cut) ? &cut : NULL;
        for (int32_t i = 0; i < HANGINGS_AWAKE_MAX; i++) {
            if (hangings->which[i] >= 0) {
                hanging_step(&hangings->awake[i], &air, SIM_DT_S);
            }
        }
    }
    if (steps == 0 && hangings->had_her) {
        return;
    }
    memcpy(hangings->her_joints, now, sizeof hangings->her_joints);
    memcpy(hangings->her_sheath, sheath, sizeof sheath);
    hangings->had_her = has_her;
}

/* or so little outside that its shadow may fall into it */
static bool is_in_picture(const LookScene *look, const Hanging *what) {
    const float room = 1.6f;
    const Vec4 at = mat4_point(&look->to_screen, vec3_sub(what->at, look->origin));
    return at.w > 0 && fabsf(at.x) < room * at.w && fabsf(at.y) < room * at.w;
}

static void add_hung(Mesher *mesher) {
    static const HungStuff WASHED[] = { HUNG_ROBE, HUNG_ROBE, HUNG_ROBE, HUNG_TOWEL, HUNG_TOWEL };
    const HungCloth *hung = mesher->hung;
    const Hanging *what = &hung->what;
    for (int32_t i = 0; i < hung->cloth.piece_count; i++) {
        FineSheet sheet;
        refine(mesher, &hung->cloth.pieces[i], &sheet);
        switch (what->kind) {
        case HANGING_ROPE: add_paper(mesher, i, &sheet); break;
        case HANGING_WASHING:
            add_sheet(mesher, i, &sheet, WASHED[hung->parts[i].breadth]);
            break;
        case HANGING_BANNER: add_sheet(mesher, i, &sheet, HUNG_MADDER); break;
        case HANGING_TENT: add_sheet(mesher, i, &sheet, HUNG_SAIL); break;
        default: add_sheet(mesher, i, &sheet, HUNG_INDIGO); break;
        }
    }
    const Vec3 along = { cosf(what->turn_rad) * what->half_m, sinf(what->turn_rad) * what->half_m,
                         0 };
    const Vec3 middle = vec3_sub(what->at, hung->origin);
    if (what->kind == HANGING_BANNER) {
        Vec3 path[9];
        for (int32_t i = 0; i < 9; i++) {
            path[i] = hanging_pole_at(hung, (float)i / 8, mesher->alpha);
        }
        add_tube(mesher, path, 9, POLE_M, HUNG_CANE);
        const ClothPiece *piece = &hung->cloth.pieces[0];
        const Vec3 end =
            hanging_node_at(hung, piece->first + (piece->rows - 1) * piece->cols, mesher->alpha);
        const Vec3 pole = hanging_node_at(hung, piece->first, mesher->alpha);
        const Vec3 over = vec3_scale(vec3_sub(end, pole), 0.06f);
        add_rod(mesher, vec3_sub(pole, over), vec3_add(end, over), 0.6f * ROD_M, HUNG_CANE);
    } else if (what->kind == HANGING_ROPE) {
        Vec3 path[TUBE_RINGS_MAX];
        for (int32_t i = 0; i < TUBE_RINGS_MAX; i++) {
            path[i] = hanging_rope_at(hung, (float)i / (TUBE_RINGS_MAX - 1), mesher->alpha);
        }
        add_tube(mesher, path, TUBE_RINGS_MAX, ROPE_M, HUNG_STRAW);
    } else {
        add_rod(mesher, vec3_sub(middle, along), vec3_add(middle, along), ROD_M, HUNG_CANE);
    }
    for (int32_t end = -1; end <= 1 && what->kind == HANGING_CURTAIN; end += 2) {
        const Vec3 loop = vec3_add(middle, vec3_scale(along, 0.95f * (float)end));
        add_rod(mesher, loop, vec3_add(loop, (Vec3){ 0, 0, CORD_LONG_M }), CORD_M, HUNG_STRAW);
    }
    Vec2 feet[2];
    const int32_t posts = what->kind == HANGING_BANNER ? 0 : hanging_feet(what, feet);
    for (int32_t i = 0; i < posts; i++) {
        const Vec3 foot = { feet[i].x - hung->origin.x, feet[i].y - hung->origin.y,
                            middle.z - what->tall_m - 0.2f };
        add_rod(mesher, foot, (Vec3){ foot.x, foot.y, middle.z + 0.12f }, HANGING_POST_M,
                HUNG_WOOD);
    }
}

/* the curve through four nodes in a row, between the middle two (Catmull and Rom 1974) */
static Vec3 between(Vec3 a, Vec3 b, Vec3 c, Vec3 d, float t) {
    const float t2 = t * t, t3 = t2 * t;
    const float wa = 0.5f * (-t3 + 2 * t2 - t), wb = 0.5f * (3 * t3 - 5 * t2 + 2);
    const float wc = 0.5f * (-3 * t3 + 4 * t2 + t), wd = 0.5f * (t3 - t2);
    return (Vec3){ wa * a.x + wb * b.x + wc * c.x + wd * d.x,
                   wa * a.y + wb * b.y + wc * c.y + wd * d.y,
                   wa * a.z + wb * b.z + wc * c.z + wd * d.z };
}

/* on a line of nodes, `step` apart in the array; beyond its ends it goes straight on */
static Vec3 on_line(const Vec3 *nodes, int32_t count, int32_t step, float fine) {
    const int32_t last = count - 1, i = fine < (float)last ? (int32_t)fine : last - 1;
    const float t = fine - (float)i;
    const Vec3 b = nodes[i * step], c = nodes[(i + 1) * step];
    const Vec3 a = i > 0 ? nodes[(i - 1) * step] : vec3_sub(vec3_scale(b, 2), c);
    const Vec3 d = i + 2 <= last ? nodes[(i + 2) * step] : vec3_sub(vec3_scale(c, 2), b);
    return between(a, b, c, d, t);
}

static void refine(const Mesher *mesher, const ClothPiece *piece, FineSheet *out) {
    Vec3 node[CLOTH_NODES_MAX], wide[GRID_MAX];
    const int32_t finer = mesher->finer;
    out->cols = (piece->cols - 1) * finer + 1;
    out->rows = (piece->rows - 1) * finer + 1;
    for (int32_t i = 0; i < piece->cols * piece->rows; i++) {
        node[i] =
            vec3_add(hanging_node_at(mesher->hung, piece->first + i, mesher->alpha), mesher->from);
    }
    for (int32_t i = 0; i < piece->rows * out->cols; i++) {
        wide[i] = on_line(&node[i / out->cols * piece->cols], piece->cols, 1,
                          (float)(i % out->cols) / (float)finer);
    }
    const int32_t count = out->cols * out->rows;
    for (int32_t i = 0; i < count; i++) {
        out->pos[i] = on_line(&wide[i % out->cols], piece->rows, out->cols,
                              (float)(i / out->cols) / (float)finer);
    }
    for (int32_t i = 0; i < count; i++) {
        const int32_t col = i % out->cols, row = i / out->cols;
        const int32_t left = col > 0 ? i - 1 : i, right = col + 1 < out->cols ? i + 1 : i;
        const int32_t up = row > 0 ? i - out->cols : i;
        const int32_t down = row + 1 < out->rows ? i + out->cols : i;
        out->normal[i] = vec3_norm(vec3_cross(vec3_sub(out->pos[down], out->pos[up]),
                                              vec3_sub(out->pos[right], out->pos[left])));
    }
}

/* the triangles of the next cols x rows vertices; false without room for them */
static bool add_quads(LookHangings *to, int32_t cols, int32_t rows) {
    const int32_t quads = (cols - 1) * (rows - 1);
    if (to->vertex_count + cols * rows > VERTICES_MAX ||
        to->index_count + 6 * quads > INDICES_MAX) {
        return false;
    }
    uint32_t *out = &to->indices[to->index_count];
    for (int32_t row = 0; row + 1 < rows; row++) {
        for (int32_t col = 0; col + 1 < cols; col++) {
            const uint32_t a = (uint32_t)(to->vertex_count + col + row * cols), b = a + 1;
            const uint32_t c = a + (uint32_t)cols, d = c + 1;
            const uint32_t corners[6] = { a, c, b, b, c, d };
            memcpy(out, corners, sizeof corners);
            out += 6;
        }
    }
    to->index_count += 6 * quads;
    return true;
}

static HungVertex vertex_of(const Mesher *mesher, HungStuff stuff) {
    return (HungVertex){ .stuff = (uint8_t)stuff,
                         .wet = (uint8_t)(255 * mesher->hung->wet),
                         .own = (uint8_t)mesher->hung->what.seed,
                         .far_m = (uint8_t)clampf(mesher->far_m, 1, 255) };
}

/* A banner's columns run down: the shader wants across and down of the cloth as it is read. */
static void add_sheet(Mesher *mesher, int32_t piece, const FineSheet *sheet, HungStuff stuff) {
    LookHangings *to = mesher->to;
    const Hanging *what = &mesher->hung->what;
    const Breadth breadth = hanging_breadth(mesher->hung, piece);
    if (!add_quads(to, sheet->cols, sheet->rows)) {
        return;
    }
    HungVertex vertex = vertex_of(mesher, stuff);
    vertex.size_m = breadth.size_m;
    for (int32_t i = 0; i < sheet->cols * sheet->rows; i++) {
        const float u = (float)(i % sheet->cols) / (float)(sheet->cols - 1);
        const float v = (float)(i / sheet->cols) / (float)(sheet->rows - 1);
        const Vec2 share = what->kind == HANGING_BANNER ? (Vec2){ v, u } : (Vec2){ u, v };
        vertex.place_m = hanging_cloth_place(mesher->hung, piece, share);
        vertex.edge_m = vec2_sub(vertex.place_m, breadth.corner_m);
        vertex.pos = sheet->pos[i];
        vertex.normal = sheet->normal[i];
        to->vertices[to->vertex_count++] = vertex;
    }
}

/* cut and folded so that each leaf hangs beside the one above it */
static void add_paper(Mesher *mesher, int32_t piece, const FineSheet *sheet) {
    LookHangings *to = mesher->to;
    const Vec3 across = vec3_norm(vec3_sub(sheet->pos[sheet->cols - 1], sheet->pos[0]));
    const int32_t rows = (sheet->rows - 1) / ZIGZAG_FOLDS + 1;
    HungVertex vertex = vertex_of(mesher, HUNG_PAPER);
    const Breadth breadth = hanging_breadth(mesher->hung, piece);
    vertex.size_m = (Vec2){ breadth.size_m.x, breadth.size_m.y / ZIGZAG_FOLDS };
    for (int32_t fold = 0; fold < ZIGZAG_FOLDS; fold++) {
        const Vec3 aside = vec3_scale(across, fold % 2 ? ZIGZAG_M : -ZIGZAG_M);
        if (!add_quads(to, sheet->cols, rows)) {
            return;
        }
        for (int32_t i = 0; i < sheet->cols * rows; i++) {
            const int32_t at = i + fold * (rows - 1) * sheet->cols;
            vertex.edge_m =
                (Vec2){ vertex.size_m.x * (float)(i % sheet->cols) / (float)(sheet->cols - 1),
                        vertex.size_m.y * (float)(i / sheet->cols) / (float)(rows - 1) };
            vertex.place_m = (Vec2){ vertex.edge_m.x, vertex.edge_m.y + (float)(piece * 8 + fold) };
            vertex.pos = vec3_add(sheet->pos[at], aside);
            vertex.normal = sheet->normal[at];
            to->vertices[to->vertex_count++] = vertex;
        }
    }
}

static void add_rod(Mesher *mesher, Vec3 a, Vec3 b, float radius_m, HungStuff stuff) {
    const Vec3 path[2] = { a, b };
    add_tube(mesher, path, 2, radius_m, stuff);
}

/* path: from the cloth's origin */
static void add_tube(Mesher *mesher, const Vec3 *path, int32_t count, float radius_m,
                     HungStuff stuff) {
    LookHangings *to = mesher->to;
    const Vec3 along = vec3_norm(vec3_sub(path[count - 1], path[0]));
    const Vec3 hint = fabsf(along.z) > 0.8f ? (Vec3){ 1, 0, 0 } : (Vec3){ 0, 0, 1 };
    const Vec3 side = vec3_norm(vec3_cross(along, hint)), up = vec3_cross(side, along);
    if (!add_quads(to, TUBE_SIDES + 1, count)) {
        return;
    }
    HungVertex vertex = vertex_of(mesher, stuff);
    vertex.size_m = (Vec2){ TAU_F * radius_m, vec3_len(vec3_sub(path[count - 1], path[0])) };
    for (int32_t i = 0; i < count * (TUBE_SIDES + 1); i++) {
        const float share = (float)(i % (TUBE_SIDES + 1)) / TUBE_SIDES, turn = TAU_F * share;
        const int32_t ring = i / (TUBE_SIDES + 1);
        vertex.normal = vec3_add(vec3_scale(side, cosf(turn)), vec3_scale(up, sinf(turn)));
        vertex.pos =
            vec3_add(vec3_add(path[ring], mesher->from), vec3_scale(vertex.normal, radius_m));
        vertex.place_m = vertex.edge_m =
            (Vec2){ share * vertex.size_m.x, vertex.size_m.y * (float)ring / (float)(count - 1) };
        to->vertices[to->vertex_count++] = vertex;
    }
}
