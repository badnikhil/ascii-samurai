#include "look_scene.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "grass_trail.h"
#include "hero_mesh.h"
#include "sim.h"
#include "world.h"

#define HERO_VERTICES 24000
#define HERO_INDICES 130000
#define HERO_LETTERS 60000
#define THING_VERTICES 60000
#define THING_INDICES 300000
#define THING_LETTERS 60000
#define THING_REACH_M 120.0f /* solid things farther from her than this are not drawn */
#define NEAR_CELLS (GROUND_ACTIVE_COLS * GROUND_ACTIVE_ROWS)
#define GRASS_REACH_M 150.0f
#define TILE_TALL_M 3.0f       /* a tile counts as in sight when this is: for hills and blades */
#define HERO_ROW_M 0.042f      /* a row of letters on her clothes, as hero_mesh.c makes them */
#define ROWS_OF_PICTURE 108.0f /* as many would fill the picture: 10 pixels of 1080 */
#define LETTERS_GROW_M 3.0f    /* nearer than this they look larger */
#define THING_LETTER_M 0.075f
#define STONE_LETTER_M 0.022f
#define PROP_STUFF (STUFF_FACE + 1)
#define STONE_STUFF (STUFF_FACE + 2)
#define BALL_COLS 18
#define BALL_RINGS 10
#define CELLS_PER_M 4 /* 1 / GROUND_CELL_M */

static void collect_her(LookScene *look, const LookFrom *from);
static float letter_scale(const LookScene *look);
static void collect_things(LookScene *look, const LookFrom *from);
static void collect_stones(LookScene *look, const LookFrom *from);
static void add_shape(LookScene *look, const Shape *shape);
static void add_wall(LookScene *look, const Shape *shape);
static void add_ball(LookScene *look, Vec3 centre, float radius_m, uint8_t stuff);
static void add_sphere(LookScene *look, Vec3 at, float radius_m);
static void collect_grass(LookGrass *out, const Grass *grass, float alpha);
static void collect_map(LookGrass *out, const Grass *grass);
static LookTuft tuft_at(const Grass *grass, int32_t cell);
static void collect_tiles(LookScene *look);
static bool is_in_sight(const LookScene *look, Vec3 middle, float radius_m);
static void collect_wind(LookScene *look, const WindField *wind);
static int nearer_first(const void *a, const void *b);

bool look_scene_init(LookScene *look) {
    memset(look, 0, sizeof *look);
    look->tiles = malloc(LOOK_TILES_MAX * sizeof *look->tiles);
    look->grass.near = malloc(NEAR_CELLS * sizeof *look->grass.near);
    look->grass.lean = malloc(NEAR_CELLS * sizeof *look->grass.lean);
    if (!look->tiles || !look->grass.near || !look->grass.lean ||
        !mesh_init(&look->hero, HERO_VERTICES, HERO_INDICES, HERO_LETTERS) ||
        !mesh_init(&look->things, THING_VERTICES, THING_INDICES, THING_LETTERS)) {
        fprintf(stderr, "look: out of memory\n");
        look_scene_shutdown(look);
        return false;
    }
    return true;
}

void look_scene_shutdown(LookScene *look) {
    free(look->tiles);
    free(look->grass.map);
    free(look->grass.near);
    free(look->grass.lean);
    mesh_shutdown(&look->hero);
    mesh_shutdown(&look->things);
    *look = (LookScene){ 0 };
}

void look_scene_collect(LookScene *look, const LookFrom *from) {
    const Sim *sim = from->sim;
    look->terrain = &sim->terrain;
    look->camera = orbit_view(from->orbit, &sim->terrain, from->alpha);
    const Vec3 about = from->orbit->follow;
    look->origin = (Vec3){ floorf(about.x), floorf(about.y), floorf(about.z) };
    look->to_screen = orbit_matrix(&look->camera, look->origin, from->aspect);
    look->light = look_light(sim_sky(sim), from->eye, from->night);
    look->time_s =
        (float)fmod(sim_time_s(sim) + ((double)from->alpha - 1) * (double)SIM_DT_S, 3600);
    look->sphere_count = 0;
    mesh_clear(&look->hero);
    mesh_clear(&look->things);
    collect_her(look, from);
    collect_things(look, from);
    collect_stones(look, from);
    collect_grass(&look->grass, &sim->grass, from->alpha);
    collect_tiles(look);
    collect_wind(look, &sim->wind);
}

static void collect_her(LookScene *look, const LookFrom *from) {
    const Sim *sim = from->sim;
    look->has_her = sim->hero_entity != SIM_NO_HERO;
    look->her = from->orbit->follow;
    if (!look->has_her) {
        return;
    }
    look->her = entity_at(&sim->world.ents[sim->hero_entity], from->alpha);
    mesh_scale_letters(&look->hero, letter_scale(look));
    const HeroFigure her = { &sim->gait, &sim->outfit, &sim->sword };
    hero_mesh_add(&look->hero, &her, look->origin, from->alpha);
    const BodyPose pose = body_pose_at(&sim->gait.body, from->alpha);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        add_sphere(look, pose.joint[joint_of(JOINT_ANKLE, (Side)side)], 0.09f);
        add_sphere(look, pose.joint[joint_of(JOINT_KNEE, (Side)side)], 0.16f);
    }
    add_sphere(look, pose.joint[JOINT_PELVIS], 0.24f);
}

static float letter_scale(const LookScene *look) {
    const float far_m = vec3_len(vec3_sub(look->her, look->camera.eye));
    const float picture_m = 2 * ORBIT_HALF_VIEW * fmaxf(far_m, LETTERS_GROW_M);
    return picture_m / ROWS_OF_PICTURE / HERO_ROW_M;
}

static void collect_things(LookScene *look, const LookFrom *from) {
    const Colliders *colliders = &from->sim->colliders;
    for (int32_t id = 0; id < colliders->id_end; id++) {
        const Collider *thing = colliders_get(colliders, id);
        if (thing->alive &&
            vec2_len(vec2_sub(thing->shape.at, (Vec2){ look->her.x, look->her.y })) <
                THING_REACH_M) {
            add_shape(look, &thing->shape);
        }
    }
}

static void collect_stones(LookScene *look, const LookFrom *from) {
    const Stones *stones = &from->sim->stones;
    const int32_t count = stones->thrown < STONES_MAX ? stones->thrown : STONES_MAX;
    for (int32_t i = 0; i < count; i++) {
        const Vec3 at = bodies_pos_at(&from->sim->bodies, stones->ids[i], from->alpha);
        add_ball(look, at, STONE_RADIUS_M, STONE_STUFF);
        add_sphere(look, at, STONE_RADIUS_M);
    }
}

static void add_shape(LookScene *look, const Shape *shape) {
    if (shape->round_ends) {
        add_ball(look, (Vec3){ shape->at.x, shape->at.y, shape->z0 }, shape->radius_m, STONE_STUFF);
        add_sphere(look, (Vec3){ shape->at.x, shape->at.y, shape->z0 }, shape->radius_m);
        return;
    }
    if (shape->half_m.x > 0 || shape->half_m.y > 0) {
        add_wall(look, shape);
        return;
    }
    const Vec3 middle = vec3_sub((Vec3){ shape->at.x, shape->at.y, 0 }, look->origin);
    const float r = shape->radius_m, heights[4] = { shape->z1, shape->z1, shape->z0, shape->z0 };
    MeshRing rings[4];
    for (int32_t i = 0; i < 4; i++) {
        const float wide_m = i == 0 || i == 3 ? 0.001f : r;
        rings[i] = (MeshRing){ { middle.x, middle.y, middle.z + heights[i] },
                               { wide_m, 0, 0 },
                               { 0, wide_m, 0 } };
    }
    Vec3 points[4 * BALL_COLS];
    mesh_net_round(rings, 4, BALL_COLS, points);
    /* the lids apart from the wall: a normal has no middle way between them */
    for (int32_t part = 0; part < 3; part++) {
        const MeshNet net = { points + part * BALL_COLS, BALL_COLS, 2, true, PROP_STUFF,
                              MESH_KEPT + (uint32_t)part };
        mesh_add_net(&look->things, &net);
        mesh_add_letters(&look->things, &net, (Vec2){ THING_LETTER_M * 0.6f, THING_LETTER_M });
    }
    add_sphere(look, (Vec3){ shape->at.x, shape->at.y, shape->z0 + r }, r);
}

/* four sides and a top */
static void add_wall(LookScene *look, const Shape *shape) {
    static const Vec2 CORNERS[5] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 } };
    const Vec2 middle = { shape->at.x - look->origin.x, shape->at.y - look->origin.y };
    const Vec2 half = { shape->half_m.x + shape->radius_m, shape->half_m.y + shape->radius_m };
    const float top = shape->z1 - look->origin.z, foot = shape->z0 - look->origin.z;
    const Vec2 letter = { THING_LETTER_M * 0.6f, THING_LETTER_M };
    for (int32_t i = 0; i < 4; i++) {
        const Vec2 a = { middle.x + CORNERS[i].x * half.x, middle.y + CORNERS[i].y * half.y };
        const Vec2 b = { middle.x + CORNERS[i + 1].x * half.x,
                         middle.y + CORNERS[i + 1].y * half.y };
        const Vec3 side[4] = {
            { a.x, a.y, top }, { b.x, b.y, top }, { a.x, a.y, foot }, { b.x, b.y, foot }
        };
        const MeshNet net = { side, 2, 2, false, PROP_STUFF, MESH_KEPT + (uint32_t)i };
        mesh_add_net(&look->things, &net);
        mesh_add_letters(&look->things, &net, letter);
    }
    const Vec3 lid[4] = { { middle.x - half.x, middle.y + half.y, top },
                          { middle.x + half.x, middle.y + half.y, top },
                          { middle.x - half.x, middle.y - half.y, top },
                          { middle.x + half.x, middle.y - half.y, top } };
    const MeshNet net = { lid, 2, 2, false, PROP_STUFF, MESH_KEPT + 9 };
    mesh_add_net(&look->things, &net);
    mesh_add_letters(&look->things, &net, letter);
}

static void add_ball(LookScene *look, Vec3 centre, float radius_m, uint8_t stuff) {
    centre = vec3_sub(centre, look->origin);
    MeshRing rings[BALL_RINGS];
    Vec3 points[BALL_RINGS * BALL_COLS];
    for (int32_t i = 0; i < BALL_RINGS; i++) {
        const float turn = PI_F * (float)i / (BALL_RINGS - 1);
        const float wide_m = radius_m * fmaxf(sinf(turn), 1e-3f);
        rings[i] = (MeshRing){ { centre.x, centre.y, centre.z + radius_m * cosf(turn) },
                               { wide_m, 0, 0 },
                               { 0, wide_m, 0 } };
    }
    mesh_net_round(rings, BALL_RINGS, BALL_COLS, points);
    const MeshNet net = { points, BALL_COLS, BALL_RINGS, true, stuff, MESH_KEPT + 3 };
    const float letter_m = clampf(radius_m * 0.25f, STONE_LETTER_M, THING_LETTER_M);
    mesh_add_net(&look->things, &net);
    mesh_add_letters(&look->things, &net, (Vec2){ letter_m * 0.6f, letter_m });
}

static void add_sphere(LookScene *look, Vec3 at, float radius_m) {
    if (look->sphere_count < LOOK_SPHERES) {
        look->spheres[look->sphere_count++] =
            (Vec4){ at.x - look->origin.x, at.y - look->origin.y, at.z - look->origin.z, radius_m };
    }
}

static void collect_grass(LookGrass *out, const Grass *grass, float alpha) {
    if (!out->map || out->map_hash != grass->fields_hash) {
        collect_map(out, grass);
    }
    out->awake = grass->sway_rect;
    const GroundGrid *grid = grass->grid;
    const float back_s = (1 - alpha) * SIM_DT_S;
    memset(out->near, 0, NEAR_CELLS * sizeof *out->near);
    memset(out->lean, 0, NEAR_CELLS * sizeof *out->lean);
    if (!grass->is_sown) {
        return;
    }
    const GroundRect rect = ground_clip(grid, out->awake);
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            const int32_t cell = ground_index(grid, ix, iy);
            const int32_t to = ix - out->awake.ix0 + (iy - out->awake.iy0) * GROUND_ACTIVE_COLS;
            out->near[to] = tuft_at(grass, cell);
            const Vec2 way =
                grass->lying[cell] ? grass_way(grass->lying_way[cell]) : (Vec2){ 0, 0 };
            out->lean[to] = (Vec4){ grass->lean_x[to] - back_s * grass->rate_x[to],
                                    grass->lean_y[to] - back_s * grass->rate_y[to], way.x, way.y };
        }
    }
}

/* one cell of sixteen stands for its metre */
static void collect_map(LookGrass *out, const Grass *grass) {
    const GroundGrid *grid = grass->grid;
    const int32_t cols = grid->cols / CELLS_PER_M, rows = grid->rows / CELLS_PER_M;
    if (!out->map || cols != out->cols || rows != out->rows) {
        free(out->map);
        out->map = malloc((size_t)cols * (size_t)rows * sizeof *out->map);
        if (!out->map) { /* the far land stays bare */
            out->cols = out->rows = 0;
            return;
        }
    }
    out->cols = cols;
    out->rows = rows;
    out->map_hash = grass->fields_hash;
    for (int32_t i = 0; i < cols * rows; i++) {
        const int32_t cell = i % cols * CELLS_PER_M + i / cols * CELLS_PER_M * grid->cols;
        out->map[i] = tuft_at(grass, cell);
    }
}

static LookTuft tuft_at(const Grass *grass, int32_t cell) {
    const float lying = grass_lying_share(grass->lying[cell]);
    return (LookTuft){ grass->cover[cell], grass->length_cm[cell], grass->species[cell],
                       (uint8_t)(255 * lying) };
}

/* PERF: the squares round the camera out to GRASS_REACH_M, 24 000 of them; only those in sight
 * reach the card. */
static void collect_tiles(LookScene *look) {
    const Vec3 eye = look->camera.eye;
    const int32_t reach = (int32_t)(GRASS_REACH_M / LOOK_TILE_M);
    const int32_t mid_x = floor_to_i32(eye.x / LOOK_TILE_M);
    const int32_t mid_y = floor_to_i32(eye.y / LOOK_TILE_M);
    look->tile_count = 0;
    for (int32_t dy = -reach; dy <= reach; dy++) {
        for (int32_t dx = -reach; dx <= reach; dx++) {
            const Vec2 corner = { (float)((mid_x + dx) * LOOK_TILE_M),
                                  (float)((mid_y + dy) * LOOK_TILE_M) };
            const float x = corner.x + LOOK_TILE_M / 2.0f, y = corner.y + LOOK_TILE_M / 2.0f;
            if (corner.x < 0 || corner.y < 0 || x > look->terrain->last_x_m ||
                y > look->terrain->last_y_m || dx * dx + dy * dy > reach * reach) {
                continue;
            }
            const Vec3 middle = { x, y, terrain_height(look->terrain, x, y) + 0.5f };
            if (look->tile_count < LOOK_TILES_MAX && is_in_sight(look, middle, TILE_TALL_M)) {
                look->tiles[look->tile_count++] =
                    (LookTile){ x - eye.x, y - eye.y }; /* to sort: from the eye to its middle */
            }
        }
    }
    qsort(look->tiles, (size_t)look->tile_count, sizeof *look->tiles, nearer_first);
    for (int32_t i = 0; i < look->tile_count; i++) {
        look->tiles[i].x = roundf(look->tiles[i].x + eye.x - LOOK_TILE_M / 2.0f);
        look->tiles[i].y = roundf(look->tiles[i].y + eye.y - LOOK_TILE_M / 2.0f);
    }
}

static bool is_in_sight(const LookScene *look, Vec3 middle, float radius_m) {
    const Vec4 p = mat4_point(&look->to_screen, vec3_sub(middle, look->origin));
    const float *m = look->to_screen.m;
    const float per_m_x = sqrtf(m[0] * m[0] + m[4] * m[4] + m[8] * m[8]);
    const float per_m_y = sqrtf(m[1] * m[1] + m[5] * m[5] + m[9] * m[9]);
    return p.w > -radius_m && fabsf(p.x) < p.w + radius_m * (per_m_x + 1) &&
           fabsf(p.y) < p.w + radius_m * (per_m_y + 1);
}

static int nearer_first(const void *a, const void *b) {
    const LookTile *p = a, *q = b;
    const float dp = p->x * p->x + p->y * p->y, dq = q->x * q->x + q->y * q->y;
    return (dp > dq) - (dp < dq);
}

static void collect_wind(LookScene *look, const WindField *wind) {
    look->wind_first_m =
        (Vec2){ (float)wind->first_ix * WIND_CELL_M, (float)wind->first_iy * WIND_CELL_M };
    look->wind_mean_mps = wind->mean_mps;
    for (int32_t i = 0; i < WIND_NODES * WIND_NODES; i++) {
        look->wind[i] =
            wind_at_ref(wind, look->wind_first_m.x + (float)(i % WIND_NODES) * WIND_CELL_M,
                        look->wind_first_m.y + (float)(i / WIND_NODES) * WIND_CELL_M);
    }
}
