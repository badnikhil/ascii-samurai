#include "snow_shelter.h"

#include <math.h>
#include <stdlib.h>

#include "celestial.h"

#define CELLS SNOW_SHELTER_CELLS
#define SUN_HOURS 7         /* from 9 to 15 */
#define SUN_SOUTH_DEG 18.0f /* the sun of late January */
#define SHADE_REACH_M 9.0f  /* no farther from a roof is its shade asked for */
#define ROOF_LEAST_M 1.0f   /* over the ground: a veranda is no roof */
#define UNDER_LEAVES 90     /* a crown lets some of it through */
#define SEAM 0.02f /* two slopes that meet leave no gap at the ridge */
#define NO_ROOF_M -1e9f

typedef struct {
    float *roof_m; /* the highest over a cell, or NO_ROOF_M */
    uint8_t *open;
} Roofs;

static bool find_middle(const SnowAround *around, Vec2 *out_middle_m);
static float roof_over(const SnowAround *around, Vec2 at, float ground_m, uint8_t *out_open);
static uint8_t open_round(const uint8_t *open, int32_t ix, int32_t iy);
static uint8_t sun_at(const Roofs *roofs, int32_t cell, float ground_m);
static void sun_way(int32_t nth, Vec3 *out_way);

void snow_shelter_follow(Snow *snow, const SnowAround *around) {
    const uint32_t key = (uint32_t)around->rain->cover_count * 2 + around->village->is_there;
    Vec2 middle_m;
    if (key == snow->shelter_key || !find_middle(around, &middle_m)) {
        return;
    }
    Roofs roofs = { malloc(CELLS * CELLS * sizeof(float)), malloc(CELLS * CELLS) };
    if (roofs.roof_m && roofs.open) {
        const float half_m = CELLS * SNOW_SHELTER_CELL_M / 2;
        const Vec2 from = { floorf(middle_m.x - half_m), floorf(middle_m.y - half_m) };
        snow->shelter_from_m = from;
        snow->shelter_key = key;
        for (int32_t pass = 0; pass < 2; pass++) { /* first all the roofs, then what they do */
            for (int32_t i = 0; i < CELLS * CELLS; i++) {
                const Vec2 at = { from.x + ((float)(i % CELLS) + 0.5f) * SNOW_SHELTER_CELL_M,
                                  from.y + ((float)(i / CELLS) + 0.5f) * SNOW_SHELTER_CELL_M };
                const float ground_m = terrain_height(around->terrain, at.x, at.y);
                if (pass == 0) {
                    roofs.roof_m[i] = roof_over(around, at, ground_m, &roofs.open[i]);
                } else {
                    snow->shelter[i] =
                        (SnowShelter){ open_round(roofs.open, i % CELLS, i / CELLS),
                                       sun_at(&roofs, i, ground_m) };
                }
            }
        }
    }
    free(roofs.roof_m);
    free(roofs.open);
}

/* ponytail: one square of 128 m, round the village or else round the first cover: a second group
 * of houses would need a second one */
static bool find_middle(const SnowAround *around, Vec2 *out_middle_m) {
    *out_middle_m =
        around->village->is_there ? around->village->middle_m : around->rain->covers[0].at;
    return around->village->is_there || around->rain->cover_count > 0;
}

static float roof_over(const SnowAround *around, Vec2 at, float ground_m, uint8_t *out_open) {
    float top_m = NO_ROOF_M;
    *out_open = UINT8_MAX;
    for (int32_t i = 0; around->village->is_there && i < around->village->house_count; i++) {
        top_m = fmaxf(top_m, house_roof_m(&around->village->houses[i], at));
    }
    if (top_m > ground_m) {
        *out_open = 0;
    }
    for (int32_t i = 0; i < around->rain->cover_count; i++) {
        const RainCover *cover = &around->rain->covers[i];
        const Vec2 off = vec2_sub(at, cover->at);
        const Vec2 part = { off.x / cover->half_m.x, off.y / cover->half_m.y };
        const float out = cover->is_round ? vec2_len(part) : fmaxf(fabsf(part.x), fabsf(part.y));
        const float over_m = cover->top_m + vec2_dot(off, cover->rise);
        if (out < 1 + SEAM && over_m > ground_m + ROOF_LEAST_M) {
            const uint8_t open = cover->surface == RAIN_ON_LEAVES ? UNDER_LEAVES : 0;
            *out_open = open < *out_open ? open : *out_open;
            top_m = fmaxf(top_m, over_m);
        }
    }
    return top_m;
}

/* the wind blows some of it in under the eaves, half a metre or so */
static uint8_t open_round(const uint8_t *open, int32_t ix, int32_t iy) {
    int32_t sum = 0;
    for (int32_t k = 0; k < 9; k++) {
        const int32_t x = ix + k % 3 - 1, y = iy + k / 3 - 1;
        const bool is_inside = x >= 0 && y >= 0 && x < CELLS && y < CELLS;
        sum += is_inside ? open[x + y * CELLS] : UINT8_MAX;
    }
    return (uint8_t)(sum / 9);
}

/* the part of the sun of a winter day that no roof takes */
static uint8_t sun_at(const Roofs *roofs, int32_t cell, float ground_m) {
    float got = 0, all = 0;
    for (int32_t nth = 0; nth < SUN_HOURS; nth++) {
        Vec3 way;
        sun_way(nth, &way);
        const float level = sqrtf(way.x * way.x + way.y * way.y);
        bool is_shaded = false;
        for (float far = SNOW_SHELTER_CELL_M; far < SHADE_REACH_M && !is_shaded;
             far += SNOW_SHELTER_CELL_M) {
            const int32_t x =
                cell % CELLS + (int32_t)lroundf(way.x / level * far / SNOW_SHELTER_CELL_M);
            const int32_t y =
                cell / CELLS + (int32_t)lroundf(way.y / level * far / SNOW_SHELTER_CELL_M);
            is_shaded = x >= 0 && y >= 0 && x < CELLS && y < CELLS &&
                        roofs->roof_m[x + y * CELLS] > ground_m + far * way.z / level;
        }
        all += way.z;
        got += is_shaded ? 0 : way.z;
    }
    return (uint8_t)(UINT8_MAX * got / all);
}

static void sun_way(int32_t nth, Vec3 *out_way) {
    const float south = SUN_SOUTH_DEG * (float)CELESTIAL_RAD_PER_DEG;
    const float site = (float)SITE_LATITUDE_RAD;
    const float turn = 15 * (float)(nth - SUN_HOURS / 2) * (float)CELESTIAL_RAD_PER_DEG;
    *out_way = (Vec3){ -cosf(south) * sinf(turn),
                       -sinf(south) * cosf(site) - cosf(south) * sinf(site) * cosf(turn),
                       -sinf(south) * sinf(site) + cosf(south) * cosf(site) * cosf(turn) };
}

/* between the middles of the cells, as the card does it */
Vec2 snow_shelter_at(const Snow *snow, Vec2 at_m) {
    const float x = (at_m.x - snow->shelter_from_m.x) / SNOW_SHELTER_CELL_M - 0.5f;
    const float y = (at_m.y - snow->shelter_from_m.y) / SNOW_SHELTER_CELL_M - 0.5f;
    if (snow->shelter_key == 0 || !(x >= 0 && y >= 0 && x < CELLS - 1 && y < CELLS - 1)) {
        return (Vec2){ 1, 1 };
    }
    const int32_t ix = (int32_t)x, iy = (int32_t)y;
    const SnowShelter *south = &snow->shelter[ix + iy * CELLS], *north = south + CELLS;
    const float fx = x - (float)ix, fy = y - (float)iy;
    return (Vec2){ lerpf(lerpf((float)south[0].open, (float)south[1].open, fx),
                         lerpf((float)north[0].open, (float)north[1].open, fx), fy) /
                       UINT8_MAX,
                   lerpf(lerpf((float)south[0].sun, (float)south[1].sun, fx),
                         lerpf((float)north[0].sun, (float)north[1].sun, fx), fy) /
                       UINT8_MAX };
}
