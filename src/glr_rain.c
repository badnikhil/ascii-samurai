#include "glr_rain.h"

#include <math.h>
#include <string.h>

#include "glr_gl.h"

#define TILE_M (RAIN_BOX_M / 2) /* the rain is drawn in squares, those that are in the picture */
#define TILES_ASIDE 4           /* so many at most beside hers */
#define USUAL_M 24.0f           /* farther off there are fewer signs to a square, nearer more */
#define NEAR_MOST 4.0f
#define SLANTS_M 3.0f /* a drop may be so far beside its square */
#define DOWNPOUR_MM_H 20.0f
#define MORE_SIGNS_POWER 0.17f /* by eye: harder rain has more signs */
#define FAR_FROM_MM_H 7.0f
#define DRIPS_APART_M 0.09f /* as in rain.glsl */
#define SEEN_FROM_MM_H 0.02f

/* as in rain.glsl */
typedef enum { VEIL, STREAKS, LANDING, RINGS, FAR, DRIP, ON_HER, PASSING, FOOT, PRINT, PARTS } Part;
/* by eye: in a downpour, in a square or in all; and the letters of each */
static const float MOST[PARTS] = { 7700, 3300, 3300, 1300, 9000, 0, 18, 90, 0, 0 };
static const int32_t LETTERS[PARTS] = { 1, 4, 5, 16, 4, 4, 3, 5, 26, 13 };
#define LETTERS_MOST 26
#define PRINT_LASTS_S 180.0f /* three hours of the calendar */
#define SEA_NEAR_M 1.0f
#define FEET 4                /* as in rain.glsl */
#define FOOT_LIVES_S 0.7f     /* as in rain.glsl */
#define LEAVES_HOLD_MM3 20000 /* a crown with so much in it, as RainCover.held_mm3, drips most */
#define LEAVES_DRIPS 14       /* at most, under one crown */

#define NO_THING -1e6f

static struct {
    GLuint vao, corners;
    float tops[RAIN_CELLS * RAIN_CELLS][2];
    /* The house and the garden as they are drawn: the height in the world of the topmost thing in
     * each cell, from the cell set_ix, set_iy on, so that drops burst on what is seen; NO_THING:
     * none. ponytail: a set wider than RAIN_BOX_M is cut off; none is. */
    float set_m[RAIN_CELLS * RAIN_CELLS];
    int32_t set_ix, set_iy;
    bool has_set;
    void (*set_by)(LookSet *set); /* which one it is; NULL: none */
} R;

static void map_set(const LookSet *set);
static void map_triangle(const Vec3 corners[3]);
static float set_height_m(int32_t ix, int32_t iy);
static void upload_tops(const Rain *rain);
static void set_rain(uint32_t program, const LookScene *look);
static void draw_part(uint32_t program, Part part, int32_t count);
static void draw_tiles(uint32_t program, const LookScene *look, float share);
static bool has_water(const LookScene *look, Vec2 corner_m);
static void draw_prints(uint32_t program, const LookScene *look);
static void draw_drips(uint32_t program, const LookScene *look);
static void draw_feet(uint32_t program, const LookScene *look);
static bool is_over(const Rain *rain);
static float leaves_drips(const RainCover *crown);
static bool is_in_picture(const LookScene *look, Vec2 corner_m);

void glr_rain_init(void) {
    uint16_t corners[LETTERS_MOST * 6];
    for (int32_t i = 0; i < LETTERS_MOST * 6; i++) {
        static const uint16_t OF_QUAD[6] = { 0, 1, 2, 0, 2, 3 };
        corners[i] = (uint16_t)(i / 6 * 4 + OF_QUAD[i % 6]);
    }
    glGenVertexArrays(1, &R.vao);
    glGenBuffers(1, &R.corners);
    glBindVertexArray(R.vao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, R.corners);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof corners, corners, GL_STATIC_DRAW);
}

void glr_rain_draw(uint32_t program, const LookScene *look, float share) {
    const float rate = look->rain->rate_mm_h;
    const float much = fminf(powf(rate / DOWNPOUR_MM_H, MORE_SIGNS_POWER), 1.4f);
    glUseProgram(program);
    glBindVertexArray(R.vao);
    draw_prints(program, look);
    if (!look->rain->has_map || is_over(look->rain)) {
        return;
    }
    if (!R.has_set || R.set_by != look->dressed_by) {
        R.has_set = true;
        R.set_by = look->dressed_by;
        map_set(&look->set);
    }
    upload_tops(look->rain);
    set_rain(program, look);
    draw_drips(program, look);
    draw_feet(program, look);
    if (rate < SEEN_FROM_MM_H) {
        return;
    }
    draw_tiles(program, look, share);
    draw_part(program, ON_HER, (int32_t)ceilf(MOST[ON_HER] * much));
    draw_part(program, PASSING, (int32_t)(MOST[PASSING] * much));
}

/* nothing falls, drips or splashes any more */
static bool is_over(const Rain *rain) {
    for (int32_t i = 0; i < rain->cover_count; i++) {
        if (rain->covers[i].surface != RAIN_ON_ROOF && leaves_drips(&rain->covers[i]) >= 1) {
            return false;
        }
    }
    const uint32_t last = rain->landings[(rain->landed - 1) % RAIN_LANDINGS].step;
    return rain->rate_mm_h < SEEN_FROM_MM_H &&
           (rain->landed == 0 || (float)(rain->step - last) > FOOT_LIVES_S * SIM_HZ);
}

static float leaves_drips(const RainCover *crown) {
    return fminf(crown->held_mm3 / LEAVES_HOLD_MM3, 1) * LEAVES_DRIPS;
}

static void map_set(const LookSet *set) {
    const SolidMesh *mesh = &set->mesh;
    Vec2 low = { 1e6f, 1e6f };
    for (int32_t i = 0; i < mesh->vertex_count; i++) {
        low.x = fminf(low.x, set->at.x + mesh->vertices[i].pos.x);
        low.y = fminf(low.y, set->at.y + mesh->vertices[i].pos.y);
    }
    R.set_ix = floor_to_i32(low.x / RAIN_CELL_M);
    R.set_iy = floor_to_i32(low.y / RAIN_CELL_M);
    for (int32_t i = 0; i < RAIN_CELLS * RAIN_CELLS; i++) {
        R.set_m[i] = NO_THING;
    }
    for (int32_t i = 0; i + 2 < mesh->index_count; i += 3) {
        Vec3 corners[3];
        for (int32_t k = 0; k < 3; k++) {
            corners[k] = vec3_add(set->at, mesh->vertices[mesh->indices[i + k]].pos);
        }
        map_triangle(corners);
    }
}

/* the cells whose middle lies under it */
static void map_triangle(const Vec3 corners[3]) {
    const Vec3 a = corners[0], b = corners[1], c = corners[2];
    const float twice = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y); /* its area */
    if (fabsf(twice) < 1e-7f) {
        return; /* upright */
    }
    const int32_t ix1 = floor_to_i32(fmaxf(a.x, fmaxf(b.x, c.x)) / RAIN_CELL_M) - R.set_ix;
    const int32_t iy1 = floor_to_i32(fmaxf(a.y, fmaxf(b.y, c.y)) / RAIN_CELL_M) - R.set_iy;
    const int32_t ix0 = floor_to_i32(fminf(a.x, fminf(b.x, c.x)) / RAIN_CELL_M) - R.set_ix;
    const int32_t iy0 = floor_to_i32(fminf(a.y, fminf(b.y, c.y)) / RAIN_CELL_M) - R.set_iy;
    for (int32_t iy = iy0; iy <= iy1 && iy < RAIN_CELLS; iy++) {
        for (int32_t ix = ix0; ix <= ix1 && ix < RAIN_CELLS; ix++) {
            const float x = ((float)(R.set_ix + ix) + 0.5f) * RAIN_CELL_M - a.x;
            const float y = ((float)(R.set_iy + iy) + 0.5f) * RAIN_CELL_M - a.y;
            const float to_b = (x * (c.y - a.y) - y * (c.x - a.x)) / twice;
            const float to_c = (y * (b.x - a.x) - x * (b.y - a.y)) / twice;
            float *top_m = &R.set_m[ix + iy * RAIN_CELLS];
            if (to_b >= 0 && to_c >= 0 && to_b + to_c <= 1) {
                *top_m = fmaxf(*top_m, a.z + to_b * (b.z - a.z) + to_c * (c.z - a.z));
            }
        }
    }
}

static float set_height_m(int32_t ix, int32_t iy) {
    ix -= R.set_ix;
    iy -= R.set_iy;
    const bool is_inside = ix >= 0 && iy >= 0 && ix < RAIN_CELLS && iy < RAIN_CELLS;
    return is_inside ? R.set_m[ix + iy * RAIN_CELLS] : NO_THING;
}

/* PERF: 128 KB each frame; only when Rain has mapped new cells, if it ever counts */
static void upload_tops(const Rain *rain) {
    for (int32_t i = 0; i < RAIN_CELLS * RAIN_CELLS; i++) {
        const bool is_floor = rain->floor_m[i] >= rain->cover_m[i];
        const int32_t ix = i % RAIN_CELLS, iy = i / RAIN_CELLS;
        const float seen_m =
            set_height_m(rain->first_ix + ((ix - rain->first_ix) & (RAIN_CELLS - 1)),
                         rain->first_iy + ((iy - rain->first_iy) & (RAIN_CELLS - 1)));
        const uint8_t surface =
            is_floor ? rain->floor_surface[i] : (uint8_t)rain->covers[rain->cover_id[i]].surface;
        /* the sim's solid things are posts and walls with flat tops: what is drawn says it better
         */
        const bool is_drawn = seen_m > NO_THING && surface == RAIN_ON_SOLID;
        const bool is_seen = is_drawn || seen_m > rain->highest_m[i];
        R.tops[i][0] = is_seen ? seen_m : rain->highest_m[i];
        R.tops[i][1] = is_seen && surface != RAIN_ON_LEAVES ? RAIN_ON_SOLID : surface;
    }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG32F, RAIN_CELLS, RAIN_CELLS, 0, GL_RG, GL_FLOAT, R.tops);
}

static void set_rain(uint32_t program, const LookScene *look) {
    const Rain *rain = look->rain;
    glUniform4f(glGetUniformLocation(program, "uRain"), rain->rate_mm_h, rain->slant.x,
                rain->slant.y, rain->base_m - look->origin.z);
    glUniform4f(glGetUniformLocation(program, "uTopsAt"),
                (float)rain->first_ix * RAIN_CELL_M - look->origin.x,
                (float)rain->first_iy * RAIN_CELL_M - look->origin.y, RAIN_BOX_M, 1 / RAIN_CELL_M);
}

static void draw_part(uint32_t program, Part part, int32_t count) {
    glUniform1i(glGetUniformLocation(program, "uKind"), part);
    glDrawElementsInstanced(GL_TRIANGLES, LETTERS[part] * 6, GL_UNSIGNED_SHORT, NULL, count);
}

static void draw_tiles(uint32_t program, const LookScene *look, float share) {
    const float rate = look->rain->rate_mm_h;
    const float near = USUAL_M / vec3_len(vec3_sub(look->camera.eye, look->her));
    const float signs = share * fminf(near < 1 ? near * near : powf(near, 1.5f), NEAR_MOST);
    const float much = signs * fminf(powf(rate / DOWNPOUR_MM_H, MORE_SIGNS_POWER), 1.4f);
    const float hard = clampf((rate - FAR_FROM_MM_H) / (DOWNPOUR_MM_H - FAR_FROM_MM_H), 0, 1);
    const int32_t first_x = floor_to_i32(look->her.x / TILE_M) - TILES_ASIDE;
    const int32_t first_y = floor_to_i32(look->her.y / TILE_M) - TILES_ASIDE;
    for (int32_t i = 0; i < (2 * TILES_ASIDE + 1) * (2 * TILES_ASIDE + 1); i++) {
        const int32_t ix = first_x + i % (2 * TILES_ASIDE + 1);
        const int32_t iy = first_y + i / (2 * TILES_ASIDE + 1);
        const Vec2 corner = { (float)ix * TILE_M, (float)iy * TILE_M };
        if (!is_in_picture(look, corner)) {
            continue;
        }
        glUniform4f(glGetUniformLocation(program, "uTile"), corner.x - look->origin.x,
                    corner.y - look->origin.y, TILE_M, (float)((ix & 255) + (iy & 255) * 256));
        draw_part(program, VEIL, (int32_t)(MOST[VEIL] * much));
        draw_part(program, STREAKS, (int32_t)(MOST[STREAKS] * much * much / signs));
        draw_part(program, LANDING, (int32_t)(MOST[LANDING] * much));
        if (has_water(look, corner)) {
            draw_part(program, RINGS, (int32_t)(MOST[RINGS] * signs * lerpf(1, 0.35f, hard)));
        }
        draw_part(program, FAR, (int32_t)(MOST[FAR] * hard * signs));
    }
}

/* ponytail: the edges run east-west, as in rain.c */
static void draw_drips(uint32_t program, const LookScene *look) {
    const Rain *rain = look->rain;
    for (int32_t i = 0; i < rain->cover_count; i++) {
        const RainCover *roof = &rain->covers[i];
        const bool is_roof = roof->surface == RAIN_ON_ROOF;
        const float drips = is_roof ? 2 * roof->half_m.x / DRIPS_APART_M : leaves_drips(roof);
        if (drips < 1 || (is_roof && rain->rate_mm_h < SEEN_FROM_MM_H)) {
            continue;
        }
        const float down_m = !is_roof ? 0 : roof->rise.y > 0 ? -roof->half_m.y : roof->half_m.y;
        glUniform1f(glGetUniformLocation(program, "uDeep"), is_roof ? 0 : roof->half_m.y);
        glUniform4f(glGetUniformLocation(program, "uEdge"),
                    roof->at.x - roof->half_m.x - look->origin.x,
                    roof->at.x + roof->half_m.x - look->origin.x,
                    roof->at.y + down_m * 1.04f - look->origin.y,
                    roof->top_m + down_m * roof->rise.y - look->origin.z);
        draw_part(program, DRIP, (int32_t)drips);
    }
}

/* the last landings, newest first, as long as a splash can still be seen */
static void draw_feet(uint32_t program, const LookScene *look) {
    const Rain *rain = look->rain;
    Vec4 feet[FEET];
    int32_t count = 0;
    for (uint32_t back = 1; back <= RAIN_LANDINGS && back <= rain->landed && count < FEET; back++) {
        const RainLanding *one = &rain->landings[(rain->landed - back) % RAIN_LANDINGS];
        const float age_s = fmaxf((float)(rain->step - one->step) / SIM_HZ - look->back_s, 0);
        if (age_s > FOOT_LIVES_S) {
            break;
        }
        if (one->surface == RAIN_BY_FOOT) {
            const Vec3 at = vec3_sub(one->at, look->origin);
            feet[count++] = (Vec4){ at.x, at.y, at.z, age_s };
        }
    }
    if (count > 0) {
        glUniform4fv(glGetUniformLocation(program, "uFeet"), count, &feet[0].x);
        draw_part(program, FOOT, count);
    }
}

/* a pond, a puddle or the sea in the square */
static bool has_water(const LookScene *look, Vec2 corner_m) {
    const Vec4 pond = look->set.pond;
    const Vec2 away = { look->set.at.x + pond.x - corner_m.x - TILE_M / 2,
                        look->set.at.y + pond.y - corner_m.y - TILE_M / 2 };
    if (pond.z > 0 && fabsf(away.x) < pond.z * 1.2f + TILE_M / 2 &&
        fabsf(away.y) < pond.w * 1.2f + TILE_M / 2) {
        return true;
    }
    const float middle_m =
        terrain_height(look->terrain, corner_m.x + TILE_M / 2, corner_m.y + TILE_M / 2);
    if (middle_m < look->terrain->sea_level_m + SEA_NEAR_M) {
        return true;
    }
    const GroundRect awake = look->grass.awake;
    const GroundRect tile = ground_rect_intersect(
        ground_rect_covering(corner_m, (Vec2){ corner_m.x + TILE_M, corner_m.y + TILE_M }), awake);
    for (int32_t iy = tile.iy0; look->has_puddles && iy < tile.iy1; iy++) {
        for (int32_t ix = tile.ix0; ix < tile.ix1; ix++) {
            if (look->wet[ix - awake.ix0 + (iy - awake.iy0) * GROUND_ACTIVE_COLS].depth > 0) {
                return true;
            }
        }
    }
    return false;
}

static void draw_prints(uint32_t program, const LookScene *look) {
    const Puddles *puddles = look->puddles;
    Vec4 prints[PUDDLES_PRINTS];
    int32_t count = 0;
    for (uint32_t i = 0; i < PUDDLES_PRINTS && i < puddles->printed; i++) {
        const PuddlesPrint *one = &puddles->prints[i];
        const float age_s = (float)(look->rain->step - one->step) / SIM_HZ;
        const float fresh = puddles_wetness_at(puddles, (Vec2){ one->at.x, one->at.y }) *
                            (1 - age_s / PRINT_LASTS_S);
        if (fresh > 0) {
            prints[count++] = (Vec4){ one->at.x - look->origin.x, one->at.y - look->origin.y,
                                      one->heading_rad, fresh };
        }
    }
    if (count > 0) {
        glUniform4fv(glGetUniformLocation(program, "uPrints"), count, &prints[0].x);
        draw_part(program, PRINT, count);
    }
}

/* unless all of the square, as high as the rain, lies beyond one side of the picture */
static bool is_in_picture(const LookScene *look, Vec2 corner_m) {
    const OrbitView *view = &look->camera;
    const float over = ORBIT_HALF_VIEW, across = over * look->aspect;
    int32_t beyond[4] = { 0 };
    for (int32_t i = 0; i < 8; i++) {
        const Vec3 at = { corner_m.x + ((i & 1) ? TILE_M + SLANTS_M : -SLANTS_M),
                          corner_m.y + ((i & 2) ? TILE_M + SLANTS_M : -SLANTS_M),
                          look->rain->base_m + ((i & 4) ? RAIN_HIGH_M : -SLANTS_M) };
        const Vec3 way = vec3_sub(at, view->eye);
        const float far = vec3_dot(way, view->fwd);
        const float x = vec3_dot(way, view->right), y = vec3_dot(way, view->up);
        beyond[0] += x > far * across;
        beyond[1] += x < -far * across;
        beyond[2] += y > far * over;
        beyond[3] += y < -far * over;
    }
    return beyond[0] < 8 && beyond[1] < 8 && beyond[2] < 8 && beyond[3] < 8;
}

void glr_rain_shutdown(void) {
    glDeleteVertexArrays(1, &R.vao);
    glDeleteBuffers(1, &R.corners);
    memset(&R, 0, sizeof R);
}
