#include "lane_roof.h"

#include <math.h>

#include "lane_house.h"
#include "set_build.h"

/* Higher than most and less deep: the camera looks down by 48 degrees, and the eaves must not hide
 * the doors. */
#define EAVE_OUT_M 0.70f
#define GABLE_OUT_M 0.40f
#define SAG_M 0.16f  /* a tiled roof hangs like a cloth */
#define LIFT_M 0.10f /* and rises at both ends */
#define ROOF_COLS 17
#define ROOF_ROWS 7
#define TILE_M 0.165f

const SetWeave LANE_BEAMS = { "==-==~", SET_BEAM, { 0.070f, 0.110f }, 1.4f, 0.20f };
static const SetWeave TILES = { "U", SET_TILE, { TILE_M, TILE_M }, 0.80f, 0.35f };
static const SetWeave TILE_ENDS = { "O@", SET_TILE, { 0.150f, 0.150f }, 1.5f, 0.15f };
static const SetWeave RIDGE_ROWS = { "=", SET_TILE, { 0.100f, 0.085f }, 1.3f, 0.15f };

static void add_roof_sides(LookSet *set);
static void add_ridge_and_eaves(LookSet *set);
static void add_gable_boards(LookSet *set);

/* u: along the ridge as seen from outside; v: from the ridge down to the eaves */
static Vec3 roof_at(float u, float v, bool is_front) {
    const float middle = 0.5f * (LANE_HOUSE_SOUTH_M + LANE_HOUSE_NORTH_M),
                ends = powf(fabsf(2 * u - 1), 5);
    const float half = 0.5f * (LANE_HOUSE_NORTH_M - LANE_HOUSE_SOUTH_M) + EAVE_OUT_M;
    const float x = lerpf(LANE_HOUSE_WEST_M - GABLE_OUT_M, LANE_HOUSE_EAST_M + GABLE_OUT_M,
                          is_front ? u : 1 - u);
    return (Vec3){ x, middle + (is_front ? -half : half) * v,
                   lerpf(LANE_RIDGE_M, LANE_EAVE_M, v) - 4 * SAG_M * v * (1 - v) +
                       LIFT_M * ends * (0.4f + v) };
}

/* Courses of tiles, a row of round ends along the eaves, and a thick ridge with a white line of
 * plaster and a demon's face at each end. */
void lane_roof_build(LookSet *set) {
    add_roof_sides(set);
    add_ridge_and_eaves(set);
    const SetWeave demon = { "@", SET_TILE, { 0.24f, 0.30f }, 1.8f, 0 };
    for (int32_t i = 0; i < 2; i++) {
        const Vec3 at = roof_at((float)i, 0, true);
        set_box(set, vec3_add(at, (Vec3){ -0.12f, -0.20f, -0.06f }),
                vec3_add(at, (Vec3){ 0.12f, 0.16f, 0.46f }), &demon, &demon);
    }
    add_gable_boards(set);
}

static void add_roof_sides(LookSet *set) {
    Vec3 points[ROOF_COLS * ROOF_ROWS];
    for (int32_t side = 0; side < 2; side++) {
        for (int32_t i = 0; i < ROOF_COLS * ROOF_ROWS; i++) {
            points[i] = roof_at((float)(i % ROOF_COLS) / (ROOF_COLS - 1),
                                (float)(i / ROOF_COLS) / (ROOF_ROWS - 1), side == 0);
        }
        if (side == 1) { /* it is never seen, but it throws a shadow */
            mesh_add_net(&set->mesh,
                         &(MeshNet){ points, ROOF_COLS, ROOF_ROWS, false, SET_TILE, MESH_KEPT });
            break;
        }
        const int32_t first = set->mesh.letter_count;
        set_net(set, points, ROOF_COLS, ROOF_ROWS, false, &TILES);
        for (int32_t i = first; i < set->mesh.letter_count; i++) { /* dimmer towards the eaves */
            const float high =
                (set->mesh.letters[i].pos.z - LANE_EAVE_M) / (LANE_RIDGE_M - LANE_EAVE_M);
            set->mesh.letters[i].place.y *= lerpf(0.50f, 1.15f, clampf(high, 0, 1));
        }
    }
}

static void add_ridge_and_eaves(LookSet *set) {
    static const SetWeave LINE = { "-", SET_PLASTER, { 0.100f, 0.060f }, 1.3f, 0.1f };
    Vec3 edge[2 * ROOF_COLS], rows[3][2 * ROOF_COLS], cap[2 * ROOF_COLS];
    for (int32_t col = 0; col < ROOF_COLS; col++) {
        const float u = (float)col / (ROOF_COLS - 1);
        const Vec3 low = roof_at(u, 1, true), high = roof_at(u, 0, true);
        edge[col] = vec3_add(low, (Vec3){ 0, -0.03f, 0.04f });
        edge[col + ROOF_COLS] = vec3_add(low, (Vec3){ 0, -0.03f, -0.11f });
        const float up_m[4] = { 0.30f, 0.20f, 0.14f, -0.06f };
        for (int32_t i = 0; i < 3; i++) {
            const float out = 0.13f + (i == 2 ? 0.03f : 0);
            rows[i][col] = vec3_add(high, (Vec3){ 0, -out, up_m[i] });
            rows[i][col + ROOF_COLS] = vec3_add(high, (Vec3){ 0, -out, up_m[i + 1] });
        }
        cap[col] = vec3_add(high, (Vec3){ 0, 0.13f, 0.30f });
        cap[col + ROOF_COLS] = vec3_add(high, (Vec3){ 0, -0.13f, 0.30f });
    }
    set_net(set, edge, ROOF_COLS, 2, false, &TILE_ENDS);
    set_net(set, cap, ROOF_COLS, 2, false, &RIDGE_ROWS);
    set_net(set, rows[0], ROOF_COLS, 2, false, &RIDGE_ROWS);
    set_net(set, rows[1], ROOF_COLS, 2, false, &LINE);
    set_net(set, rows[2], ROOF_COLS, 2, false, &RIDGE_ROWS);
}

/* the boards that close the gable, along the slope */
static void add_gable_boards(LookSet *set) {
    for (int32_t half = 0; half < 2; half++) {
        Vec3 barge[2 * ROOF_ROWS];
        for (int32_t row = 0; row < ROOF_ROWS; row++) {
            const float v = (float)row / (ROOF_ROWS - 1);
            const float along = half == 0 ? 1 - v : v;
            const Vec3 at = half == 0 ? roof_at(1, along, false) : roof_at(0, along, true);
            barge[row] = vec3_add(at, (Vec3){ -0.02f, 0, 0.02f });
            barge[row + ROOF_ROWS] = vec3_add(at, (Vec3){ -0.02f, 0, -0.20f });
        }
        set_net(set, barge, ROOF_ROWS, 2, false, &LANE_BEAMS);
    }
}
