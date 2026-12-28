#include "look_bell.h"

#include <math.h>

#include "bell_tower.h"
#include "look_blow_letters.h"
#include "sim.h"
#include "village_faces.h"

#define FAR_M 130.0f /* from the middle of the village; beyond this it is not looked for */

/* its form; VillageFace.glow says what is cast on it: as BRONZE in village.glsl */
#define SIDES 24
#define PLAIN 0.0f
#define BAND 0.3f
#define BOSS 0.6f
#define SEAT 0.9f
#define PANELS 4 /* with a strap between each two; 27 bosses in each: 108, one for each blow */
#define BOSS_COLUMNS 9
#define BOSS_ROWS 3
#define BOSS_OUT_M 0.045f
#define BOSS_HALF_M 0.021f
#define SEAT_HALF_M 0.145f
#define FACES_MOST 1400
#define LOOSE_MOST 120

#define ROPE_HALF_M 0.017f
#define PULL_ROPE_HALF_M 0.021f

/* its lanterns swing like pendulums of this length under the gust; by eye */
#define LAMP_GUST 1.1f
#define LAMP_DAMPS 0.9f

/* the ring */
#define RING_LETTERS 3200 /* at the most; */
#define RING_PER_M 380    /* and so many for each metre that it has gone */
#define RING_THICK_M 0.10f
#define RING_LINES 5 /* it goes out as a dome, shown by some of its circles, so far up: rad */
static const float LINE_UP_RAD[RING_LINES] = { 0, 0.16f, 0.34f, 0.56f, 0.82f };
#define RING_LETTER 1.25f /* of a letter of LETTER_M */
#define RING_BRIGHT 3.2f  /* so soon it has all of its light, from its own strength on */
#define RAIN_SHOWS 0.4f   /* mm/h: from here on there is enough in the air, */
#define SNOW_SHOWS 0.15f  /* the same of snow, */
#define MIST_SHOWS 0.12f  /* and of look->mist */
#define WATER_CELL_M 0.42f
#define WATER_HALF_CELLS 30 /* the field of waves reaches 12.8 m */
#define WATER_BROAD_M 0.075f
#define WATER_PUSH 3.0f

static const char RING_SIGNS[] = "~-=~";

static struct { /* on the axes of the bell, z up from its mouth; made once */
    VillageFace faces[FACES_MOST];
    int32_t count, outside;
} BELL;

static Vec3 wall_at(float turn, float up, float off_m) {
    const float half = bell_half_m(up) + off_m;
    return (Vec3){ half * cosf(turn), half * sinf(turn), up };
}

/* a piece of the wall between two heights, seen from outside; inside: from within */
static void add_ring(Site3 *site, float low, float high, float off_m, float what, bool is_inside) {
    for (int32_t i = 0; i < SIDES; i++) {
        const float a = TAU_F * ((float)i - 0.5f) / SIDES, b = a + TAU_F / SIDES;
        const float left = is_inside ? b : a, right = is_inside ? a : b;
        const bool is_strap = !is_inside && i % (SIDES / PANELS) == 0;
        (void)add_face_lit(site,
                           (Vec3[4]){ wall_at(left, high, off_m), wall_at(right, high, off_m),
                                      wall_at(left, low, off_m), wall_at(right, low, off_m) },
                           FACE_BRONZE, is_strap && what == PLAIN ? BAND : what);
    }
}

static void add_boss(Site3 *site, float turn, float up) {
    const float aside = BOSS_HALF_M / bell_half_m(up);
    Vec3 foot[4], top[4];
    for (int32_t i = 0; i < 4; i++) {
        const float right = i & 1 ? 1 : -1, over = i & 2 ? -1 : 1;
        foot[i] = wall_at(turn + right * aside, up + over * BOSS_HALF_M, 0);
        top[i] = wall_at(turn + 0.7f * right * aside, up + 0.7f * over * BOSS_HALF_M, BOSS_OUT_M);
    }
    static const int32_t ROUND[5] = { 2, 3, 1, 0, 2 };
    (void)add_face_lit(site, top, FACE_BRONZE, BOSS);
    for (int32_t i = 0; i < 4; i++) {
        const int32_t a = ROUND[i], b = ROUND[i + 1];
        (void)add_face_lit(site, (Vec3[4]){ top[a], top[b], foot[a], foot[b] }, FACE_BRONZE, BAND);
    }
}

/* a lotus cast on the side where the beam strikes, and one opposite */
static void add_seat(Site3 *site, float turn) {
    const Vec2 out = { cosf(turn), sinf(turn) }, right = { -out.y, out.x };
    const float far_m = bell_half_m(BELL_STRIKE_UP_M) + 0.012f;
    Vec3 corner[4];
    for (int32_t i = 0; i < 4; i++) {
        const float x = (i & 1 ? 1 : -1) * SEAT_HALF_M, z = (i & 2 ? -1 : 1) * SEAT_HALF_M;
        corner[i] = (Vec3){ far_m * out.x + x * right.x, far_m * out.y + x * right.y,
                            BELL_STRIKE_UP_M + z };
    }
    (void)add_face_lit(site, corner, FACE_BRONZE, SEAT);
}

static void build_bell(void) {
    VillageLook built = { .faces = BELL.faces, .room = FACES_MOST };
    Site3 site = { .look = &built, .seed = 0xbe11u };
    static const float EDGES[] = { 0,     0.06f, 0.14f, 0.21f, 0.28f, 0.42f, 0.56f, 0.63f, 0.80f,
                                   0.90f, 0.96f, 1.12f, 1.29f, 1.36f, 1.46f, 1.53f, BELL_HIGH_M };
    static const bool IS_BAND[] = { true,  false, true, false, false, false, true, false,
                                    false, true, false, false, true, false, false, false };
    const int32_t rings = (int32_t)(sizeof IS_BAND / sizeof IS_BAND[0]);
    for (int32_t i = 0; i < rings; i++) {
        add_ring(&site, EDGES[i], EDGES[i + 1], IS_BAND[i] ? 0.010f : 0, IS_BAND[i] ? BAND : PLAIN,
                 false);
    }
    for (int32_t i = 0; i < PANELS * BOSS_COLUMNS * BOSS_ROWS; i++) {
        const int32_t column = i % BOSS_COLUMNS, row = i / BOSS_COLUMNS % BOSS_ROWS;
        const int32_t panel = i / BOSS_COLUMNS / BOSS_ROWS;
        const float within = ((float)column + 0.5f) / BOSS_COLUMNS - 0.5f;
        const float turn = TAU_F / PANELS * ((float)panel + 0.5f + 0.78f * within);
        add_boss(&site, turn, 1.025f + 0.10f * (float)row);
    }
    add_seat(&site, 0);
    add_seat(&site, PI_F);
    BELL.outside = built.face_count;
    add_ring(&site, 0.02f, 0.40f, -BELL_LIP_THICK_M, PLAIN, true);
    add_ring(&site, 0.40f, 0.95f, -0.06f, PLAIN, true);
    add_ring(&site, 0.95f, 1.46f, -0.05f, PLAIN, true);
    for (int32_t i = 0; i < SIDES; i++) { /* the broad edge of the lip, seen from below */
        const float a = TAU_F * ((float)i - 0.5f) / SIDES, b = a + TAU_F / SIDES;
        (void)add_face_lit(&site,
                           (Vec3[4]){ wall_at(a, 0, 0), wall_at(b, 0, 0),
                                      wall_at(a, 0.02f, -BELL_LIP_THICK_M),
                                      wall_at(b, 0.02f, -BELL_LIP_THICK_M) },
                           FACE_BRONZE, BAND);
    }
    /* two dragons hold the hook: here a loop */
    const Vec3 loop[] = { { 0, 0.20f, BELL_HIGH_M - 0.04f }, { 0, 0.17f, BELL_HIGH_M + 0.15f },
                          { 0, 0.05f, BELL_HIGH_M + 0.23f }, { 0, -0.05f, BELL_HIGH_M + 0.23f },
                          { 0, -0.17f, BELL_HIGH_M + 0.15f }, { 0, -0.20f, BELL_HIGH_M - 0.04f } };
    for (int32_t i = 0; i < 5; i++) {
        add_beam(&site, loop[i], loop[i + 1], 0.045f, FACE_BRONZE);
    }
    BELL.count = built.face_count;
}

int32_t look_bell_signs(void) {
    int32_t signs = 0;
    for (int32_t i = 0; i < BELL.outside; i++) {
        signs += BELL.faces[i].cols * BELL.faces[i].rows;
    }
    return signs;
}

/* faces that `add` builds in the world are parts of this picture alone */
typedef struct {
    VillageFace faces[LOOSE_MOST];
    VillageLook built;
    Site3 site;
} Loose;

static void begin(Loose *loose, uint32_t seed) {
    loose->built = (VillageLook){ .faces = loose->faces, .room = LOOSE_MOST };
    loose->site = (Site3){ .look = &loose->built, .seed = seed };
}

static void add_part(VillageLook *look, const VillageFace *face) {
    if (look->part_count < VILLAGE_PARTS_MAX) {
        FacePart *part = &look->parts[look->part_count++];
        *part = (FacePart){ .face = *face,
                            .part = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } } };
        for (int32_t k = 0; k < 4; k++) {
            part->face.corner[k] = vec3_sub(face->corner[k], look->at);
        }
    }
}

static void add_loose(VillageLook *look, const Loose *loose) {
    for (int32_t i = 0; i < loose->built.face_count; i++) {
        add_part(look, &loose->faces[i]);
    }
}

static void add_beam_and_ropes(VillageLook *look, const Sim *sim, float beam_rad) {
    static Loose loose;
    const TempleBell *bell = &sim->bell;
    begin(&loose, 0xbea3u);
    const Vec3 end = { BEAM_LONG_M, 0, 0 }, start = { 0, 0, 0 };
    const float thick = BEAM_HALF_M;
    add_round_beam(&loose.site, bell_beam_place(bell, beam_rad, start),
                   bell_beam_place(bell, beam_rad, end), (Vec2){ thick, 0.9f * thick }, FACE_WOOD);
    const float middle = 0.5f * BEAM_LONG_M, ropes_up = BEAM_UP_M + BEAM_ROPES_M;
    const float face_m = bell_half_m(BELL_STRIKE_UP_M) + BEAM_GAP_M;
    for (int32_t s = -1; s <= 1; s += 2) {
        const float x = middle + 0.5f * (float)s * BEAM_ROPES_APART_M;
        const Vec3 hook = bell_to_world(bell, (Vec3){ face_m + x, 0, ropes_up });
        for (int32_t side = -1; side <= 1; side += 2) { /* round the beam on both sides */
            const Vec3 at = { x, 1.02f * (float)side * thick, 0 };
            add_cord(&loose.site, hook, bell_beam_place(bell, beam_rad, at), ROPE_HALF_M,
                     FACE_BUNDLE);
        }
        add_round_beam(&loose.site, bell_beam_place(bell, beam_rad, (Vec3){ x - 0.05f, 0, 0 }),
                       bell_beam_place(bell, beam_rad, (Vec3){ x + 0.05f, 0, 0 }),
                       (Vec2){ 1.10f * thick, 1.10f * thick }, FACE_BUNDLE);
    }
    const float grips = fmaxf(sim->bell_hers.grips, sim->bell_his.grips);
    const Vec3 rope = bell_rope_end(bell, beam_rad, grips);
    const Vec3 tied = bell_beam_place(bell, beam_rad, (Vec3){ BEAM_LONG_M - 0.08f, 0, -thick });
    add_cord(&loose.site, tied, rope, PULL_ROPE_HALF_M, FACE_BUNDLE);
    add_cord(&loose.site, rope, vec3_add(rope, (Vec3){ 0, 0, -0.32f }), PULL_ROPE_HALF_M,
             FACE_BUNDLE);
    /* the iron link between the loop of the bell and the beam that carries it */
    const Vec3 link = { 0, 0, BELL_MOUTH_UP_M + BELL_HOOK_UP_M };
    add_cord(&loose.site, bell_to_world(bell, vec3_add(link, (Vec3){ 0, 0, 0.12f })),
             bell_rocked(bell, bell->rock_rad, (Vec3){ 0, 0, BELL_HIGH_M + 0.20f }), 0.030f,
             FACE_BRONZE);
    add_loose(look, &loose);
}

/* It is a pendulum too, and what it did follows from the ring alone: the gust gives it one push as
 * it comes by. */
static float lamp_lean_rad(const TempleBell *bell, Vec3 hook, float now_age_s) {
    const float far_m = hypotf(hook.x - bell->ring.at.x, hook.y - bell->ring.at.y);
    const float since_s = now_age_s - far_m / BELL_RING_MPS;
    if (bell->struck == 0 || since_s < 0) {
        return 0;
    }
    const BellRing ring = { true, bell->ring.at, 0, bell->ring.hard };
    const float long_m = TOWER_LAMP_CORD_M + 0.5f * VILLAGE_LANTERN_TALL_M;
    const float turns = sqrtf(9.81f / long_m);
    return LAMP_GUST * bell_ring_left(&ring, far_m) * expf(-LAMP_DAMPS * since_s) *
           sinf(turns * since_s);
}

static void add_lamp(VillageLook *look, const Sim *sim, float side, float age_s) {
    static const Vec3 AT = TOWER_LAMP_M;
    static Loose loose;
    const TempleBell *bell = &sim->bell;
    const Vec3 hook = bell_to_world(bell, (Vec3){ side * AT.x, side * AT.y, AT.z });
    const Vec3 rests = vec3_sub(hook, (Vec3){ 0, 0, TOWER_LAMP_CORD_M +
                                                        0.5f * VILLAGE_LANTERN_TALL_M });
    int32_t lamp = -1;
    for (int32_t i = 0; i < look->lamp_count; i++) {
        const Vec3 at = { look->lamps[i].x, look->lamps[i].y, look->lamps[i].z };
        lamp = vec3_len(vec3_sub(vec3_add(look->at, at), rests)) < 0.05f ? i : lamp;
    }
    begin(&loose, side > 0 ? 0x1a3u : 0x1a4u);
    loose.built.lamp_count = VILLAGE_LAMPS_MAX; /* it has one already */
    const float cord = TOWER_LAMP_CORD_M - VILLAGE_LANTERN_CORD_M;
    add_cord(&loose.site, (Vec3){ 0, 0, 0 }, (Vec3){ 0, 0, -cord }, 0.012f, FACE_WOOD);
    add_paper_lantern(&loose.site, (Vec3){ 0, 0, -cord });
    const float lean = lamp_lean_rad(bell, hook, age_s), c = cosf(lean), s = sinf(lean);
    const Vec2 out = vec2_norm((Vec2){ hook.x - bell->ring.at.x, hook.y - bell->ring.at.y });
    for (int32_t i = 0; i < loose.built.face_count; i++) {
        VillageFace *face = &loose.faces[i];
        face->lamp = face->stuff == FACE_LANTERN ? (uint8_t)(lamp + 1) : 0;
        for (int32_t k = 0; k < 4; k++) { /* turned about its hook, away from the bell */
            const Vec3 p = face->corner[k];
            const float along = p.x * out.x + p.y * out.y, goes = along * c - p.z * s - along;
            face->corner[k] = vec3_add(hook, (Vec3){ p.x + goes * out.x, p.y + goes * out.y,
                                                     along * s + p.z * c });
        }
    }
    if (lamp >= 0) {
        const float under = hook.z - rests.z;
        look->lamps_moved_m[lamp] = (Vec3){ under * s * out.x, under * s * out.y, under * (1 - c) };
    }
    add_loose(look, &loose);
}

void look_bell_collect(VillageLook *look, const Sim *sim, float alpha) {
    const TempleBell *bell = &sim->bell;
    if (!bell->is_there || !village_look_make_parts(look)) {
        return;
    }
    const Vec3 her = sim_hero_motion(sim).pos;
    if (vec3_len(vec3_sub(her, bell->floor)) > FAR_M) {
        return;
    }
    if (BELL.count == 0) {
        build_bell();
    }
    const float rock = lerpf(bell->rock_prev_rad, bell->rock_rad, alpha);
    for (int32_t i = 0; i < BELL.count; i++) {
        VillageFace face = BELL.faces[i];
        for (int32_t k = 0; k < 4; k++) {
            face.corner[k] = bell_rocked(bell, rock, face.corner[k]);
        }
        add_part(look, &face);
    }
    add_beam_and_ropes(look, sim, lerpf(bell->beam_prev_rad, bell->beam_rad, alpha));
    const float age_s = bell->since_s + (alpha - 1) * SIM_DT_S;
    add_lamp(look, sim, 1, age_s);
    add_lamp(look, sim, -1, age_s);
}

/* The skin of the water trembles all along the ring as it goes by: many fine rings at once. */
void look_bell_rings(LookRings *rings, const Sim *sim) {
    const BellRing *ring = &sim->bell.ring;
    if (!ring->is_on) {
        return;
    }
    const int32_t ix = floor_to_i32(rings->centre.x / WATER_CELL_M);
    const int32_t iy = floor_to_i32(rings->centre.y / WATER_CELL_M);
    const int32_t half = WATER_HALF_CELLS;
    for (int32_t i = 0; i < 4 * half * half; i++) {
        const int32_t x = ix - half + i % (2 * half), y = iy - half + i / (2 * half);
        const Vec2 at = { ((float)x + hash_unit(x, y, 0x3a1u)) * WATER_CELL_M,
                          ((float)y + hash_unit(x, y, 0x3a2u)) * WATER_CELL_M };
        const float hard = bell_ring_meets(ring, at);
        if (hard > 0) {
            look_rings_drop(rings, at, WATER_BROAD_M, WATER_PUSH * hard);
        }
    }
}

/* 0..1: how much there is in the air for it to be seen in */
static float air_shows(const LookScene *look, const Sim *sim) {
    return fminf(smoothf(0, SNOW_SHOWS, sim->snow.rate_mm_h) +
                     smoothf(0, RAIN_SHOWS, sim->rain.rate_mm_h) +
                     smoothf(0, MIST_SHOWS, look->mist),
                 1);
}

void look_bell_ring(LookScene *look, const Sim *sim) {
    const BellRing *ring = &sim->bell.ring;
    const float shows = ring->is_on ? air_shows(look, sim) : 0;
    const float out_m = BELL_RING_MPS * fmaxf(ring->age_s - look->back_s, 0);
    const float left = bell_ring_left(ring, out_m);
    const float light = shows * fminf(RING_BRIGHT * left, 1);
    const int32_t count = (int32_t)(fminf(RING_PER_M * out_m, RING_LETTERS) *
                                    lerpf(0.4f, 1, look->quality.of[QUALITY_SMALL]));
    for (int32_t i = 0; i < count && light > 0.02f; i++) {
        const float turn = TAU_F * (float)i / (float)count;
        const float up = LINE_UP_RAD[i % RING_LINES];
        const float far_m = out_m - RING_THICK_M * hash_unit(i, 3, 0x416u);
        const Vec3 way = { cosf(turn) * cosf(up), sinf(turn) * cosf(up), sinf(up) };
        const Vec3 pos = vec3_add(ring->at, vec3_scale(way, fmaxf(far_m, 0.1f)));
        if (pos.z < terrain_height(look->terrain, pos.x, pos.y) + 0.10f) {
            continue;
        }
        const Vec3 to_eye = vec3_sub(look->camera.eye, pos);
        const float eye_m = fmaxf(vec3_len(to_eye), 1);
        const float lens = fminf(look->camera.half_view / ORBIT_HALF_VIEW, 1);
        const float half_m =
            0.5f * RING_LETTER * lens * LETTER_M * powf(eye_m / LETTER_USUAL_M, LETTER_POWER);
        const Vec3 along = { -way.y, way.x, 0 };
        add_letter(look, (BlowLetter){ .pos = pos,
                                       .along = vec3_scale(vec3_norm(along), 0.7f * half_m),
                                       .over = vec3_scale(vec3_norm(vec3_cross(to_eye, along)), half_m),
                                       .light = light * (0.5f + 0.5f * hash_unit(i, 4, 0x416u)),
                                       .white = BLOW_STEAM,
                                       .glyph = sign_of(RING_SIGNS, hash_u32((uint32_t)i)) });
    }
}
