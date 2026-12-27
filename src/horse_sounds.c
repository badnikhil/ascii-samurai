#include "horse_sounds.h"

#include "hoof_sounds.h"

#define SIZE 1.9f
#define SOFTEST 0.9f /* against a walking heel of hers */
#define HARDEST 5.5f
#define NEIGH_S 1.3f
#define NEIGH_EVERY 5 /* steps from one piece of it to the next: it trembles */
#define WHISTLE_S 0.62f

/* clang-format off */
static const StruckSound SNORT = { 0, 0.010f, 0, 0.020f, 0.190f, 66, { 350, 3200, 1500 } };
static const StruckSound NEIGH = { 900, 0.060f, 74, 0.008f, 0.060f, 60, { 900, 4200, 9000 } };
static const StruckSound WHISTLE = { 1900, 0.040f, 66, 0.020f, 0.060f, 44, { 2500, 7000, 30000 } };
/* clang-format on */

static void tone(HorseSounds *sounds, StruckSound sound, float from_hz, float to_hz, float hold_s,
                 Vec3 at, const Ears *ears, SoundStep *out);

void horse_sounds_init(HorseSounds *sounds, const Sim *sim) {
    *sounds = (HorseSounds){ .beats = sim->tracks.count,
                             .calls = sim->horse.calls,
                             .snorts = sim->horse.snorts,
                             .whistles = sim->ride.whistles,
                             .neighs_s = -1,
                             .whistles_s = -1 };
    rng_seed(&sounds->rng, hash_u32(sim_seed(sim) + 7));
}

void horse_sounds_hear(HorseSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out) {
    const Vec3 nose = sim->horse.gait.pose.at[HORSE_NOSE];
    for (; sounds->beats < sim->tracks.count; sounds->beats++) {
        const HorseTrack *track = &sim->tracks.all[sounds->beats % HORSE_TRACKS_MAX];
        const HoofBeat beat = { { (FootingKind)track->ground, track->grass_m },
                                lerpf(SOFTEST, HARDEST, track->hard), SIZE, track->at };
        hoof_sounds_add(&sounds->rng, &beat, ears, out);
    }
    if (sounds->snorts != sim->horse.snorts) {
        sounds->snorts = sim->horse.snorts;
        hoof_sounds_strike(&sounds->rng, &SNORT, 1, nose, ears, out);
    }
    /* up quickly, then down in a tremble */
    sounds->neighs_s = sounds->calls != sim->horse.calls ? 0 : sounds->neighs_s;
    sounds->calls = sim->horse.calls;
    if (sounds->neighs_s >= 0) {
        const float part = sounds->neighs_s / NEIGH_S;
        const float hz = part < 0.15f ? lerpf(700, 1250, part / 0.15f) : lerpf(1250, 480, (part - 0.15f) / 0.85f);
        if ((int32_t)(sounds->neighs_s * SIM_HZ + 0.5f) % NEIGH_EVERY == 0) {
            StruckSound piece = NEIGH;
            piece.tone_db -= 10 * part;
            tone(sounds, piece, hz, 0.90f * hz, 0.045f, nose, ears, out);
        }
        sounds->neighs_s = part < 1 ? sounds->neighs_s + SIM_DT_S : -1;
    }
    /* two notes, the second one higher and longer */
    sounds->whistles_s = sounds->whistles != sim->ride.whistles ? 0 : sounds->whistles_s;
    sounds->whistles = sim->ride.whistles;
    if (sounds->whistles_s >= 0) {
        const Vec3 lips = sim->gait.body.joint[JOINT_HEAD];
        const float second_s = 0.24f;
        if (sounds->whistles_s == 0) {
            tone(sounds, WHISTLE, 1750, 1850, 0.16f, lips, ears, out);
        } else if (sounds->whistles_s >= second_s && sounds->whistles_s < second_s + SIM_DT_S) {
            tone(sounds, WHISTLE, 1900, 2700, 0.30f, lips, ears, out);
        }
        sounds->whistles_s = sounds->whistles_s < WHISTLE_S ? sounds->whistles_s + SIM_DT_S : -1;
    }
}

/* one that is held and glides */
static void tone(HorseSounds *sounds, StruckSound sound, float from_hz, float to_hz, float hold_s,
                 Vec3 at, const Ears *ears, SoundStep *out) {
    const int32_t first = out->strike_count;
    sound.tone_hz = from_hz;
    hoof_sounds_strike(&sounds->rng, &sound, 1, at, ears, out);
    if (out->strike_count > first) {
        out->strikes[first].hold_s = hold_s;
        out->strikes[first].tone_to_hz = out->strikes[first].tone_hz * to_hz / from_hz;
    }
}
