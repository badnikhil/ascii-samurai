#include "look_whet.h"

#include "hash.h"
#include "hero_shape.h"
#include "look_scene.h"
#include "look_things.h"
#include "set_build.h"
#include "sim.h"

#define ROUND 20
#define DROP_LETTER_M 0.026f
#define TUB_WALL_M 0.012f
#define WATER_SPREADS 0.50f /* rad: moving water throws a lamp to all who look about there */
#define FILM_SPREADS 0.62f  /* and the film on the stone */

typedef struct { /* a box that stands on the ground, turned with her */
    Vec3 low;    /* the middle of its underside, from the origin */
    Vec3 half;
    Vec3 fwd, left;
} Box;

typedef struct {
    LookSet kit;
    const LookScene *look;
    const Whetstone *whet;
    Vec3 fwd, left;
} Things;

static Vec3 placed(const Things *things, Vec3 at);
static float gleam(const LookScene *look, Vec3 at, Vec3 normal, float spreads);
static void add_box(Things *things, const Box *box, const SetWeave *sides, const SetWeave *top);
static void add_vessel(Things *things, Vec3 at, Vec2 size, float full);
static void add_water(Things *things, Vec3 middle, float half_m, float milky);
static void add_stone(Things *things, Vec3 at);
static void add_ladle(Things *things, Vec3 hand, Vec3 cup);
static void add_drops(Things *things);

void look_whet_collect(LookScene *look, const LookFrom *from) {
    const Whetstone *whet = &from->sim->whetstone;
    if (!whetstone_runs(whet)) {
        return;
    }
    static const SetWeave PLANK = { "=-==", SET_WOOD, { 0.017f, 0.013f }, 2.2f, 0.25f };
    const WhetThings *a = &from->sim->whet_pose.things_prev, *b = &from->sim->whet_pose.things;
    const float alpha = a->has_stone > 0 ? from->alpha : 1;
    const Vec3 fwd = { cosf(whet->heading_rad), sinf(whet->heading_rad), 0 };
    /* the kit builds into a set: it borrows the mesh of the things of this picture */
    Things things = { { .mesh = look->things }, look, whet, fwd, { -fwd.y, fwd.x, 0 } };
    const Vec3 tub = WHET_TUB_AT_M, over = { tub.x, tub.y, WHET_TUB_M.y };
    add_vessel(&things, tub, WHET_TUB_M, 0.80f);
    add_vessel(&things, WHET_BUCKET_AT_M, WHET_BUCKET_M, 0.82f);
    add_box(&things, &(Box){ placed(&things, over), WHET_PLANK_HALF_M, fwd, things.left }, &PLANK,
            &PLANK);
    if (b->has_stone > 0) {
        add_stone(&things, vec3_lerp(a->stone, b->stone, alpha));
    }
    if (b->cup.z > 0) {
        add_ladle(&things, placed(&things, vec3_lerp(a->ladle, b->ladle, alpha)),
                  placed(&things, vec3_lerp(a->cup, b->cup, alpha)));
    }
    add_drops(&things);
    look->things = things.kit.mesh;
    look_add_sphere(look, whetstone_place(whet, tub), 0.13f);
    look_add_sphere(look, whetstone_place(whet, WHET_BUCKET_AT_M), 0.09f);
}

/* a place against her seat, from the origin of the picture */
static Vec3 placed(const Things *things, Vec3 at) {
    return vec3_sub(whetstone_place(things->whet, at), things->look->origin);
}

/* what of the lamps a smooth surface throws to the camera */
static float gleam(const LookScene *look, Vec3 at, Vec3 normal, float spreads) {
    const Vec3 to_eye = vec3_norm(vec3_sub(vec3_sub(look->camera.eye, look->origin), at));
    const Vec3 thrown = vec3_sub(vec3_scale(normal, 2 * vec3_dot(normal, to_eye)), to_eye);
    float sum = 0;
    for (int32_t i = 0; i < LAMPS_SHINING; i++) {
        const LampLight *lamp = &look->lamps.lights[i];
        if (lamp->lamp < 0 || lamp->now <= 0) {
            continue;
        }
        const Vec3 way = vec3_sub(lamp->at, at);
        const float far_m = vec3_len(way);
        const float off = acosf(clampf(vec3_dot(thrown, way) / far_m, -1, 1)) / spreads;
        sum += lamp->now * expf(-off * off) / (0.6f + 0.35f * far_m);
    }
    return sum;
}

static Vec3 corner(const Box *box, float fwd, float left, float up) {
    return vec3_add(vec3_add(box->low, (Vec3){ 0, 0, 2 * up * box->half.z }),
                    vec3_add(vec3_scale(box->fwd, fwd * box->half.x),
                             vec3_scale(box->left, left * box->half.y)));
}

static void add_box(Things *things, const Box *box, const SetWeave *sides, const SetWeave *top) {
    const Vec3 down = { 0, 0, -1 }, back = vec3_scale(box->fwd, -1);
    const Vec3 right = vec3_scale(box->left, -1);
    const float up_m = 2 * box->half.z, long_m = 2 * box->half.x, wide_m = 2 * box->half.y;
    /* each seen from outside: to its right and down it */
    const SetFace faces[4] = {
        { corner(box, 1, -1, 1), box->left, down }, /* the end away from her */
        { corner(box, -1, 1, 1), right, down },     /* and hers */
        { corner(box, 1, 1, 1), back, down },       /* her left */
        { corner(box, -1, -1, 1), box->fwd, down }, /* her right */
    };
    for (int32_t i = 0; i < 4; i++) {
        set_cover(&things->kit, &faces[i], (Vec2){ i < 2 ? wide_m : long_m, up_m }, sides);
    }
    const SetFace upper = { corner(box, 1, 1, 1), right, back };
    set_cover(&things->kit, &upper, (Vec2){ wide_m, long_m }, top);
}

/* A tub of staves with two hoops, open above. size: half its breadth, its height. */
static void add_vessel(Things *things, Vec3 at, Vec2 size, float full) {
    static const SetWeave STAVES = { "||l|H", SET_WOOD, { 0.015f, 0.024f }, 2.4f, 0.25f };
    static const SetWeave HOOP = { "=", SET_STRAW, { 0.016f, 0.012f }, 1.6f, 0.15f };
    const float r = size.x, high_m = size.y, in_m = r - TUB_WALL_M, low_m = high_m * full;
    const Vec3 foot = placed(things, at);
    const Vec2 wall[] = { { in_m, low_m }, { in_m, high_m }, { r, high_m }, { 0.94f * r, 0 } };
    set_turned(&things->kit, foot, wall, 4, ROUND, &STAVES);
    for (int32_t i = 0; i < 2; i++) {
        const float up_m = high_m * (i ? 0.24f : 0.72f);
        const float out_m = r * (0.94f + 0.06f * up_m / high_m) + 0.004f;
        const Vec2 hoop[] = { { out_m, up_m + 0.007f }, { out_m, up_m - 0.007f } };
        set_turned(&things->kit, foot, hoop, 2, ROUND, &HOOP);
    }
    const Vec3 middle = vec3_add(foot, (Vec3){ 0, 0, low_m });
    add_water(things, middle, in_m, at.y < 0.2f ? things->whet->slurry : 0);
}

/* dark, with the lamps in it on small waves */
static void add_water(Things *things, Vec3 middle, float half_m, float milky) {
    const float cell_m = 0.017f, time_s = things->look->time_s;
    const int32_t n = (int32_t)(half_m / cell_m);
    const Vec3 first = { -half_m, half_m, 0 };
    const SetFace face = { vec3_add(middle, first), { 1, 0, 0 }, { 0, -1, 0 } };
    const Vec2 lid[] = { { 0.001f, 0 }, { half_m, 0 } };
    set_turned(&things->kit, middle, lid, 2, ROUND,
               &(SetWeave){ " ", SET_BEAM, { 0.05f, 0.05f }, 0, 0 });
    for (int32_t iy = -n; iy <= n; iy++) {
        for (int32_t ix = -n; ix <= n; ix++) {
            const Vec2 off = { (float)ix * cell_m, (float)iy * cell_m };
            if (vec2_len(off) > half_m - 0.5f * cell_m) {
                continue;
            }
            const float any = hash_unit(ix, iy, 0x3cu);
            const Vec3 wave = { 0.10f * sinf(2.1f * time_s + 40 * off.x + 6 * any),
                                0.10f * sinf(1.7f * time_s + 47 * off.y + 5 * any), 1 };
            const Vec3 at = vec3_add(middle, (Vec3){ off.x, off.y, 0 });
            const float shines = gleam(things->look, at, vec3_norm(wave), WATER_SPREADS);
            const bool is_light = shines > 0.10f;
            if (is_light || any < 0.45f) {
                set_sign(&things->kit, &face,
                         &(SetSign){ { half_m + off.x, half_m - off.y },
                                     { 1.2f * cell_m, 1.2f * cell_m },
                                     is_light        ? SET_FLAME
                                     : milky > 0.3f  ? SET_PLASTER
                                                     : SET_TILE,
                                     "~-=~"[(ix + 3 * iy) & 3],
                                     is_light ? fminf(1.1f * shines, 0.9f) : 0.7f + 0.8f * milky });
            }
        }
    }
}

/* A flat pale block, its grain so close that no gap is left. Wet it is dark and the lamps stand in
 * the film on it. The slurry lies before the blade as before a plough, and thinly where it was. */
static void add_stone(Things *things, Vec3 at) {
    enum { COLS = 9, ROWS = 24 };
    const Whetstone *whet = things->whet;
    const float dark = 1 - 0.62f * whet->wet;
    const Box box = { placed(things, at), WHET_STONE_HALF_M, things->fwd, things->left };
    const SetWeave sides = { "@#8&", SET_PLASTER, { 0.0055f, 0.0065f }, 1.5f * dark, 0.18f };
    const SetWeave bare = { " ", SET_WARM_STONE, { 0.05f, 0.05f }, 0, 0 };
    add_box(things, &box, &sides, &bare);
    const SetFace top = { vec3_add(corner(&box, 1, 1, 1), (Vec3){ 0, 0, 0.001f }),
                          vec3_scale(things->left, -1), vec3_scale(things->fwd, -1) };
    const Vec2 cell_m = { 2 * box.half.y / COLS, 2 * box.half.x / ROWS };
    const float blade_m = 0.67f * box.half.x * whet->along;
    const float goes = whet->along_per_s < 0 ? -1.0f : 1.0f;
    for (int32_t i = 0; i < (COLS - 1) * (ROWS - 1); i++) { /* what is seen between the signs */
        const int32_t col = i % (COLS - 1), row = i / (COLS - 1);
        const Vec2 on = { ((float)col + 1) * cell_m.x, ((float)row + 1) * cell_m.y };
        set_sign(&things->kit, &top,
                 &(SetSign){ on, vec2_scale(cell_m, 1.9f), SET_PLASTER, "@#"[(col + row) & 1],
                             1.0f * dark });
    }
    for (int32_t i = 0; i < COLS * ROWS; i++) {
        const int32_t col = i % COLS, row = i / COLS;
        const float any = hash_unit(col, row, 0x57u);
        const Vec2 on = { ((float)col + 0.5f) * cell_m.x, ((float)row + 0.5f) * cell_m.y };
        const Vec3 there = vec3_add(top.at, vec3_add(vec3_scale(top.right, on.x),
                                                     vec3_scale(top.down, on.y)));
        const float before_m = (box.half.x - on.y - blade_m) * goes;
        const float pushed = before_m > 0 ? expf(-before_m / 0.022f) : 0.20f;
        const bool is_mud = any < whet->slurry * (0.25f + 1.1f * pushed);
        const Vec3 film = { 0.12f * (any - 0.5f), 0.12f * (hash_unit(col, row, 0x58u) - 0.5f), 1 };
        const float shines =
            whet->wet * gleam(things->look, there, vec3_norm(film), FILM_SPREADS);
        SetSign sign = { on, vec2_scale(cell_m, 1.75f), SET_PLASTER, "%#8&@%#8"[(int32_t)(8 * any)],
                         dark * (1.7f + 0.5f * any) };
        if (is_mud) {
            sign.glyph = "~=s~"[i & 3];
            sign.tone = 1.9f + 1.2f * pushed;
        } else if (shines > 0.12f + 0.25f * any) {
            sign.stuff = SET_FLAME;
            sign.glyph = '=';
            sign.tone = fminf(0.8f * shines, 0.75f);
        }
        set_sign(&things->kit, &top, &sign);
    }
}

static void add_ladle(Things *things, Vec3 hand, Vec3 cup) {
    enum { SIDES = 8, ENDS = 4 };
    static const SetWeave CANE = { " ", SET_STRAW, { 0.05f, 0.05f }, 0, 0 };
    static const SetWeave BOWL = { "|HI", SET_STRAW, { 0.010f, 0.014f }, 4.0f, 0.2f };
    const Vec3 along = vec3_norm(vec3_sub(cup, hand)), up = { 0, 0, 1 };
    const float thick_m[ENDS] = { 0.001f, 0.0090f, 0.0090f, 0.001f };
    MeshRing rings[ENDS];
    Vec3 points[ENDS * SIDES];
    for (int32_t i = 0; i < ENDS; i++) {
        rings[i] = shape_ring(i < 2 ? hand : cup, along, up, (Vec2){ thick_m[i], thick_m[i] });
    }
    mesh_net_round(rings, ENDS, SIDES, points);
    set_net(&things->kit, points, SIDES, ENDS, true, &CANE);
    /* one line of signs down the cane, on the side to the camera: round so thin a thing they are
     * all edge-on */
    const OrbitView *camera = &things->look->camera;
    const Vec3 aside = vec3_norm(vec3_cross(along, camera->fwd));
    const float long_m = vec3_len(vec3_sub(cup, hand)), sign_m = 0.018f;
    const SetFace face = { vec3_sub(hand, vec3_scale(camera->fwd, 0.010f)), aside, along };
    for (float at_m = 0.5f * sign_m; at_m < long_m; at_m += sign_m) {
        set_sign(&things->kit, &face,
                 &(SetSign){ { 0, at_m }, { 0.017f, 1.25f * sign_m }, SET_STRAW, 'H', 3.2f });
    }
    static const Vec2 CUP[] = { { 0.030f, 0.024f }, { 0.036f, 0.028f }, { 0.036f, -0.028f },
                                { 0.001f, -0.030f } };
    set_turned(&things->kit, cup, CUP, 4, 12, &BOWL);
}

/* each a small sign that looks at the camera and is drawn out as it falls */
static void add_drops(Things *things) {
    const OrbitView *camera = &things->look->camera;
    const Vec3 down = vec3_scale(camera->up, -1);
    for (int32_t i = 0; i < WHET_DROPS; i++) {
        const WhetDrop *drop = &things->whet->drop[i];
        if (drop->age_s < 0) {
            continue;
        }
        const Vec3 since = vec3_scale(drop->mps, things->look->back_s);
        const Vec3 at = vec3_sub(vec3_sub(drop->at, since), things->look->origin);
        const float long_m = DROP_LETTER_M * (1 + 0.8f * fminf(vec3_len(drop->mps), 3));
        const bool is_milky = drop->milky > 0.4f, is_lit = i % 3 == 0;
        set_sign(&things->kit, &(SetFace){ at, camera->right, down },
                 &(SetSign){ { 0, 0 },
                             { DROP_LETTER_M, long_m },
                             is_lit ? SET_FLAME : SET_PLASTER,
                             is_milky ? 'o' : '!',
                             is_lit ? 0.45f : 3.0f });
    }
}
