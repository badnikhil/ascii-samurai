#include "sim_boat.h"

#include "reed_beds.h"
#include "sim_splash.h"

#define SHORE_STEP_M 0.05f
#define LOOKS_ROUND 36
#define LOOKS_EVERY_RAD 0.04f
#define AFLOAT_M 1.72f /* its middle lies so far out from the edge of the water */
#define ARRIVES_M 0.09f
#define COMES_NEAR_M 0.5f
#define LAST_STEPS_MPS 0.7f
#define KEYS_WALK 0.75f
#define GIVES_UP_S 9.0f
#define TURNED_RAD 0.15f
#define WIND_AT_M 0.7f
#define WATER_ROUGHNESS_M 0.001f
#define BLADE_KG 0.22f /* of water that a blade throws about as it turns */
#define STROKE_MPS 2.4f
#define PEG_KNOCKS_NS 9.0f
#define SHOVES_N 260.0f /* her leg, for a third of a second */
#define SHOVES_ENDS_M 2.0f
#define HER_MIDDLE_M 0.92f /* over her soles */

static Vec2 shore_that_way(const Sim *sim, Vec2 middle, Vec2 way) {
    const float far_m = 2 * sim->biomes.places[PLACE_POND].radius_m;
    float out_m = 0;
    Vec2 at = middle;
    while (terrain_height(&sim->terrain, at.x, at.y) < sim->biomes.pond_level_m && out_m < far_m) {
        out_m += SHORE_STEP_M;
        at = vec2_add(middle, vec2_scale(way, out_m));
    }
    return at;
}

/* no reeds stand round the boat there */
static bool is_open(Vec2 shore, Vec2 out) {
    for (int32_t i = 0; i < 9; i++) {
        const Vec2 off = { -1.0f * (float)(i / 3), 1.0f * (float)(i % 3 - 1) };
        if (reed_bed_at(vec2_add(shore, vec2_rot(off, atan2f(out.y, out.x))))) {
            return false;
        }
    }
    return true;
}

void sim_boat_lay(Sim *sim) {
    if (!sim->biomes.biome) {
        return;
    }
    const Vec2 middle = sim->biomes.places[PLACE_POND].at_m;
    const Vec2 to_village = vec2_norm(vec2_sub(sim->biomes.places[PLACE_VILLAGE].at_m, middle));
    const float level_m = sim->biomes.pond_level_m;
    /* the open shore that is nearest to the village */
    Vec2 out = to_village, shore = shore_that_way(sim, middle, out);
    for (int32_t i = 1; i <= LOOKS_ROUND && !is_open(shore, out); i++) {
        out = vec2_rot(to_village, (float)(i % 2 ? i : -i) * LOOKS_EVERY_RAD);
        shore = shore_that_way(sim, middle, out);
    }
    boat_lay(&sim->boat, &sim->terrain, vec2_sub(shore, vec2_scale(out, AFLOAT_M)),
             atan2f(-out.y, -out.x), level_m);
    sim->aboard = (Aboard){ .state = ABOARD_NOT };
}

/* up to the place where she gets in, turned to the boat */
static Input go_to_it(Sim *sim) {
    Aboard *aboard = &sim->aboard;
    const HeroMotion her = sim_hero_motion(sim);
    const Vec2 at = { her.pos.x, her.pos.y }, left_m = vec2_sub(aboard->ashore, at);
    const Vec2 to_boat = vec2_sub((Vec2){ sim->boat.pose.at.x, sim->boat.pose.at.y }, at);
    Input keys = input_neutral();
    if (vec2_len(left_m) > COMES_NEAR_M) {
        keys.move = vec2_scale(vec2_norm(left_m), KEYS_WALK);
        keys.aim = vec2_norm(left_m);
        return keys;
    }
    const AboardPlace first = aboard_place(aboard, &sim->boat, &sim->terrain);
    const bool is_beside = fabsf(boat_local(&sim->boat.pose, at).x) < 2;
    sim->hero.facing_rad = is_beside ? first.faces_rad : atan2f(to_boat.y, to_boat.x);
    if (vec2_len(left_m) > ARRIVES_M) {
        hero_take_step(&sim->hero, left_m, LAST_STEPS_MPS);
        return keys;
    }
    if (fabsf(remainderf(her.heading_rad - sim->hero.facing_rad, TAU_F)) < TURNED_RAD &&
        vec2_len((Vec2){ her.vel.x, her.vel.y }) < 4 * HERO_STILL_MPS) {
        aboard->state = ABOARD_GETS_IN;
        aboard->ashore = at;
        aboard->time_s = 0;
    }
    return keys;
}

Input sim_boat_input(Sim *sim, const Input *in) {
    Aboard *aboard = &sim->aboard;
    Boat *boat = &sim->boat;
    if (!boat->is_there || sim->hero_entity == SIM_NO_HERO) {
        return *in;
    }
    boat->wish = (BoatWish){ 0, 0, false };
    if (aboard_carries(aboard)) {
        if (aboard->state == ABOARD_ROWS) {
            const Vec2 keys = vec2_rot(in->move, -boat->pose.heading_rad);
            boat->wish = (BoatWish){ keys.x, keys.y, in->held[ACT_RUN] };
            if (in->pressed[ACT_INTERACT]) {
                (void)aboard_leave(aboard, boat, &sim->terrain);
            }
        }
        Input left = input_neutral();
        left.aim = in->aim;
        return left;
    }
    if (aboard->state == ABOARD_GOES) {
        if (vec2_len(in->move) > 0 || aboard->time_s > GIVES_UP_S || sim->swim.floats) {
            aboard->state = ABOARD_NOT; /* the keys take her away again */
            return *in;
        }
        return go_to_it(sim);
    }
    const bool is_free = sim->sword.move == MOVE_SHEATHED && !sim->duel.runs && !sim->sit.sits &&
                         !sim->exchange.runs && !sim->swim.floats && !ride_carries(&sim->ride) &&
                         sim->archery.does == ARCHERY_AWAY && sim->skim.does == SKIM_IDLE &&
                         !whetstone_runs(&sim->whetstone) && !sim->lantern_hand.is_on &&
                         sim->kneel.state == KNEEL_NOT;
    if (in->pressed[ACT_INTERACT] && is_free &&
        aboard_begin(aboard, boat, &sim->terrain, &sim->world.ents[sim->hero_entity])) {
        Input left = input_neutral();
        left.aim = in->aim;
        return left;
    }
    return *in;
}

/* the blade that turns about leaves a whirl, is heard, and the oar knocks on its peg */
static void tell_stroke(Sim *sim) {
    const Boat *boat = &sim->boat;
    const Vec3 at = boat_point(&boat->pose, boat_oar_point(&boat->oar, -0.85f * OAR_BLADE_M));
    if (at.z < boat->level_m) {
        (void)sim_splash(sim, &(Splash){ .at = at, .kg = BLADE_KG, .mps = STROKE_MPS });
    }
    const Vec3 peg = boat_point(&boat->pose, boat_oar_point(&boat->oar, 0));
    wood_tell(&sim->wood, &(WoodKnock){ .kind = WOOD_KNOCK, .at_m = peg, .to_m = peg,
                                        .kg = 1, .hard = PEG_KNOCKS_NS });
}

/* With one foot in the boat she shoves it off with the other, towards the deeper end. */
static float shove_off(const Sim *sim, float on_boat) {
    const BoatPose *pose = &sim->boat.pose;
    const Vec3 stern = boat_point(pose, (Vec3){ -SHOVES_ENDS_M, 0, 0 });
    const Vec3 bow = boat_point(pose, (Vec3){ SHOVES_ENDS_M, 0, 0 });
    const float deeper_m = terrain_height(&sim->terrain, stern.x, stern.y) -
                           terrain_height(&sim->terrain, bow.x, bow.y);
    return on_boat > 0 && on_boat < 1 ? copysignf(SHOVES_N, deeper_m) : 0;
}

void sim_boat_step(Sim *sim) {
    Boat *boat = &sim->boat;
    if (!boat->is_there) {
        return;
    }
    BoatAround around = { .terrain = &sim->terrain, .level_m = sim->biomes.pond_level_m };
    const Vec2 at = { boat->pose.at.x, boat->pose.at.y };
    around.wind_mps = vec2_scale(wind_at_ref(&sim->wind, at.x, at.y),
                                 wind_height_factor(WIND_AT_M, WATER_ROUGHNESS_M));
    if (aboard_carries(&sim->aboard)) {
        const AboardPlace place = aboard_place(&sim->aboard, boat, &sim->terrain);
        const Vec3 hips = sim->gait.body.joint[JOINT_PELVIS];
        const Vec2 on = boat_local(&boat->pose, (Vec2){ hips.x, hips.y });
        around.load_kg = place.on_boat * HERO_MASS_KG;
        around.load_at = (Vec3){ on.x, on.y, BOAT_DECK_M + HER_MIDDLE_M };
        around.is_rowed = sim->aboard.state == ABOARD_ROWS && sim->aboard.grips >= 1;
        around.aside_rad = -sim->aboard.side * ABOARD_ASIDE_RAD;
    }
    if (sim->aboard.state == ABOARD_GETS_IN) {
        around.shove_n = shove_off(sim, around.load_kg / HERO_MASS_KG);
    }
    const int32_t strokes = boat->strokes;
    boat_step(boat, &around, SIM_DT_S);
    if (boat->strokes != strokes) {
        tell_stroke(sim);
    }
    if (sim->aboard.state != ABOARD_NOT) {
        aboard_step(&sim->aboard, boat, SIM_DT_S);
    }
}

void sim_boat_carry(Sim *sim) {
    if (sim->hero_entity == SIM_NO_HERO || !sim->boat.is_there) {
        return;
    }
    Entity *her = &sim->world.ents[sim->hero_entity];
    if (!aboard_carries(&sim->aboard)) {
        aboard_keep_out(&sim->boat, her);
        return;
    }
    const AboardPlace place = aboard_place(&sim->aboard, &sim->boat, &sim->terrain);
    her->pos = place.feet;
    her->vel = (Vec3){ sim->boat.mps.x, sim->boat.mps.y, 0 };
    her->grounded = true;
    sim->hero.facing_rad = sim->hero.heading_rad = place.faces_rad;
}

void sim_boat_body(Sim *sim) {
    if (aboard_carries(&sim->aboard)) {
        const AboardPlace place = aboard_place(&sim->aboard, &sim->boat, &sim->terrain);
        aboard_pose(&sim->aboard, &sim->boat, &place, &sim->gait);
        sim->sword.left_busy = 1;
    }
}
