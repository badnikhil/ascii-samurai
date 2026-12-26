#include "look_whet.h"

#include "hash.h"
#include "hero_shape.h"
#include "look_scene.h"
#include "look_things.h"
#include "set_build.h"
#include "sim.h"

#define DROP_LETTER_M 0.022f

typedef struct { /* a box that stands on the ground, turned with her */
    Vec3 low; /* the middle of its underside, from the origin */
    Vec3 half;
    Vec3 fwd, left;
} Box;

static void add_box(LookSet *kit, const Box *box, const SetWeave *sides);
static void add_top(LookSet *kit, const Box *box, float wet, float slurry);
static void add_runs(LookSet *kit, const Box *box, const Whetstone *whet, float time_s);
static void add_ladle(LookSet *kit, Vec3 hand, Vec3 cup);
static void add_drops(LookSet *kit, const Whetstone *whet, Vec3 origin, float back_s);

void look_whet_collect(LookScene *look, const LookFrom *from) {
    const Whetstone *whet = &from->sim->whetstone;
    const WhetPose *pose = &from->sim->whet_pose;
    if (!whetstone_runs(whet) || pose->things.has_stand <= 0) {
        return;
    }
    static const SetWeave WOOD = { "=-==", SET_WOOD, { 0.020f, 0.026f }, 1.3f, 0.20f };
    const float dark = 1 - 0.68f * whet->wet; /* a dry stone is pale */
    const SetWeave sides = { "8&%0", SET_PLASTER, { 0.012f, 0.016f }, 2.0f * dark, 0.22f };
    const WhetThings *a = &pose->things_prev, *b = &pose->things;
    const WhetThings now = a->has_stand > 0 ? (WhetThings){
        .stand = vec3_lerp(a->stand, b->stand, from->alpha),
        .stone = a->has_stone > 0 ? vec3_lerp(a->stone, b->stone, from->alpha) : b->stone,
        .ladle = vec3_lerp(a->ladle, b->ladle, from->alpha),
        .cup = vec3_lerp(a->cup, b->cup, from->alpha) } : *b;
    const Vec3 fwd = { cosf(whet->heading_rad), sinf(whet->heading_rad), 0 };
    const Vec3 left = { -fwd.y, fwd.x, 0 };
    /* the kit builds into a set: it borrows the mesh of the things of this picture */
    LookSet kit = { .mesh = look->things };
    const Box stand = { vec3_sub(whetstone_place(whet, now.stand), look->origin),
                        WHET_STAND_HALF_M, fwd, left };
    add_box(&kit, &stand, &WOOD);
    if (b->has_stone > 0) {
        const Box stone = { vec3_sub(whetstone_place(whet, now.stone), look->origin),
                            WHET_STONE_HALF_M, fwd, left };
        add_box(&kit, &stone, &sides);
        add_top(&kit, &stone, whet->wet, whet->slurry);
        add_runs(&kit, &stand, whet, look->time_s);
    }
    if (whet->has_stone && whet->doing != WHET_PACKS) {
        add_ladle(&kit, vec3_sub(whetstone_place(whet, now.ladle), look->origin),
                  vec3_sub(whetstone_place(whet, now.cup), look->origin));
    }
    add_drops(&kit, whet, look->origin, look->back_s);
    look->things = kit.mesh;
    look_add_sphere(look, whetstone_place(whet, now.stand), 0.10f);
}

static Vec3 corner(const Box *box, float fwd, float left, float up) {
    return vec3_add(vec3_add(box->low, (Vec3){ 0, 0, 2 * up * box->half.z }),
                    vec3_add(vec3_scale(box->fwd, fwd * box->half.x),
                             vec3_scale(box->left, left * box->half.y)));
}

static void add_box(LookSet *kit, const Box *box, const SetWeave *sides) {
    const Vec3 down = { 0, 0, -1 }, back = vec3_scale(box->fwd, -1);
    const Vec3 right = vec3_scale(box->left, -1);
    const float up_m = 2 * box->half.z, long_m = 2 * box->half.x, wide_m = 2 * box->half.y;
    /* each seen from outside: to its right and down it */
    const SetFace faces[4] = {
        { corner(box, 1, -1, 1), box->left, down },  /* the end away from her */
        { corner(box, -1, 1, 1), right, down },      /* and hers */
        { corner(box, 1, 1, 1), back, down },        /* her left */
        { corner(box, -1, -1, 1), box->fwd, down },  /* her right */
    };
    for (int32_t i = 0; i < 4; i++) {
        set_cover(kit, &faces[i], (Vec2){ i < 2 ? wide_m : long_m, up_m }, sides);
    }
    const SetFace top = { corner(box, 1, 1, 1), right, back };
    set_cover(kit, &top, (Vec2){ wide_m, long_m }, sides);
}

/* Wet it is dark and a few signs of water shine on it; the slurry lies on it in pale streaks along
 * the strokes, thickest where the blade ends its way. */
static void add_top(LookSet *kit, const Box *box, float wet, float slurry) {
    enum { COLS = 6, ROWS = 13 };
    const Vec3 lift = { 0, 0, 0.0015f };
    const SetFace top = { vec3_add(corner(box, 1, 1, 1), lift), vec3_scale(box->left, -1),
                          vec3_scale(box->fwd, -1) };
    const Vec2 cell_m = { 2 * box->half.y / COLS, 2 * box->half.x / ROWS };
    for (int32_t i = 0; i < COLS * ROWS; i++) {
        const int32_t col = i % COLS, row = i / COLS;
        const float any = hash_unit(col, row, 0x57u);
        const float ends = fabsf((float)row / (ROWS - 1) - 0.5f) * 2;
        const bool is_slurry = any < slurry * (0.45f + 0.5f * ends);
        const bool is_water = !is_slurry && any > 1 - 0.30f * wet;
        if (is_slurry || is_water) {
            set_sign(kit, &top,
                     &(SetSign){ { ((float)col + 0.5f) * cell_m.x, ((float)row + 0.5f) * cell_m.y },
                                 vec2_scale(cell_m, 1.35f),
                                 is_slurry ? SET_STONE : SET_SHOJI,
                                 is_slurry ? "~=s%"[i % 4] : '~',
                                 is_slurry ? 2.2f + 1.6f * any : 1.5f });
        }
    }
}

/* What runs off the stone goes down the stand in threads, slowly, and grey with what was ground. */
static void add_runs(LookSet *kit, const Box *box, const Whetstone *whet, float time_s) {
    enum { THREADS = 9, SIGNS = 5 };
    const float long_m = 2 * box->half.x, high_m = 2 * box->half.z;
    const Vec3 down = { 0, 0, -1 };
    const SetFace side = { corner(box, -1.02f, -1.02f, 1), box->fwd, down };
    const SetFace end = { corner(box, 1.02f, -1.02f, 1), box->left, down };
    for (int32_t i = 0; i < THREADS; i++) {
        const bool at_end = i % 3 == 2;
        const float any = hash_unit(i, 1, 0x9au), across = hash_unit(i, 2, 0x9au);
        const float head = fmodf(time_s * (0.10f + 0.08f * any) + any, 1.3f);
        if (any > 1.2f * whet->wet) {
            continue;
        }
        for (int32_t nth = 0; nth < SIGNS; nth++) {
            const float down_m = high_m * head - 0.019f * (float)nth;
            if (down_m < 0.008f || down_m > high_m) {
                continue;
            }
            const float wide_m = at_end ? 2 * box->half.y : long_m;
            set_sign(kit, at_end ? &end : &side,
                     &(SetSign){ { wide_m * (0.1f + 0.8f * across), down_m }, { 0.013f, 0.021f },
                                 SET_STONE, nth ? ':' : 'o',
                                 (1.6f + 2.6f * whet->slurry) * (1 - 0.17f * (float)nth) });
        }
    }
}

static void add_ladle(LookSet *kit, Vec3 hand, Vec3 cup) {
    enum { ROUND = 8, ENDS = 4 };
    static const SetWeave CANE = { "=-", SET_PLASTER, { 0.014f, 0.022f }, 3.0f, 0.2f };
    static const SetWeave BOWL = { "|H", SET_PLASTER, { 0.013f, 0.020f }, 3.0f, 0.2f };
    const Vec3 along = vec3_norm(vec3_sub(cup, hand)), up = { 0, 0, 1 };
    const float thick_m[ENDS] = { 0.001f, 0.0095f, 0.0095f, 0.001f };
    MeshRing rings[ENDS];
    Vec3 points[ENDS * ROUND];
    for (int32_t i = 0; i < ENDS; i++) {
        rings[i] = shape_ring(i < 2 ? hand : cup, along, up, (Vec2){ thick_m[i], thick_m[i] });
    }
    mesh_net_round(rings, ENDS, ROUND, points);
    set_net(kit, points, ROUND, ENDS, true, &CANE);
    static const Vec2 CUP[] = { { 0.030f, 0.030f }, { 0.036f, 0.032f }, { 0.036f, -0.030f },
                                { 0.001f, -0.032f } };
    set_turned(kit, cup, CUP, 4, 10, &BOWL);
}

/* each a small sign that looks at the camera and is drawn out as it falls */
static void add_drops(LookSet *kit, const Whetstone *whet, Vec3 origin, float back_s) {
    const Vec3 right = look_picture_right(), down = vec3_cross(right, look_to_eye());
    for (int32_t i = 0; i < WHET_DROPS; i++) {
        const WhetDrop *drop = &whet->drop[i];
        if (drop->age_s < 0) {
            continue;
        }
        const Vec3 at = vec3_sub(vec3_sub(drop->at, vec3_scale(drop->mps, back_s)), origin);
        const float long_m = DROP_LETTER_M * (1 + 0.6f * fminf(vec3_len(drop->mps), 3));
        const SetFace face = { at, right, down };
        const bool is_milky = drop->milky > 0.4f;
        set_sign(kit, &face,
                 &(SetSign){ { 0, 0 }, { DROP_LETTER_M, long_m },
                             is_milky ? SET_STONE : SET_PLASTER,
                             i % 3 ? '\'' : '!', 4.0f });
    }
}
