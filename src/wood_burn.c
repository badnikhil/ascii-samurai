#include "wood_burn.h"

#include <math.h>

#include "village_faces.h"

/* what heats it, as flames_heat_at gives it */
#define FULL_HEAT 0.45f /* more does not heat it faster */
#define LEAST_HEAT 0.08f
#define CATCHES_LEAST_S 0.9f
#define CATCHES_S_PER_M 45.0f /* of thickness: Timber.thick_m, that a cut is worked out from too */
#define COOLS_S 6.0f
#define NEAR_FIRE_M 2.5f

/* how it burns */
#define BURNS_LEAST_S 6.5f
#define BURNS_S_PER_KG 0.4f
#define FLARES_UP_S 1.5f
#define SINKS_FROM 0.75f /* of its wood */
#define OUT_BELOW 0.05f
#define BEGINS_UP_M 0.35f
#define CLIMBS_MPS 0.45f /* on thin slats, */
#define HALF_AS_FAST_M 0.05f /* and half as fast on boards so thick */
#define FLAME_LEAST_M 0.45f
#define FLAME_M_PER_ROOT_KG 0.17f
#define FLAME_MOST_M 1.5f
#define CROWN_FLAME_M 2.1f /* needles and twigs go up at once */

/* what is left */
#define SCORCHED 0.4f    /* so black before it catches, */
#define BLACK_BURNS 0.8f /* and so black as it burns: embers show in it */
#define BLACKENS_S 1.5f
#define BREAKS_AT 0.42f  /* of its wood: then its foot is burnt through, */
#define BREAKS_UP_M 0.16f /* so far over the ground, */
#define BREAKS_ASLANT 0.30f /* and lower on the side that it falls to */
#define TOPPLES_MPS 0.55f
#define LEAST_PART_KG 0.4f
#define CRUMBLES_S 5.0f

/* what falls off a burning house */
#define DROPS_BURNT 0.4f
#define ALL_OF_IT_M 50.0f /* as WoodFire.up_m */

static void heat_props(Wood *wood, const WoodAround *around, const Flames *flames);
static void burn_piece(Wood *wood, int32_t number, const WoodAround *around, const Flames *flames,
                       float dt_s);
static bool is_near_fire(const Flames *flames, Vec2 at, float near);
static float heat_on(const Flames *flames, const Plot *plot);
static float catches_in_s(const Timber *timber);
static void burn(WoodPiece *piece, float soaked, float dt_s);
static void blacken(WoodFire *fire, float dt_s);
static void break_at_foot(Wood *wood, int32_t number, const WoodAround *around, Vec2 wind_mps);
static void crumble(WoodPiece *piece, Colliders *colliders, float dt_s);

void wood_burn_step(Wood *wood, const WoodAround *around, const Flames *flames, float dt_s) {
    wood->fire_steps++;
    wood->is_hot = false;
    heat_props(wood, around, flames);
    wood_tree_heat(wood, around, flames);
    int32_t burning = 0;
    for (int32_t i = 0; i < wood_count(wood); i++) {
        const WoodPiece *piece = &wood->pieces[i];
        if (piece->face_count == 0 || piece->is_stone) { /* it crumbled away, or cannot burn */
            continue;
        }
        if (piece->tree.is_there) {
            wood_tree_burn(wood, i, around, flames, dt_s);
        } else {
            burn_piece(wood, i, around, flames, dt_s);
        }
        burning += piece->fire.burns;
    }
    wood->burning = burning;
}

/* of those that stand as they were built */
static void heat_props(Wood *wood, const WoodAround *around, const Flames *flames) {
    for (int32_t i = 0; i < around->village->prop_count; i++) {
        const PlacedProp *prop = &around->village->props[i];
        float *heat = &wood->props_heat[i];
        if (wood->props_gone[i] || prop->what->timber.share <= 0) {
            continue;
        }
        if ((wood->fire_steps + i) % WOOD_FELT_EVERY == 0) {
            *heat = wood_heated(*heat, flames, &prop->plot,
                                catches_in_s(&prop->what->timber));
        }
        wood->is_hot |= *heat > 0;
        if (*heat >= 1) {
            wood->pieces[wood_take_prop(wood, around, i)].fire.heat = 1;
        }
    }
}

static void burn_piece(Wood *wood, int32_t number, const WoodAround *around, const Flames *flames,
                       float dt_s) {
    WoodPiece *piece = &wood->pieces[number];
    WoodFire *fire = &piece->fire;
    const Vec2 at = { wood->origin.x + piece->at.x, wood->origin.y + piece->at.y };
    const bool may_catch = !fire->burns && fire->burnt < 1;
    if (piece->torn_steps > 0 && piece->has_flame && may_catch) {
        fire->heat = 1; /* a lantern full of burning oil */
    } else if (may_catch && (wood->fire_steps + number) % WOOD_FELT_EVERY == 0) {
        fire->heat = wood_heated(fire->heat, flames, &(Plot){ .at_m = at },
                                 catches_in_s(&piece->timber));
    }
    fire->foot_m = terrain_height(around->terrain, at.x, at.y) - wood->origin.z;
    burn(piece, flames->grass->soaked, dt_s);
    blacken(fire, dt_s);
    const bool goes = fire->burnt >= 1 && !piece->is_fast; /* to ashes */
    if (goes) {
        crumble(piece, around->colliders, dt_s);
    }
    wood->is_hot |= fire->burns || (goes && piece->face_count > 0) || (may_catch && fire->heat > 0);
    if (piece->is_fast && !fire->has_broken && fire->burnt > BREAKS_AT) {
        fire->has_broken = true;
        break_at_foot(wood, number, around, flames->wind_mps);
    }
}

float wood_heated(float heat, const Flames *flames, const Plot *plot, float catches_s) {
    const float near = NEAR_FIRE_M + plot->half_m.x;
    const float felt = is_near_fire(flames, plot->at_m, near) ? heat_on(flames, plot) : 0;
    const float per_s = felt > LEAST_HEAT && flames->grass->soaked < 0.5f
                            ? fminf(felt / FULL_HEAT, 1) / catches_s
                            : -1 / COOLS_S;
    return clampf(heat + per_s * WOOD_FELT_EVERY * SIM_DT_S, 0, 1);
}

void wood_burn_touch(Wood *wood, const Village *village, int32_t prop, float dt_s) {
    if (!wood->props_gone[prop]) { /* in between it cools in wood_burn_step */
        const Timber *timber = &village->props[prop].what->timber;
        wood->props_heat[prop] += (1 / catches_in_s(timber) + 1 / COOLS_S) * dt_s;
        wood->is_hot = true;
    }
}

static float catches_in_s(const Timber *timber) {
    return CATCHES_LEAST_S + CATCHES_S_PER_M * timber->thick_m;
}

/* PERF: most things are far from it */
static bool is_near_fire(const Flames *flames, Vec2 at, float near) {
    const GroundRect scar = flames->grass->scar;
    bool is_near = flames->grass->burning > 0 &&
                   at.x > (float)scar.ix0 * GRASS_FIRE_CELL_M - near &&
                   at.x < (float)scar.ix1 * GRASS_FIRE_CELL_M + near &&
                   at.y > (float)scar.iy0 * GRASS_FIRE_CELL_M - near &&
                   at.y < (float)scar.iy1 * GRASS_FIRE_CELL_M + near;
    const Wood *wood = flames->wood;
    for (int32_t i = 0; i < wood_count(wood) && !is_near; i++) {
        const WoodPiece *piece = &wood->pieces[i];
        const Vec2 off = { wood->origin.x + piece->at.x - at.x,
                           wood->origin.y + piece->at.y - at.y };
        is_near = piece->fire.burns && vec2_len(off) < near + piece->reach_m;
    }
    return is_near;
}

/* at its middle or either end, wherever it is hottest */
static float heat_on(const Flames *flames, const Plot *plot) {
    float most = 0;
    for (int32_t i = -1; i <= 1; i++) {
        const Vec2 at = plot_to_world(plot, (Vec2){ (float)i * plot->half_m.x, 0 });
        most = fmaxf(most, flames_heat_at(flames, at).strong);
    }
    return most;
}

static void burn(WoodPiece *piece, float soaked, float dt_s) {
    WoodFire *fire = &piece->fire;
    if (fire->heat >= 1 && fire->burnt < 1 && !fire->burns) {
        fire->burns = true;
        fire->up_m = BEGINS_UP_M;
    }
    if (!fire->burns) {
        fire->flames = 0;
        return;
    }
    const float dry = 1 - soaked;
    const float most = smoothf(1, SINKS_FROM, fire->burnt) * dry * dry;
    fire->flames = fminf(fire->flames + dt_s / FLARES_UP_S, most);
    fire->burnt += dt_s * dry / (BURNS_LEAST_S + BURNS_S_PER_KG * piece->mass_kg);
    fire->up_m += dt_s * CLIMBS_MPS / (1 + piece->timber.thick_m / HALF_AS_FAST_M);
    if (fire->burnt >= 1 || dry * dry < OUT_BELOW) {
        fire->burns = false;
        fire->heat = fire->flames = 0;
        fire->burnt = fminf(fire->burnt, 1);
    }
}

static void blacken(WoodFire *fire, float dt_s) {
    const float goal = fire->burns ? BLACK_BURNS : fire->burnt > 0 ? 1 : SCORCHED * fire->heat;
    fire->charred = fminf(fire->charred + dt_s / BLACKENS_S, fmaxf(goal, fire->charred));
    fire->up_m = fmaxf(fire->up_m, fire->heat > 0 ? BEGINS_UP_M : 0);
}

/* with the wind; but a fence or a board falls over its broad side */
static Vec3 way_over(const WoodPiece *piece, const Plot *plot, Vec2 wind_mps) {
    const Vec2 wind = vec2_norm(wind_mps);
    const Vec3 way = { wind.x, wind.y, 0 }, side = piece->axes.left;
    const bool is_broad = plot->half_m.x > 2 * plot->half_m.y;
    return is_broad ? vec3_scale(side, vec3_dot(side, way) < 0 ? -1 : 1) : way;
}

/* Through the middle of every slat and beam that goes down there, as a blade would. */
static void break_at_foot(Wood *wood, int32_t number, const WoodAround *around, Vec2 wind_mps) {
    enum { PARTS_MAX = 12 };
    static WoodPiece parts[PARTS_MAX]; /* too large for the stack */
    const WoodPiece *from = &wood->pieces[number];
    const Vec3 way = way_over(from, &around->village->props[from->prop].plot, wind_mps);
    const Vec3 out = vec3_norm(vec3_add(vec3_scale(way, BREAKS_ASLANT), (Vec3){ 0, 0, 1 }));
    const Vec3 at = { from->at.x, from->at.y, from->fire.foot_m + BREAKS_UP_M };
    const Plane plane = { wood_along_piece(from, out), vec3_dot(out, vec3_sub(at, from->at)) };
    Vec3 through[WOOD_BOARDS_MAX];
    for (int32_t i = 0; i < from->board_count; i++) {
        const Vec3 middle = vec3_lerp(from->boards[i].low, from->boards[i].high, 0.5f);
        through[i] = middle;
        through[i].z -= plane_over(&plane, middle) / plane.out.z; /* it stands upright */
    }
    const int32_t all =
        wood_split(from, &(WoodPlane){ plane, through, from->board_count, 0 }, parts, PARTS_MAX);
    int32_t count = 0;
    float top_kg = 0;
    for (int32_t i = 0; i < all; i++) {
        if (parts[i].mass_kg > LEAST_PART_KG) { /* the foot of a slat is burnt away */
            top_kg = fmaxf(top_kg, parts[i].mass_kg);
            parts[count] = i == count ? parts[count] : parts[i];
            count++;
        }
    }
    const Vec3 high = vec3_add(at, (Vec3){ 0, 0, 1 });
    const WoodShove topples = { high, vec3_scale(way, TOPPLES_MPS * top_kg) };
    if (count > 0) {
        (void)wood_leave_parts(wood, number, parts, count, &topples, around);
    }
}

WoodPiece *wood_drop_burning(Wood *wood, const VillageLook *built, Timber timber,
                             Colliders *colliders) {
    wood_count_from(wood, built->at);
    WoodPiece *piece = wood_next_place(wood, colliders);
    const Vec3 at = vec3_sub(built->at, wood->origin);
    *piece = (WoodPiece){ .prop = WOOD_NO_PROP,
                          .timber = timber,
                          .face_count = built->face_count,
                          .at = at,
                          .axes = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } },
                          .fire = { .heat = 1,
                                    .burnt = DROPS_BURNT,
                                    .burns = true,
                                    .charred = BLACK_BURNS,
                                    .up_m = ALL_OF_IT_M } };
    for (int32_t i = 0; i < built->face_count; i++) {
        piece->faces[i] = (FacePart){ .face = built->faces[i],
                                      .part = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } } };
    }
    wood_weigh(piece);
    piece->was_at = piece->at;
    piece->was_axes = piece->axes;
    return piece;
}

/* What lies there burnt out falls to pieces, and then nothing of it is left. */
static void crumble(WoodPiece *piece, Colliders *colliders, float dt_s) {
    piece->fire.crumbled += dt_s / CRUMBLES_S;
    if (piece->fire.crumbled >= 1) {
        wood_take_blocks(piece, colliders);
        *piece = (WoodPiece){ .is_asleep = true, .prop = piece->prop, .fire = piece->fire };
    }
}

float wood_flame_m(const WoodPiece *piece) {
    const float whole_m = FLAME_LEAST_M + FLAME_M_PER_ROOT_KG * sqrtf(piece->mass_kg);
    return piece->fire.flames * (piece->tree.bough_count > 0 ? CROWN_FLAME_M
                                                             : fminf(whole_m, FLAME_MOST_M));
}

/* the place on its boards that is nearest to `at`, along its own axes */
static Vec3 on_boards(const WoodPiece *piece, Vec3 at) {
    Vec3 nearest = at;
    float best_m = INFINITY;
    for (int32_t i = 0; i < piece->board_count; i++) {
        const Vec3 low = piece->boards[i].low, high = piece->boards[i].high;
        const Vec3 on = { clampf(at.x, low.x, high.x), clampf(at.y, low.y, high.y),
                          clampf(at.z, low.z, high.z) };
        const float far_m = vec3_len(vec3_sub(on, at));
        if (far_m < best_m) {
            best_m = far_m;
            nearest = on;
        }
    }
    return nearest;
}

int32_t wood_flames(const Wood *wood, const WoodPiece *piece, Vec3 out_feet[WOOD_FLAMES]) {
    /* shares of the box round it: low ones at its ends, higher ones between them */
    enum { FLAMES = 4 };
    static const Vec3 STAND[FLAMES] = {
        { 0.12f, 0.5f, 0.20f }, { 0.88f, 0.5f, 0.30f },
        { 0.55f, 0.5f, 0.55f }, { 0.35f, 0.5f, 0.85f }
    };
    if (!piece->fire.burns || piece->board_count == 0) {
        return 0;
    }
    if (piece->tree.bough_count > 0) {
        return wood_tree_flames(wood, piece, out_feet);
    }
    Vec3 low = piece->boards[0].low, high = piece->boards[0].high;
    for (int32_t i = 1; i < piece->board_count; i++) {
        const WoodBoard *board = &piece->boards[i];
        low = (Vec3){ fminf(low.x, board->low.x), fminf(low.y, board->low.y),
                      fminf(low.z, board->low.z) };
        high = (Vec3){ fmaxf(high.x, board->high.x), fmaxf(high.y, board->high.y),
                       fmaxf(high.z, board->high.z) };
    }
    const Vec3 from = piece->is_fast ? wood_from_piece(piece, low) : piece->at;
    if (piece->is_fast) { /* it stands, and what is in the ground does not burn */
        low.z += fmaxf(piece->fire.foot_m - from.z, 0);
        high.z = fminf(high.z, low.z + piece->fire.up_m);
    }
    for (int32_t i = 0; i < FLAMES; i++) {
        const Vec3 at = { lerpf(low.x, high.x, STAND[i].x), lerpf(low.y, high.y, STAND[i].y),
                          lerpf(low.z, high.z, STAND[i].z) };
        out_feet[i] = vec3_add(wood->origin, wood_from_piece(piece, on_boards(piece, at)));
    }
    return FLAMES;
}
