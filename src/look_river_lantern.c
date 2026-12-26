#include "look_river_lantern.h"

#include "hash.h"
#include "look_scene.h"
#include "set_build.h"

#define STRENGTH 0.55f /* 1 lights a yard */
#define RAFT_HIGH_M 0.035f
#define FLAME_UP_M 0.10f
#define SHINES 0.02f /* less than this is not seen */
/* its image in the water, as broken signs: TASTE but for the place, which is that of a mirror */
#define IMAGE_ROWS 7
#define IMAGE_COLS 3
#define IMAGE_TONE 0.50f

static const SetWeave PAPER = { "#8@#", SET_LANTERN, { 0.043f, 0.048f }, 2.1f, 0.15f };
static const SetWeave INSIDE = { "8#%8", SET_LANTERN, { 0.043f, 0.048f }, 2.8f, 0.15f };
static const SetWeave RAFT = { "=-=", SET_BEAM, { 0.040f, 0.035f }, 2.4f, 0.2f };
static const SetWeave DECK = { "=", SET_WOOD, { 0.040f, 0.040f }, 1.3f, 0.2f };

/* a box that is turned, open or closed at its top */
static void add_box(LookSet *set, Vec3 foot, float turn_rad, Vec2 half_high_m,
                    const SetWeave *weave) {
    const float half = half_high_m.x;
    for (int32_t i = 0; i < 4; i++) {
        const float turn = turn_rad + 0.5f * PI_F * (float)i, c = cosf(turn), s = sinf(turn);
        const SetFace side = { { foot.x + half * (c + s), foot.y + half * (s - c),
                                 foot.z + half_high_m.y },
                               { -s, c, 0 },
                               { 0, 0, -1 } };
        set_cover(set, &side, (Vec2){ 2 * half, half_high_m.y }, weave);
    }
}

/* the paper seen from within, over its rim */
static void add_inside(LookSet *set, Vec3 foot, float turn_rad, float half, float high_m) {
    for (int32_t i = 0; i < 4; i++) {
        const float turn = turn_rad + 0.5f * PI_F * (float)i, c = cosf(turn), s = sinf(turn);
        const SetFace side = { { foot.x + half * (c - s), foot.y + half * (s + c),
                                 foot.z + high_m },
                               { s, -c, 0 },
                               { 0, 0, -1 } };
        set_signs(set, &side, (Vec2){ 2 * half, high_m }, &INSIDE);
    }
}

static void add_deck(LookSet *set, Vec3 middle, float turn_rad, float half, const SetWeave *weave) {
    const float c = cosf(turn_rad), s = sinf(turn_rad);
    const SetFace top = { { middle.x - half * (c + s), middle.y - half * (s - c), middle.z },
                          { c, s, 0 },
                          { s, -c, 0 } };
    set_cover(set, &top, (Vec2){ 2 * half, 2 * half }, weave);
}

/* What is so high over the water is seen in it as far below: there the line of sight goes through
 * the surface. The signs tremble aside as it moves. */
static void add_image(LookSet *set, Vec3 foot, Vec3 to_eye, float glow, float time_s, int32_t nth) {
    const Vec2 to = vec2_norm((Vec2){ to_eye.x, to_eye.y });
    const float per_m = hypotf(to_eye.x, to_eye.y) / fmaxf(to_eye.z, 0.2f);
    for (int32_t i = 0; i < IMAGE_ROWS * IMAGE_COLS; i++) {
        const int32_t row = i / IMAGE_COLS, col = i % IMAGE_COLS - IMAGE_COLS / 2;
        const float up_m = 0.045f * ((float)row + 0.6f), own = hash_unit(row, col, (uint32_t)nth);
        const float near_m = LANTERN_RAFT_M * 0.55f + up_m * per_m;
        const float sways = 0.012f * (1 + (float)row) *
                            sinf(5.1f * time_s + 1.3f * (float)row + TAU_F * hash_unit(nth, 0, 3));
        const float side_m = 0.05f * (float)col + sways;
        const float shines = 0.5f + 0.5f * sinf(7 * time_s * (0.7f + 0.6f * own) + TAU_F * own);
        const float fades = 1 - (float)row / IMAGE_ROWS;
        const SetFace flat = { { foot.x + to.x * near_m - to.y * side_m,
                                 foot.y + to.y * near_m + to.x * side_m, foot.z + 0.004f },
                               { -to.y, to.x, 0 },
                               { to.x, to.y, 0 } };
        set_sign(set, &flat,
                 &(SetSign){ { 0, 0 },
                             { 0.055f, 0.050f },
                             SET_FLAME,
                             "~-=~"[hash_u32((uint32_t)(i + 31 * nth)) & 3u],
                             IMAGE_TONE * glow * fades * (0.25f + shines) });
    }
}

static void add_lantern(LookSet *set, const RiverLantern *l, Vec3 at, float turn_rad, float glow,
                        int32_t lamp) {
    const Vec3 raft = { at.x, at.y, at.z - LANTERN_DRAFT_M };
    const float half = 0.5f * LANTERN_RAFT_M, paper = 0.5f * LANTERN_PAPER_M;
    add_box(set, raft, turn_rad, (Vec2){ half, RAFT_HIGH_M }, &RAFT);
    const Vec3 deck = { raft.x, raft.y, raft.z + RAFT_HIGH_M };
    add_deck(set, deck, turn_rad, half, &DECK);
    const int32_t vertices = set->mesh.vertex_count, letters = set->mesh.letter_count;
    add_box(set, deck, turn_rad, (Vec2){ paper, LANTERN_HIGH_M - RAFT_HIGH_M }, &PAPER);
    add_inside(set, deck, turn_rad, paper - 0.004f, LANTERN_HIGH_M - RAFT_HIGH_M);
    for (int32_t i = vertices; i < set->mesh.vertex_count; i++) {
        set->mesh.vertices[i].part = (uint8_t)(lamp + 1);
    }
    for (int32_t i = letters; i < set->mesh.letter_count; i++) {
        set->mesh.letters[i].lamp = (uint8_t)(lamp + 1);
    }
    if (glow > SHINES) { /* one sees the flame through the open top */
        const Vec3 flame = { at.x, at.y, at.z + LANTERN_HIGH_M - 0.02f };
        const float c = cosf(l->turn_rad), s = sinf(l->turn_rad);
        const SetFace top = { flame, { c, s, 0 }, { s, -c, 0 } };
        set_sign(set, &top, &(SetSign){ { 0, 0 }, { 0.10f, 0.12f }, SET_FLAME, '*', 0.9f * glow });
    }
}

void look_river_lanterns_collect(LookScene *look, const RiverLanterns *lanterns, int32_t lamps,
                                 float alpha) {
    LookSet tools = { .mesh = look->things };
    LookSet *set = &look->set;
    set->lamp_count = lamps;
    for (int32_t i = 0; i < LANTERNS_MAX && lanterns->made > 0 && lamps + i < LOOK_LAMPS; i++) {
        const RiverLantern *l = &lanterns->all[i];
        const float glow = lerpf(l->prev_glow, l->glow, alpha);
        const Vec3 world = vec3_lerp(l->prev, l->at, alpha);
        const Vec3 off = vec3_sub(world, set->at);
        const bool is_there = l->state != LANTERN_NONE;
        /* every one keeps its number, or the others would flicker when it goes */
        set->lamp[lamps + i] = (LookLamp){ .kind = LAMP_PLAIN };
        set->lamps[lamps + i] =
            (Vec4){ off.x, off.y, off.z + FLAME_UP_M, is_there ? STRENGTH * glow : 0 };
        set->lamp_count++;
        if (!is_there) {
            continue;
        }
        const Vec3 at = vec3_sub(world, look->origin);
        const float turn_rad = lerpf(l->prev_rad, l->turn_rad, alpha);
        add_lantern(&tools, l, at, turn_rad, glow, lamps + i);
        if (l->state == LANTERN_AFLOAT && glow > SHINES) {
            add_image(&tools, at, vec3_scale(look->camera.fwd, -1), glow * look->light.lamps,
                      look->time_s, i);
        }
    }
    look->things = tools.mesh;
}

void look_river_lanterns_glow(LookScene *look, const RiverLanterns *lanterns, int32_t lamps,
                              float alpha) {
    for (int32_t i = lamps; i < look->set.lamp_count; i++) {
        const RiverLantern *l = &lanterns->all[i - lamps];
        look->lamps.state[i].w = lerpf(l->prev_glow, l->glow, alpha);
    }
}
