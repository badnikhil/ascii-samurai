#include "look_boat.h"

#include "look_scene.h"
#include "look_swim.h"
#include "physics_constants.h"
#include "sim.h"
#include "village_faces.h"

#define HULL_FACES_MAX 400
#define STRAKES 2      /* boards one over the other in each side */
#define DECK_BOARDS 5
#define RIM_HALF_M 0.028f
#define SEAT_HALF_M 0.035f
#define PEG_HALF_M 0.03f
#define LOOM_HALF_M 0.026f
#define BLADE_HALF_M 0.085f
#define BLADE_THICK_M 0.022f
#define BLADE_FROM_M 0.75f /* from the peg: before that the oar is round */
#define ALONG 1.0f /* boards that run along the hull, as VillageFace.glow */

/* The bow lifts the water and the stern leaves a hollow, all along the hull; pushes are by eye. */
#define BOW_PUSH 0.95f /* in one step, for each m/s */
#define SIDE_PUSH 0.22f
#define STERN_PUSH 0.40f
#define HEAVE_PUSH 0.9f /* for each m/s up or down of its rim */
#define BLADE_PUSH 0.16f
#define DRIP_BROAD_M 0.07f
#define DRIP_PUSH 2.4f
#define DRIP_HALF_M 0.012f
#define WAKES_FROM_MPS 0.05f

static struct { /* on the boat; made once */
    VillageFace hull[HULL_FACES_MAX], loom[16], blade[16];
    int32_t hull_count, loom_count, blade_count;
} BUILT;

static Vec3 side_at(float x, float side, float up) {
    const BoatRib rib = boat_rib_at(x);
    return (Vec3){ x, side * lerpf(rib.low_half, rib.rim_half, up),
                   lerpf(rib.low_z, rib.rim_z, up) };
}

/* the strakes of one side, with a rim on them */
static void add_side(Site3 *site, float side) {
    for (int32_t i = 0; i + 1 < BOAT_RIBS; i++) {
        const float aft = BOAT_RIB[i].x, fore = BOAT_RIB[i + 1].x;
        const float a = side > 0 ? fore : aft, b = side > 0 ? aft : fore;
        for (int32_t k = 0; k < STRAKES; k++) {
            const float low = (float)k / STRAKES, high = (float)(k + 1) / STRAKES;
            (void)add_face_lit(site, (Vec3[4]){ side_at(a, side, high), side_at(b, side, high),
                                                side_at(a, side, low), side_at(b, side, low) },
                               FACE_BOARDS, ALONG);
        }
        add_beam(site, side_at(aft, side, 1), side_at(fore, side, 1), RIM_HALF_M, FACE_BOARDS);
    }
}

static void add_end(Site3 *site, float x) {
    (void)add_face_lit(site, (Vec3[4]){ side_at(x, 1, 1), side_at(x, -1, 1), side_at(x, 1, 0),
                                        side_at(x, -1, 0) },
                       FACE_BOARDS, ALONG);
    add_beam(site, side_at(x, 1, 1), side_at(x, -1, 1), 1.3f * RIM_HALF_M, FACE_BOARDS);
}

static void add_deck(Site3 *site) {
    for (int32_t i = 0; i + 1 < BOAT_RIBS; i++) {
        const float aft = BOAT_RIB[i].x, fore = BOAT_RIB[i + 1].x;
        for (int32_t k = 0; k < DECK_BOARDS; k++) {
            Vec3 c[4];
            for (int32_t n = 0; n < 4; n++) {
                const float x = n & 1 ? fore : aft;
                const float share = 2 * (float)(k + 1 - (n >> 1)) / DECK_BOARDS - 1;
                const BoatRib rib = boat_rib_at(x);
                const float z = fmaxf(rib.low_z + 0.02f, BOAT_DECK_M);
                const float up = (z - rib.low_z) / (rib.rim_z - rib.low_z);
                c[n] = (Vec3){ x, share * lerpf(rib.low_half, rib.rim_half, up), z };
            }
            add_face(site, c, FACE_BOARDS);
        }
    }
}

static void add_seat(Site3 *site, float x) {
    add_board(site, (Vec3[4]){ side_at(x - 0.12f, 1, 0.82f),
                               side_at(x + 0.12f, 1, 0.82f), side_at(x - 0.12f, -1, 0.82f),
                               side_at(x + 0.12f, -1, 0.82f) },
              SEAT_HALF_M, FACE_BOARDS);
}

static int32_t build(VillageFace *faces, int32_t room, void (*add)(Site3 *site)) {
    VillageLook built = { .faces = faces, .room = room };
    Site3 site = { .look = &built, .seed = 0xb0a7u };
    add(&site);
    return built.face_count;
}

static void add_hull(Site3 *site) {
    add_side(site, 1);
    add_side(site, -1);
    add_end(site, BOAT_RIB[0].x);
    add_end(site, BOAT_RIB[BOAT_RIBS - 1].x);
    add_deck(site);
    add_seat(site, 0.55f);
    add_seat(site, 1.55f);
    const Vec3 peg = boat_oar_point(&(OarPose){ 0, 0 }, 0);
    add_beam(site, (Vec3){ peg.x, 0, BOAT_RIB[0].rim_z }, (Vec3){ peg.x, 0, peg.z + 0.05f }, PEG_HALF_M,
             FACE_WOOD);
}

/* both along x from the peg; the oar is turned as it lies */
static void add_loom(Site3 *site) {
    add_beam(site, (Vec3){ 0, 0, 0 }, (Vec3){ OAR_LOOM_M, 0, 0 }, LOOM_HALF_M, FACE_BOARDS);
}
static void add_blade(Site3 *site) {
    add_beam(site, (Vec3){ 0, 0, 0 }, (Vec3){ -BLADE_FROM_M, 0, 0 }, LOOM_HALF_M, FACE_BOARDS);
    add_board(site, (Vec3[4]){ { -OAR_BLADE_M, BLADE_HALF_M, 0 }, { -BLADE_FROM_M, 0.5f * BLADE_HALF_M, 0 },
                               { -OAR_BLADE_M, -BLADE_HALF_M, 0 }, { -BLADE_FROM_M, -0.5f * BLADE_HALF_M, 0 } },
              BLADE_THICK_M, FACE_BOARDS);
}

/* ---- where they are now ---- */

/* What is under water is not drawn: from outside the surface hides it, from inside the boards. */
static void cut_at_water(FacePart *part, float level_m) {
    for (int32_t end = 0; end < 2; end++) {
        const float top = part->face.corner[end].z, low = part->face.corner[end + 2].z;
        const float down = top > low ? clampf((top - level_m) / (top - low), 0, 1) : 1;
        part->part[end] = (Vec2){ (float)end, 0 };
        part->part[end + 2] = (Vec2){ (float)end, down };
    }
}

/* the same of the oar, whose faces run along it, the blade's end lower than the peg */
static void cut_oar_at_water(FacePart *part, float level_m) {
    for (int32_t row = 0; row < 2; row++) {
        for (int32_t end = 0; end < 2; end++) {
            const float own = part->face.corner[2 * row + end].z;
            const float other = part->face.corner[2 * row + 1 - end].z;
            const float in = own >= level_m   ? 0
                             : other > level_m ? (level_m - own) / (other - own)
                                               : 1 - (float)end; /* all of it is under: no width */
            part->part[2 * row + end].x = end == 0 ? in : 1 - in;
        }
    }
}

static FacePart *add_part(VillageLook *look, const VillageFace *face) {
    if (look->part_count == VILLAGE_PARTS_MAX) {
        return NULL;
    }
    FacePart *part = &look->parts[look->part_count++];
    *part = (FacePart){ .face = *face,
                        .part = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } } };
    return part;
}

static void add_oar(VillageLook *look, const BoatPose *pose, const OarPose *oar, const Vec3 *blade_up,
                    float level_m) {
    for (int32_t i = 0; i < BUILT.loom_count + BUILT.blade_count; i++) {
        const bool is_loom = i < BUILT.loom_count;
        FacePart *part =
            add_part(look, is_loom ? &BUILT.loom[i] : &BUILT.blade[i - BUILT.loom_count]);
        if (!part) {
            return;
        }
        const float end_m = is_loom ? 1 : -1;
        const Vec3 peg = boat_oar_point(oar, 0);
        const Vec3 along = vec3_scale(vec3_sub(boat_oar_point(oar, end_m), peg), end_m);
        const Vec3 across = vec3_norm(vec3_cross(*blade_up, along));
        const Vec3 over = vec3_cross(along, across);
        for (int32_t k = 0; k < 4; k++) {
            const Vec3 c = part->face.corner[k];
            const Vec3 at = vec3_add(vec3_add(peg, vec3_scale(along, c.x)),
                                     vec3_add(vec3_scale(across, c.y), vec3_scale(over, c.z)));
            part->face.corner[k] = vec3_sub(boat_point(pose, at), look->at);
        }
        cut_oar_at_water(part, level_m);
    }
}

void look_boat_collect(VillageLook *look, const Sim *sim, float alpha) {
    const Boat *boat = &sim->boat;
    if (!boat->is_there || !village_look_make_parts(look)) {
        return;
    }
    if (BUILT.hull_count == 0) {
        BUILT.hull_count = build(BUILT.hull, HULL_FACES_MAX, add_hull);
        BUILT.loom_count = build(BUILT.loom, 16, add_loom);
        BUILT.blade_count = build(BUILT.blade, 16, add_blade);
    }
    const BoatPose pose = boat_pose_at(boat, alpha);
    const OarPose oar = boat_oar_at(boat, alpha);
    for (int32_t i = 0; i < BUILT.hull_count; i++) {
        FacePart *part = add_part(look, &BUILT.hull[i]);
        if (!part) {
            return;
        }
        for (int32_t k = 0; k < 4; k++) {
            part->face.corner[k] = vec3_sub(boat_point(&pose, part->face.corner[k]), look->at);
        }
        cut_at_water(part, boat->level_m - look->at.z);
    }
    /* she turns her wrists: the blade slants one way going and the other coming */
    const float slants = 0.6f * boat->works * sinf(TAU_F * boat->stroke) * (boat->wish.ahead < 0 ? -1 : 1);
    add_oar(look, &pose, &oar, &(Vec3){ 0, sinf(slants), cosf(slants) },
            boat->level_m - look->at.z);
}

/* ---- the water ---- */

void look_boat_rings(LookRings *rings, const Sim *sim) {
    const Boat *boat = &sim->boat;
    if (!boat->is_there) {
        return;
    }
    const BoatPose *pose = &boat->pose;
    const Vec2 ahead = { cosf(pose->heading_rad), sinf(pose->heading_rad) };
    const Vec2 aside = { -ahead.y, ahead.x };
    const float mps = vec2_dot(boat->mps, ahead);
    const Vec2 at = { pose->at.x, pose->at.y };
#define PLACE(x, y) vec2_add(at, vec2_add(vec2_scale(ahead, x), vec2_scale(aside, y)))
    if (fabsf(mps) > WAKES_FROM_MPS) {
        for (int32_t side = -1; side <= 1; side += 2) {
            const float out = (float)side;
            look_rings_wake(rings, PLACE(1.55f, out * 0.22f), vec2_scale(ahead, copysignf(1, mps)), 0.20f,
                            BOW_PUSH * fabsf(mps));
            look_rings_drop(rings, PLACE(0.6f, out * 0.72f), 0.12f, -SIDE_PUSH * fabsf(mps));
            look_rings_drop(rings, PLACE(-2.15f, out * 0.30f), 0.18f, STERN_PUSH * fabsf(mps));
        }
    }
    for (int32_t i = 0; i < 6; i++) { /* rocking it sends out waves from its sides */
        const float x = -1.6f + 0.8f * (float)(i / 2 * 2), out = i % 2 ? 0.68f : -0.68f;
        const float up_mps = boat->rises_mps + x * boat->pitches_radps + out * boat->rolls_radps;
        look_rings_drop(rings, PLACE(x, out), 0.16f, -HEAVE_PUSH * up_mps);
    }
#undef PLACE
    const OarPose *oar = &boat->oar;
    const Vec3 blade = boat_point(pose, boat_oar_point(oar, -0.8f * OAR_BLADE_M));
    const float sweeps_mps = (oar->sweep_rad - boat->oar_prev.sweep_rad) / SIM_DT_S * -0.8f * OAR_BLADE_M;
    if (blade.z < boat->level_m && fabsf(sweeps_mps) > WAKES_FROM_MPS) {
        look_rings_wake(rings, (Vec2){ blade.x, blade.y }, vec2_scale(aside, copysignf(1, sweeps_mps)), 0.09f,
                        BLADE_PUSH * fabsf(sweeps_mps));
    }
    for (int32_t i = 0; i < BOAT_DRIPS && i < boat->dripped; i++) {
        const BoatDrip *drip = &boat->drips[i];
        if (drip->age_s >= drip->lands_s && drip->age_s - SIM_DT_S < drip->lands_s) {
            look_rings_drop(rings, (Vec2){ drip->from.x, drip->from.y }, DRIP_BROAD_M, DRIP_PUSH);
        }
    }
}

void look_boat_drops(LookScene *look, const Sim *sim) {
    const Boat *boat = &sim->boat;
    for (int32_t i = 0; boat->is_there && i < BOAT_DRIPS && i < boat->dripped; i++) {
        const BoatDrip *drip = &boat->drips[i];
        const float t = drip->age_s - look->back_s;
        if (t >= 0 && t < drip->lands_s) {
            const Vec3 at = { drip->from.x, drip->from.y,
                              drip->from.z - 0.5f * GRAVITY_MPS2 * t * t };
            look_swim_add_drop(look, at, (Vec3){ 0.02f, 0, -0.1f - GRAVITY_MPS2 * t }, DRIP_HALF_M,
                               (uint32_t)i);
        }
    }
}
