#include "look_horse.h"

#include "footing.h"
#include "look_blow_flying.h"
#include "look_blow_letters.h"
#include "look_things.h"
#include "physics_constants.h"

#define SEEN_M 160.0f
#define PRINT_HALF_M 0.075f
#define PRINT_OVER_M 0.012f
#define PRINTS_LAST_S 90.0f
#define GRASS_HIDES_M 0.06f
#define LEGS_SHOW_FROM_MPS 2.5f
#define LEGS_SHOW_MPS 5.0f
#define DUST_LASTS_S 1.6f
#define DUST_FROM_HARD 0.3f
#define CRUMBS_FROM_HARD 0.45f /* a canter; a trot throws none */
#define CRUMBS_LEAVE_S 0.10f /* so long the hoof throws them */
#define CRUMBS_SEEN_S 0.03f
#define CRUMBS_LAST_S 1.0f
#define CRUMBS_MOST 90
#define CRUMBS_LIE_M 0.02f
#define DROP_PUSH 2.2f
#define WAKE_PUSH 0.11f

void look_horse_collect(LookScene *look, const LookFrom *from) {
    const Sim *sim = from->sim;
    const Horse *horse = &sim->horse;
    LookHorse *out = &look->horse;
    const Vec3 at = entity_at(&horse->body, from->alpha);
    out->is_seen = horse->is_there && !(look->tricks_off & LOOK_HORSE) &&
                   vec3_len(vec3_sub(at, look->about)) < SEEN_M;
    out->carries_her = out->is_seen && ride_carries(&sim->ride);
    out->at = vec3_sub(at, look->origin);
    out->shows_legs = out->is_seen ? smoothf(LEGS_SHOW_FROM_MPS, LEGS_SHOW_MPS, horse->walker.speed_mps) : 0;
    if (!out->is_seen) {
        return;
    }
    horse_pipes(horse, look->origin, from->alpha, out->pipes);
    const HorsePose *pose = &horse->gait.pose;
    const HorsePose now = horse_pose_at(&horse->gait, from->alpha);
    out->nostrils = vec3_sub(now.at[HORSE_NOSE], look->origin);
    out->blows = vec3_norm(vec3_sub(now.at[HORSE_NOSE], now.at[HORSE_POLL]));
    out->mps = horse->body.vel;
    look_add_sphere(look, pose->at[HORSE_GIRTH], 0.30f);
    look_add_sphere(look, pose->at[HORSE_CROUP], 0.28f);
    const uint32_t step = sim_step_count(sim);
    if (step == out->step) {
        return;
    }
    const HorseTracks *tracks = &sim->tracks;
    bool wades = false;
    for (int32_t nth = tracks->count - 1; nth >= 0 && nth > tracks->count - 1 - HOOF_COUNT; nth--) {
        const HorseTrack *track = &tracks->all[nth % HORSE_TRACKS_MAX];
        wades = wades || track->ground == FOOTING_WATER;
        if (track->ground == FOOTING_WATER && track->step > out->step) {
            look_rings_drop(&look->rings, (Vec2){ track->at.x, track->at.y }, 0.18f,
                            DROP_PUSH * (0.25f + track->hard));
        }
    }
    if (wades) { /* its legs push the water before them */
        for (int32_t i = 0; i < 2; i++) {
            const Vec3 leg = pose->at[horse_leg_joint(i ? HOOF_LEFT_FORE : HOOF_RIGHT_FORE, LEG_FETLOCK)];
            const Vec2 ahead = { cosf(horse->walker.heading_rad), sinf(horse->walker.heading_rad) };
            look_rings_wake(&look->rings, (Vec2){ leg.x, leg.y }, ahead, 0.16f,
                            WAKE_PUSH * horse->walker.speed_mps);
        }
    }
    out->step = step;
}

static void add_print(LookScene *look, const HorseTrack *track, float left) {
    const Vec3 ahead = { cosf(track->heading_rad), sinf(track->heading_rad), 0 };
    const Vec3 aside = { ahead.y, -ahead.x, 0 };
    add_letter(look, (BlowLetter){ .pos = vec3_add(track->at, (Vec3){ 0, 0, PRINT_OVER_M }),
                                   .along = vec3_scale(aside, PRINT_HALF_M),
                                   .over = vec3_scale(ahead, -1.25f * PRINT_HALF_M),
                                   .light = left,
                                   .white = BLOW_PRINT,
                                   .glyph = (float)('U' - ' ') }); /* open behind, as a hoof is */
}

/* A hoof that comes down hard digs in and pushes back: crumbs of earth and torn grass leave it one after the
 * other, backwards and up. */
static void add_crumbs(LookScene *look, const HorseTrack *track, uint32_t seed, float age_s) {
    const Vec2 back = { -cosf(track->heading_rad), -sinf(track->heading_rad) };
    const float hard = (track->hard - CRUMBS_FROM_HARD) / (1 - CRUMBS_FROM_HARD);
    for (int32_t i = 0; i < (int32_t)(CRUMBS_MOST * hard); i++) {
        const float flies_s = age_s - CRUMBS_LEAVE_S * hash_unit(i, 1, seed);
        if (flies_s < CRUMBS_SEEN_S) { /* still at the hoof */
            continue;
        }
        const float light = hash_unit(i, 2, seed); /* small ones fly farther */
        const float up_mps = hard * lerpf(1.2f, 3.6f, hash_unit(i, 3, seed));
        const float back_mps = hard * lerpf(1.0f, 4.0f, light), aside_mps = hard * lerpf(-0.8f, 0.8f, hash_unit(i, 4, seed));
        const float s = fminf(flies_s, 2 * up_mps / GRAVITY_MPS2); /* then it lies */
        Vec3 pos = { track->at.x + s * (back_mps * back.x - aside_mps * back.y),
                     track->at.y + s * (back_mps * back.y + aside_mps * back.x), 0 };
        pos.z = terrain_height(look->terrain, pos.x, pos.y) + CRUMBS_LIE_M +
                s * (up_mps - 0.5f * GRAVITY_MPS2 * s);
        const float turned = TAU_F * (hash_unit(i, 5, seed) + 2.0f * s);
        const Vec3 along = vec3_add(vec3_scale(look->camera.right, cosf(turned)),
                                    vec3_scale(look->camera.up, sinf(turned)));
        const Vec3 over = vec3_norm(vec3_cross(vec3_sub(look->camera.eye, pos), along));
        const float half_m = lerpf(0.040f, 0.016f, sqrtf(light));
        const bool is_turf = track->grass_m > GRASS_HIDES_M && hash_unit(i, 6, seed) < 0.35f;
        const uint32_t pick = hash2_u32(i, 7, seed);
        add_letter(look, (BlowLetter){ .pos = pos,
                                       .along = vec3_scale(along, 0.6f * half_m),
                                       .over = vec3_scale(over, half_m),
                                       .light = 1 - age_s / CRUMBS_LAST_S,
                                       .white = BLOW_CRUMB + (is_turf ? 0.9f : 0.25f * light),
                                       .glyph = (pick >> 4) % 12 == 0 ? 'o' - ' ' : sign_of(".,':", pick) });
    }
}

void look_horse_letters(LookScene *look, const Sim *sim) {
    const HorseTracks *tracks = &sim->tracks;
    if (!look->horse.is_seen) {
        return;
    }
    const int32_t first = tracks->count > HORSE_TRACKS_MAX ? tracks->count - HORSE_TRACKS_MAX : 0;
    for (int32_t nth = first; nth < tracks->count; nth++) {
        const HorseTrack *track = &tracks->all[nth % HORSE_TRACKS_MAX];
        const float age_s = (float)(sim_step_count(sim) - track->step) * SIM_DT_S;
        const bool is_soft = track->ground == FOOTING_SOIL || track->ground == FOOTING_SAND ||
                             track->ground == FOOTING_WET_SAND;
        if (is_soft && track->hard > CRUMBS_FROM_HARD && age_s < CRUMBS_LAST_S) {
            add_crumbs(look, track, hash_u32((uint32_t)nth), age_s);
        }
        if (!is_soft || track->grass_m > GRASS_HIDES_M) {
            continue;
        }
        if (age_s < PRINTS_LAST_S) {
            add_print(look, track, 1 - smoothf(0.7f * PRINTS_LAST_S, PRINTS_LAST_S, age_s));
        }
        if (track->is_dry && track->hard > DUST_FROM_HARD && age_s < DUST_LASTS_S) {
            const BanditKnock dust = { .at = track->at,
                                       .hard = lerpf(0.25f, 0.62f, track->hard),
                                       .steps = (int32_t)(sim_step_count(sim) - track->step) };
            look_blow_add_dust(look, &dust, (uint32_t)nth * 7919u, 1 - look->back_s / SIM_DT_S);
        }
    }
}
