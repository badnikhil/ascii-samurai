#include "look_grass.h"

#include <stdlib.h>
#include <string.h>

#include "look_scene.h"

#define GRASS_REACH_M 70.0f /* from under the camera: past the upper edge of the widest picture */
#define TILE_TALL_M 3.0f    /* a tile counts as in sight when this is: for hills and blades */
#define TILE_DROP_M 60.0f   /* so far below the camera or over it is the land it sees */

typedef struct { /* the sides of the picture, to ask what is in it */
    Vec3 fwd, right, up;
    float across, over; /* tangents of half the angles of view */
    float slack_m;      /* a tile is not a point */
} Sight;

static void collect_map(LookGrass *out, const Grass *grass);
static LookTuft tuft_at(const LookGrass *look, const Grass *grass, int32_t cell);
static int16_t lean_code(float rad);
static void add_tile(LookScene *look, const Sight *sight, Vec2 middle);
static Sight sight_of(const LookScene *look);

void look_grass_collect(LookGrass *out, const Grass *grass, float alpha) {
    if (!out->map || out->map_hash != grass->fields_hash) {
        collect_map(out, grass);
    }
    out->awake = grass->sway_rect;
    memset(out->near, 0, LOOK_NEAR_CELLS * sizeof *out->near);
    memset(out->lean, 0, LOOK_NEAR_CELLS * sizeof *out->lean);
    if (!grass->is_sown) {
        return;
    }
    const float back_s = (1 - alpha) * SIM_DT_S;
    const GroundRect rect = ground_clip(grass->grid, out->awake);
    const int32_t count = rect.ix1 - rect.ix0;
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        const int32_t cell = ground_index(grass->grid, rect.ix0, iy);
        const int32_t to = rect.ix0 - out->awake.ix0 + (iy - out->awake.iy0) * GROUND_ACTIVE_COLS;
        for (int32_t i = 0; i < count; i++) {
            out->near[to + i] = tuft_at(out, grass, cell + i);
        }
        for (int32_t i = 0; i < count; i++) {
            const float x = grass->lean_x[to + i] - back_s * grass->rate_x[to + i];
            const float y = grass->lean_y[to + i] - back_s * grass->rate_y[to + i];
            out->lean[to + i] = (LookLean){ lean_code(x), lean_code(y) };
        }
    }
}

void look_tiles_collect(LookScene *look) {
    const Vec3 eye = look->camera.eye, fwd = look->camera.fwd;
    const Sight sight = sight_of(look);
    const int32_t reach = (int32_t)(GRASS_REACH_M / LOOK_TILE_M);
    const int32_t mid_x = floor_to_i32(eye.x / LOOK_TILE_M);
    const int32_t mid_y = floor_to_i32(eye.y / LOOK_TILE_M);
    /* PERF: from near to far: what a blade hides need not be drawn. The card's time for the grass
     * was a sixth longer the other way round. */
    const bool goes_by_x = fabsf(fwd.x) > fabsf(fwd.y);
    const int32_t to_x = fwd.x < 0 ? -1 : 1, to_y = fwd.y < 0 ? -1 : 1;
    look->tile_count = look->near_tiles = 0;
    for (int32_t far = -reach; far <= reach; far++) {
        const int32_t half = (int32_t)sqrtf((float)(reach * reach - far * far));
        for (int32_t aside = -half; aside <= half; aside++) {
            const int32_t dx = to_x * (goes_by_x ? far : aside);
            const int32_t dy = to_y * (goes_by_x ? aside : far);
            add_tile(look, &sight,
                     (Vec2){ (float)((mid_x + dx) * LOOK_TILE_M) + LOOK_TILE_M / 2.0f,
                             (float)((mid_y + dy) * LOOK_TILE_M) + LOOK_TILE_M / 2.0f });
        }
    }
}

/* the tile round that place, if any of it is in the picture */
static void add_tile(LookScene *look, const Sight *sight, Vec2 middle) {
    const Terrain *land = look->terrain;
    const Vec3 eye = look->camera.eye;
    Vec3 way = { middle.x - eye.x, middle.y - eye.y, 0 };
    const float aside_m = fabsf(vec3_dot(way, sight->right));
    const float level_m = vec3_dot(way, sight->fwd);
    if (aside_m > sight->across * (fabsf(level_m) + TILE_DROP_M) + sight->slack_m || middle.x < 0 ||
        middle.y < 0 || middle.x > land->last_x_m || middle.y > land->last_y_m) {
        return;
    }
    way.z = terrain_height(land, middle.x, middle.y) + 0.5f - eye.z;
    const float ahead_m = vec3_dot(way, sight->fwd);
    if (ahead_m < -TILE_TALL_M || aside_m > sight->across * ahead_m + sight->slack_m ||
        fabsf(vec3_dot(way, sight->up)) > sight->over * ahead_m + sight->slack_m ||
        look->tile_count == LOOK_TILES_MAX) {
        return;
    }
    look->tiles[look->tile_count++] =
        (LookTile){ middle.x - LOOK_TILE_M / 2.0f, middle.y - LOOK_TILE_M / 2.0f };
    if (ahead_m - TILE_TALL_M < (float)GRASS_FAR_M) {
        look->near_tiles = look->tile_count;
    }
}

uint8_t look_grass_share_cut(const Grass *grass, int32_t cell) {
    const int32_t full_cm = grass->max_length_cm[cell], cm = grass->length_cm[cell];
    return cm < full_cm ? (uint8_t)(UINT8_MAX * (full_cm - cm) / full_cm) : 0;
}

/* one cell of sixteen stands for its metre */
static void collect_map(LookGrass *out, const Grass *grass) {
    const GroundGrid *grid = grass->grid;
    const int32_t cols = grid->cols / LOOK_CELLS_PER_M, rows = grid->rows / LOOK_CELLS_PER_M;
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
        const int32_t cell = i % cols * LOOK_CELLS_PER_M + i / cols * LOOK_CELLS_PER_M * grid->cols;
        out->map[i] = tuft_at(out, grass, cell);
    }
}

static LookTuft tuft_at(const LookGrass *look, const Grass *grass, int32_t cell) {
    const uint8_t lying = look->lying_share[grass->lying[cell]];
    const uint8_t cut = look_grass_share_cut(grass, cell);
    const bool is_stubble = cut > UINT8_MAX / 3; /* too short and stiff to be trodden flat */
    return is_stubble || lying == 0
               ? (LookTuft){ grass->cover[cell], grass->length_cm[cell], cut, 0 }
               : (LookTuft){ grass->cover[cell], grass->length_cm[cell], grass->lying_way[cell],
                             lying };
}

static int16_t lean_code(float rad) {
    const float part = rad * (1 / LOOK_LEAN_MAX_RAD);
    return (int16_t)(32767.0f * (part > 1 ? 1 : part < -1 ? -1 : part));
}

static Sight sight_of(const LookScene *look) {
    const float over = look->camera.half_view, across = over * look->aspect;
    return (Sight){ look->camera.fwd,          look->camera.right, look->camera.up, across, over,
                    TILE_TALL_M * (1 + across) };
}
