#include "look_archery.h"

#include <string.h>

#include "archery.h"
#include "arrows.h"
#include "hash.h"
#include "look_scene.h"
#include "set_build.h"
#include "sim.h"

/* a sign on a thin thing is at least so many of 1080 rows high, or it is lost */
#define LEAST_PX 11.0f
#define ROWS 1080.0f
#define BROAD 0.55f /* of its height */
#define OVERLAP 0.80f /* thin lines of signs close up */

#define BOW_THICK_M 0.013f
#define SHAFT_THICK_M 0.008f
#define STRING_THICK_M 0.004f
#define FEATHER_WIDE_M 0.024f
#define QUIVER_LONG_M 0.52f
#define QUIVER_M 0.055f
#define QUIVER_ARROWS 7
#define FEATHERS_M 0.17f /* of an arrow's end */
#define TRAIL_SIGNS 3 /* for each step of its flight */
#define TRAIL_S 0.8f
#define TRAIL_HIGH_M 0.10f
#define TRAIL_TONE 1.7f
#define QUIVERS_HZ 27.0f
#define QUIVERS_S 0.28f
#define HOLE_M 0.06f
#define LAMPS_MOST 2 /* PERF: burning tips that light what is round them, the newest */
#define LAMP_UP_M 0.08f
#define LAMP_STRONG 0.55f /* 1 lights a yard */
#define SPARKS_OFF_STONE 90
#define SPARK_MPS 6.0f

typedef struct { /* what a line of signs is made of */
    const char *signs; /* one after the other */
    uint8_t stuff;
    float high_m; /* of a sign seen from near */
    float tone;
} Line;

static const Line LIMB = { "H|H#", SET_BEAM, 0.050f, 2.2f };
static const Line BINDING = { "=", SET_RED, 0.055f, 1.6f };
static const Line STRING = { "|", SET_WOOD, 0.040f, 1.4f };
static const Line SHAFT = { "|", SET_BAMBOO, 0.045f, 1.8f };
static const Line FEATHERS = { "HXHN", SET_WOOD, 0.058f, 1.5f };
static const Line POINT = { "A", SET_STONE, 0.060f, 1.6f };

typedef struct {
    LookSet set; /* borrows the mesh of the things of this picture */
    const LookScene *look;
    float alpha;
} Kit;

static void add_line(Kit *kit, Vec3 from, Vec3 to, const Line *line);
static void add_bow(Kit *kit, const Archery *archery);
static void add_quiver(Kit *kit, const Skeleton *body);
static void add_rod(Kit *kit, Vec3 from, Vec3 to, float thick_m, uint8_t stuff);
static void add_arrow(Kit *kit, Vec3 tip, Vec3 way, bool burns);
static void add_shot(Kit *kit, const Arrow *arrow);
static void add_trail(Kit *kit, const Sim *sim);
static void add_hole(Kit *kit, const ArrowHole *hole);
static void throw_sparks(LookScene *look, const Sim *sim);

void look_archery_collect(LookScene *look, const LookFrom *from) {
    const Sim *sim = from->sim;
    const Archery *archery = &sim->archery;
    Kit kit = { { .mesh = look->things }, look, from->alpha };
    if (archery->is_worn && look->has_her) {
        add_bow(&kit, archery);
        add_quiver(&kit, &sim->gait.body);
    }
    if (archery->has_arrow) {
        const Vec3 nock = vec3_lerp(archery->was_nock, archery->nock, from->alpha);
        const Vec3 way =
            vec3_norm(vec3_lerp(archery->was_arrow_way, archery->arrow_way, from->alpha));
        add_arrow(&kit, vec3_add(nock, vec3_scale(way, ARROW_LONG_M)), way, archery->burns_s > 0);
    }
    for (int32_t i = 0; i < arrows_count(&sim->arrows); i++) {
        if (sim->arrows.all[i].state != ARROW_NONE) {
            add_shot(&kit, &sim->arrows.all[i]);
        }
    }
    add_trail(&kit, sim);
    for (int32_t i = 0; i < ARROW_HOLES && (uint32_t)i < sim->arrows.torn; i++) {
        add_hole(&kit, &sim->arrows.holes[i]);
    }
    look->things = kit.set.mesh;
    throw_sparks(look, sim);
}

/* Signs one after the other along a way in the world, each with its foot to `from` and its face to
 * the eye. */
static void add_line(Kit *kit, Vec3 from, Vec3 to, const Line *line) {
    const OrbitView *camera = &kit->look->camera;
    const Vec3 way = vec3_sub(to, from), up = vec3_norm(way);
    const Vec3 to_eye = vec3_sub(camera->eye, vec3_lerp(from, to, 0.5f));
    const float px_m = 2 * camera->half_view * vec3_len(to_eye) / ROWS;
    const float high_m = fmaxf(line->high_m, LEAST_PX * px_m), long_m = vec3_len(way);
    const int32_t count = (int32_t)fmaxf(roundf(long_m / (OVERLAP * high_m)), 1);
    const Vec3 right = vec3_norm(vec3_cross(up, to_eye));
    for (int32_t i = 0; i < count; i++) {
        const Vec3 at = vec3_add(from, vec3_scale(way, ((float)i + 0.5f) / (float)count));
        const SetFace face = { vec3_sub(at, kit->look->origin), right, vec3_scale(up, -1) };
        set_sign(&kit->set, &face,
                 &(SetSign){ .cell_m = { BROAD * high_m, high_m },
                             .stuff = line->stuff,
                             .glyph = line->signs[(size_t)i % strlen(line->signs)],
                             .tone = line->tone });
    }
}

/* the dark body under the signs: it hides what is behind and throws a shadow */
static void add_limb(Kit *kit, const Vec3 *places, Vec3 aside) {
    enum { SIDES = 6 };
    MeshRing rings[YUMI_LIMB_PLACES];
    Vec3 points[YUMI_LIMB_PLACES * SIDES];
    for (int32_t i = 0; i < YUMI_LIMB_PLACES; i++) {
        const Vec3 before = places[i > 0 ? i - 1 : 0];
        const Vec3 after = places[i + 1 < YUMI_LIMB_PLACES ? i + 1 : i];
        const Vec3 over = vec3_norm(vec3_cross(aside, vec3_sub(after, before)));
        const float thick_m = BOW_THICK_M * (1 - 0.35f * (float)i / (YUMI_LIMB_PLACES - 1));
        rings[i] = (MeshRing){ vec3_sub(places[i], kit->look->origin), vec3_scale(aside, thick_m),
                               vec3_scale(over, thick_m) };
    }
    mesh_net_round(rings, YUMI_LIMB_PLACES, SIDES, points);
    mesh_add_net(&kit->set.mesh,
                 &(MeshNet){ points, SIDES, YUMI_LIMB_PLACES, true, SET_BEAM, MESH_KEPT });
    for (int32_t i = 0; i + 1 < YUMI_LIMB_PLACES; i++) {
        add_line(kit, places[i], places[i + 1], i % 4 == 0 ? &BINDING : &LIMB);
    }
}

static void add_bow(Kit *kit, const Archery *archery) {
    const YumiPlace *was = &archery->was_bow, *is = &archery->bow;
    const Vec3 up = vec3_norm(vec3_lerp(was->up, is->up, kit->alpha));
    const Vec3 ahead = vec3_lerp(was->ahead, is->ahead, kit->alpha);
    const YumiPlace place = {
        vec3_lerp(was->grip, is->grip, kit->alpha),
        vec3_norm(vec3_sub(ahead, vec3_scale(up, vec3_dot(ahead, up)))), up
    };
    const float string_m = lerpf(archery->was_string_m, archery->string_m, kit->alpha);
    const YumiShape shape = yumi_bent(&place, fmaxf(string_m, 0.5f * YUMI_BRACE_M));
    const Vec3 aside = vec3_cross(place.ahead, place.up);
    add_limb(kit, shape.upper, aside);
    add_limb(kit, shape.lower, aside);
    const Vec3 ends[2] = { shape.lower[YUMI_LIMB_PLACES - 1], shape.upper[YUMI_LIMB_PLACES - 1] };
    for (int32_t i = 0; i < 2; i++) {
        add_rod(kit, ends[i], shape.nock, STRING_THICK_M, SET_WOOD);
        add_line(kit, ends[i], shape.nock, &STRING);
    }
}

/* on her back, the feathers over her right shoulder */
static void add_quiver(Kit *kit, const Skeleton *body) {
    static const SetWeave LACQUER = { "#=#H", SET_RED, { 0.030f, 0.036f }, 1.8f, 0.2f };
    enum { SIDES = 10 };
    const Vec3 neck = skeleton_joint_at(body, JOINT_NECK, kit->alpha);
    const BodyAxes *chest = &body->chest;
    const Vec3 up = vec3_norm(body_axes_vector(chest, (Vec3){ 0.02f, -0.20f, 1 }));
    const Vec3 mouth = vec3_add(neck, body_axes_vector(chest, (Vec3){ -0.185f, -0.10f, -0.10f }));
    const Vec3 foot = vec3_sub(mouth, vec3_scale(up, QUIVER_LONG_M));
    const Vec3 aside = vec3_norm(vec3_cross(up, chest->fwd)), out = vec3_cross(up, aside);
    const Vec3 ends[2] = { mouth, foot };
    MeshRing rings[2];
    for (int32_t i = 0; i < 2; i++) {
        rings[i] = (MeshRing){ vec3_sub(ends[i], kit->look->origin), vec3_scale(aside, QUIVER_M),
                               vec3_scale(out, QUIVER_M) };
    }
    Vec3 points[2 * SIDES];
    mesh_net_round(rings, 2, SIDES, points);
    set_net(&kit->set, points, SIDES, 2, true, &LACQUER);
    for (int32_t i = 0; i < QUIVER_ARROWS; i++) {
        const float turn = TAU_F * (float)i / QUIVER_ARROWS, far_m = 0.6f * QUIVER_M;
        const Vec3 off = vec3_add(vec3_scale(aside, far_m * cosf(turn)),
                                  vec3_scale(out, far_m * sinf(turn)));
        const Vec3 end = vec3_add(vec3_add(mouth, vec3_scale(off, 1.5f)),
                                  vec3_scale(up, 0.19f + 0.04f * hash_unit(i, 0, 3)));
        const Vec3 feathers = vec3_sub(end, vec3_scale(up, 0.8f * FEATHERS_M));
        add_line(kit, vec3_add(mouth, off), feathers, &SHAFT);
        add_rod(kit, feathers, end, FEATHER_WIDE_M, SET_BEAM);
        add_line(kit, feathers, end, &FEATHERS);
    }
}

/* a thin solid under a line of signs: these alone leave no depth, and the lens would take what is
 * behind them for the arrow or the string */
static void add_rod(Kit *kit, Vec3 from, Vec3 to, float thick_m, uint8_t stuff) {
    enum { SIDES = 5 };
    const Vec3 way = vec3_norm(vec3_sub(to, from));
    const Vec3 right = vec3_norm(vec3_cross(way, (Vec3){ 0.6f, 0.5f, 0.62f }));
    const Vec3 thick[2] = { vec3_scale(right, 0.5f * thick_m),
                            vec3_scale(vec3_cross(right, way), 0.5f * thick_m) };
    const MeshRing rings[2] = { { vec3_sub(from, kit->look->origin), thick[0], thick[1] },
                                { vec3_sub(to, kit->look->origin), thick[0], thick[1] } };
    Vec3 points[2 * SIDES];
    mesh_net_round(rings, 2, SIDES, points);
    mesh_add_net(&kit->set.mesh, &(MeshNet){ points, SIDES, 2, true, stuff, MESH_KEPT });
}

static void add_arrow(Kit *kit, Vec3 tip, Vec3 way, bool burns) {
    static const Line BURNS = { "@", SET_FLAME, 0.070f, 1.0f };
    const Vec3 end = vec3_sub(tip, vec3_scale(way, ARROW_LONG_M));
    const Vec3 feathers = vec3_add(end, vec3_scale(way, FEATHERS_M));
    const Vec3 head = vec3_sub(tip, vec3_scale(way, 0.06f));
    add_rod(kit, end, head, SHAFT_THICK_M, SET_BAMBOO);
    add_rod(kit, end, feathers, FEATHER_WIDE_M, SET_BEAM);
    add_line(kit, end, feathers, &FEATHERS);
    add_line(kit, feathers, head, &SHAFT);
    add_line(kit, head, tip, burns ? &BURNS : &POINT);
}

/* One that has just struck swings about where it sticks: its end, not its tip. */
static void add_shot(Kit *kit, const Arrow *arrow) {
    const Vec3 tip = vec3_lerp(arrow->was_tip, arrow->tip, kit->alpha);
    Vec3 way = vec3_norm(vec3_lerp(arrow->was_way, arrow->way, kit->alpha));
    if (arrow->state == ARROW_STICKS) {
        const float t = arrow->state_s - (1 - kit->alpha) * SIM_DT_S;
        const float off_m =
            arrow->quivers * expf(-t / QUIVERS_S) * cosf(TAU_F * QUIVERS_HZ * t);
        const Vec3 aside = vec3_norm(vec3_cross(way, (Vec3){ 0, 0, 1 }));
        const Vec3 over = vec3_cross(aside, way);
        way = vec3_norm(vec3_add(way, vec3_scale(over, off_m / ARROW_LONG_M)));
    }
    add_arrow(kit, tip, way, arrow->burns_s > 0);
}

/* The way it came hangs in the air as signs for a moment: so the eye sees all of its arc. They
 * face the eye, however much along its line of sight the arrow goes. */
static void add_trail(Kit *kit, const Sim *sim) {
    const Arrows *arrows = &sim->arrows;
    const OrbitView *camera = &kit->look->camera;
    for (uint32_t i = 0; i < ARROW_PASSES && i < arrows->passed; i++) {
        const ArrowPass *pass = &arrows->passes[i];
        const float age_s = ((float)(sim->clock.step - pass->step) + kit->alpha) * SIM_DT_S;
        const float left = 1 - age_s / TRAIL_S;
        if (left <= 0 || age_s < 2 * SIM_DT_S) { /* there is the arrow itself */
            continue;
        }
        const Vec3 way = vec3_sub(pass->to, pass->from);
        const Vec3 to_eye = vec3_norm(vec3_sub(camera->eye, pass->from));
        const Vec3 seen = vec3_sub(way, vec3_scale(to_eye, vec3_dot(way, to_eye)));
        for (int32_t n = 0; n < TRAIL_SIGNS; n++) {
            const Vec3 at = vec3_lerp(pass->from, pass->to, ((float)n + 0.5f) / TRAIL_SIGNS);
            const Line line = { left > 0.6f ? "|" : left > 0.3f ? ":" : ".", SET_PLASTER,
                                TRAIL_HIGH_M, TRAIL_TONE * left };
            add_line(kit, at, vec3_add(at, vec3_scale(vec3_norm(seen), 0.01f)), &line);
        }
    }
}

/* dark, with torn paper round it */
static void add_hole(Kit *kit, const ArrowHole *hole) {
    const Vec3 up = { 0, 0, 1 }, right = vec3_norm(vec3_cross(up, hole->out));
    const Vec3 at = vec3_sub(vec3_add(hole->at, vec3_scale(hole->out, 0.02f)), kit->look->origin);
    const Vec3 corner = vec3_add(vec3_sub(at, vec3_scale(right, 0.5f * HOLE_M)),
                                 vec3_scale(up, 0.5f * HOLE_M));
    const SetFace face = { corner, right, { 0, 0, -1 } };
    set_body(&kit->set, &face, (Vec2){ HOLE_M, HOLE_M }, SET_BEAM);
    static const char RAGS[] = "\\V//<>^A";
    for (int32_t i = 0; i < 8; i++) {
        const float turn = TAU_F * (float)i / 8;
        const Vec2 rag = { 0.5f * HOLE_M * (1 + 1.1f * cosf(turn)),
                           0.5f * HOLE_M * (1 - 1.1f * sinf(turn)) };
        set_sign(&kit->set, &face,
                 &(SetSign){ rag, { 0.030f, 0.040f }, SET_PLASTER, RAGS[i], 1.2f });
    }
}

int32_t look_archery_lamps(LookScene *look, const Sim *sim, int32_t lamps, float alpha) {
    const Archery *archery = &sim->archery;
    Vec3 tips[LAMPS_MOST];
    int32_t count = 0;
    if (archery->has_arrow && archery->burns_s > 0) {
        tips[count++] = vec3_add(vec3_lerp(archery->was_nock, archery->nock, alpha),
                                 vec3_scale(archery->arrow_way, ARROW_LONG_M));
    }
    for (int32_t back = 1; back <= arrows_count(&sim->arrows) && count < LAMPS_MOST; back++) {
        const Arrow *arrow = &sim->arrows.all[(sim->arrows.shot - (uint32_t)back) % ARROWS_MAX];
        if (arrow->state != ARROW_NONE && arrow->burns_s > 0) {
            tips[count++] = vec3_lerp(arrow->was_tip, arrow->tip, alpha);
        }
    }
    for (int32_t i = 0; i < count && lamps < LOOK_LAMPS; i++) {
        const Vec3 off = vec3_sub(tips[i], look->set.at);
        look->set.lamp[lamps] = (LookLamp){ .kind = LAMP_FIRE };
        look->set.lamps[lamps++] = (Vec4){ off.x, off.y, off.z + LAMP_UP_M, LAMP_STRONG };
    }
    return lamps;
}

static void throw_sparks(LookScene *look, const Sim *sim) {
    const Arrows *arrows = &sim->arrows;
    for (int32_t i = 0; i < ARROW_KNOCKS && (uint32_t)i < arrows->knocked; i++) {
        const ArrowKnock *knock = &arrows->knocks[i];
        const int32_t age = (int32_t)(sim->clock.step - knock->step);
        if (knock->what == ARROW_OFF_STONE && age < look->fires.new_steps) {
            look_fires_burst(&look->fires,
                             (LookBurst){ .at = vec3_sub(knock->at, look->origin),
                                          .mps = vec3_scale(knock->away, SPARK_MPS),
                                          .count = SPARKS_OFF_STONE });
        }
    }
}
