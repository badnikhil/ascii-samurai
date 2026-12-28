/* where cloth hangs in a village: worked out from its houses and ways, so that its layout stays as
 * it is */
#include <math.h>

#include "hash.h"
#include "village.h"

#define ROD_HALF_M 0.95f
#define ROD_UNDER_EAVES_M 0.08f
#define ROD_IN_M 0.10f /* so far inside the edge of the roof */
#define UNDER_ROOF 0.45f
#define SALT 0x6e6f72u
#define SHARE_WITH_CURTAIN 0.7f
#define BANNER_TALL_M 4.3f
#define BANNERS_APART_M 3.4f /* along the way, on each side */
#define BESIDE_WAY_M 1.9f
#define STREET_REACH_M 34.0f
#define FENCE_BEHIND_M 0.55f /* so far behind the banners of the street */
#define WASHING_HALF_M 1.55f
#define WASHING_UP_M 1.95f
#define WASHINGS_MAX 3
#define TENT_HALF_M 1.95f
#define TENT_UP_M 2.0f
#define TENT_FROM_MIDDLE_M (VILLAGE_SQUARE_M + 2.4f)
/* of the torii in village_yard.c */
#define ROPE_HALF_M 1.63f
#define ROPE_UP_M 2.82f
#define ROPE_BEFORE_M 0.20f

typedef struct {
    Village *village;
    MappedLand land;
} Yard;

static void add_street(const Yard *yard);
static void add_curtain(const Yard *yard, const House *house);
static bool add_washing(const Yard *yard, const House *house);
static void add_tent(const Yard *yard);

static float ground_at(const Yard *yard, Vec2 at) {
    return terrain_height(yard->land.terrain, at.x, at.y);
}

static void add(const Yard *yard, Hanging what) {
    Village *village = yard->village;
    if (village->hanging_count < VILLAGE_HANGINGS_MAX) {
        what.seed = (uint32_t)village->hanging_count + 1;
        village->hangings[village->hanging_count++] = what;
    }
}

static void add_banner(const Yard *yard, Vec2 at) {
    const float ground = ground_at(yard, at);
    add(yard, (Hanging){ .kind = HANGING_BANNER,
                         .at = { at.x, at.y, ground },
                         .tall_m = BANNER_TALL_M,
                         .floor_m = ground,
                         .open = 1 });
}

/* on two posts of its own; false when something else is in the way */
static bool add_line(const Yard *yard, Vec2 at, Hanging what) {
    const Vec2 along = { cosf(what.turn_rad) * what.half_m, sinf(what.turn_rad) * what.half_m };
    for (int32_t end = -1; end <= 1; end++) {
        if (village_covers(yard->village, vec2_add(at, vec2_scale(along, (float)end)), 0.7f)) {
            return false;
        }
    }
    what.floor_m = ground_at(yard, at);
    what.at = (Vec3){ at.x, at.y, what.floor_m + what.tall_m };
    add(yard, what);
    return true;
}

void village_hang_cloth(Village *village, MappedLand land) {
    const Yard yard = { village, land };
    if (!village->is_there) {
        return;
    }
    if (village->has_torii) {
        const Plot *torii = &village->torii;
        const Vec2 rope = plot_to_world(torii, (Vec2){ 0, -ROPE_BEFORE_M });
        const float ground = ground_at(&yard, torii->at_m);
        add(&yard, (Hanging){ .kind = HANGING_ROPE,
                              .at = { rope.x, rope.y, ground + ROPE_UP_M },
                              .turn_rad = torii->turn_rad,
                              .half_m = ROPE_HALF_M,
                              .floor_m = ground,
                              .open = 1 });
        add_banner(&yard, plot_to_world(torii, (Vec2){ -torii->half_m.x - 1.1f, -1.6f }));
        add_banner(&yard, plot_to_world(torii, (Vec2){ torii->half_m.x + 1.1f, -1.6f }));
        add_street(&yard);
    }
    int32_t washings = 0;
    for (int32_t i = 0; i < village->house_count; i++) {
        const House *house = &village->houses[i];
        if (house->kind == HOUSE_STORE) {
            continue;
        }
        if (house->kind == HOUSE_LARGE ||
            hash_unit(0, (int32_t)SALT, house->seed) < SHARE_WITH_CURTAIN) {
            add_curtain(&yard, house);
        }
        if (house->kind == HOUSE_LARGE) { /* on the side of the steps without barrels */
            const HouseParts parts = house_parts(house, land.terrain);
            const Vec2 beside = { parts.steps_from_m.x + (house->door ? -1.7f : 1.7f),
                                  parts.steps_from_m.y - 0.9f };
            add_banner(&yard, plot_to_world(&house->walls, beside));
        } else if (washings < WASHINGS_MAX) {
            washings += add_washing(&yard, house);
        }
    }
    add_tent(&yard);
}

/* the way that goes through the torii; NULL: none does */
static const PathSpan *way_through_torii(const Yard *yard) {
    const Biomes *map = yard->land.biomes;
    const PathSpan *best = NULL;
    float best_m = 2.5f;
    for (int32_t p = 0; p < PLACE_COUNT; p++) {
        for (int32_t i = 0; i < map->paths[p].count; i++) {
            const Vec2 at = map->path_points[map->paths[p].first + i];
            const float far_m = vec2_len(vec2_sub(at, yard->village->torii.at_m));
            if (far_m < best_m) {
                best_m = far_m;
                best = &map->paths[p];
            }
        }
    }
    return best;
}

/* only where nothing else is in the way */
static void add_fence(const Yard *yard, Vec2 from, Vec2 to) {
    enum { LOOKS = 9 };
    bool is_free = true;
    for (int32_t i = 0; i < LOOKS; i++) {
        const Vec2 at = vec2_lerp(from, to, (float)i / (LOOKS - 1));
        is_free = is_free && !village_covers(yard->village, at, 0.2f);
    }
    if (is_free) {
        village_stand_fence(yard->village, from, to);
    }
}

/* Pairs of banners on both sides of it, from the square to the torii. Between the last two on its
 * left a fence runs behind them, where the grass stands high. */
static void add_street(const Yard *yard) {
    const Village *village = yard->village;
    const PathSpan *way = way_through_torii(yard);
    const float torii_m = vec2_len(vec2_sub(village->torii.at_m, village->middle_m));
    float since_m = BANNERS_APART_M;
    Vec2 behind_m[2] = { { 0, 0 } }; /* the last two banners on the left, the last first */
    int32_t on_left = 0;
    for (int32_t i = 1; way && i < way->count; i++) {
        const Vec2 *point = &yard->land.biomes->path_points[way->first + i];
        const Vec2 leg = vec2_sub(point[0], point[-1]);
        const float from_m = vec2_len(vec2_sub(point[0], village->middle_m));
        since_m += vec2_len(leg);
        if (from_m > fminf(torii_m - BANNERS_APART_M, STREET_REACH_M) ||
            since_m < BANNERS_APART_M || vec2_len(leg) < 0.1f) {
            continue;
        }
        const Vec2 aside = vec2_scale(vec2_norm((Vec2){ -leg.y, leg.x }), BESIDE_WAY_M);
        for (int32_t side = -1; side <= 1; side += 2) {
            const Vec2 at = vec2_add(point[0], vec2_scale(aside, (float)side));
            if (!village_covers(village, at, 0.3f)) {
                add_banner(yard, at);
                since_m = 0;
                if (side > 0) {
                    behind_m[1] = behind_m[0];
                    behind_m[0] =
                        vec2_add(at, vec2_scale(aside, FENCE_BEHIND_M / BESIDE_WAY_M));
                    on_left++;
                }
            }
        }
    }
    if (on_left > 1) {
        add_fence(yard, behind_m[1], behind_m[0]);
    }
}

/* from the beam at the edge of the eaves, over the steps to the door */
static void add_curtain(const Yard *yard, const House *house) {
    const HouseParts parts = house_parts(house, yard->land.terrain);
    const float ceiling_m = house->wall_top_m - house->eave_out_m * house->roof_rise;
    const float out_m = house->walls.half_m.y + house->eave_out_m - ROD_IN_M;
    const Vec2 at = plot_to_world(&house->walls, (Vec2){ parts.steps_from_m.x, -out_m });
    add(yard, (Hanging){ .kind = HANGING_CURTAIN,
                         .at = { at.x, at.y, ceiling_m - ROD_UNDER_EAVES_M },
                         .turn_rad = house->walls.turn_rad,
                         .half_m = ROD_HALF_M,
                         .floor_m = house->floor_m,
                         .open = UNDER_ROOF });
}

/* at the back of a farm or beside it, where nothing else is */
static bool add_washing(const Yard *yard, const House *house) {
    const Vec2 half = house->walls.half_m;
    const Vec2 tries[] = { { 0, half.y + 2.4f },
                           { -0.5f * half.x, half.y + 2.8f },
                           { half.x + 3.0f, 0.4f * half.y },
                           { -half.x - 3.4f, 0.4f * half.y } };
    bool is_hung = false;
    for (size_t i = 0; i < sizeof tries / sizeof tries[0] && !is_hung; i++) {
        is_hung = add_line(yard, plot_to_world(&house->walls, tries[i]),
                           (Hanging){ .kind = HANGING_WASHING,
                                      .turn_rad = house->walls.turn_rad,
                                      .half_m = WASHING_HALF_M,
                                      .tall_m = WASHING_UP_M,
                                      .open = 0.85f });
    }
    return is_hung;
}

/* its open side to the square */
static void add_tent(const Yard *yard) {
    bool is_hung = false;
    for (int32_t i = 0; i < 16 && !is_hung; i++) {
        const float turn = TAU_F * (float)i / 16;
        const Vec2 out = { cosf(turn) * TENT_FROM_MIDDLE_M, sinf(turn) * TENT_FROM_MIDDLE_M };
        is_hung = add_line(yard, vec2_add(yard->village->middle_m, out),
                           (Hanging){ .kind = HANGING_TENT,
                                      .turn_rad = turn - 0.5f * PI_F,
                                      .half_m = TENT_HALF_M,
                                      .tall_m = TENT_UP_M,
                                      .open = 1 });
    }
}
