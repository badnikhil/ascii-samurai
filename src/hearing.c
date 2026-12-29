#include "hearing.h"

#include "fall_sound.h"

/* The rush of wind at an ear: 84.9 dB at 10 mph and 120.3 dB at 60 mph, so p grows with U^2.27
 * (Seidman et al. 2017, cyclists in a wind tunnel; read as a snippet of the abstract). Its spectrum
 * is flat below some 300 Hz and falls by 6 dB an octave above (reviews of hearing aids in wind);
 * that corner is an eddy's rate, so it goes with the speed. That it is 300 Hz at just this speed is
 * an assumption. */
#define HUSH_S 0.25f /* before the great ring */
#define HUSHED 0.96f
#define END_HUSHED 0.8f
#define END_HUSHES_IN_S 0.35f
#define END_HUSH_S 2.0f /* after the click: they have come down */
#define END_COMES_BACK_S 3.0f
#define WIND_TABLE_MPS 4.47f
#define WIND_TABLE_PA 0.352f
#define WIND_POWER 2.27f
#define WIND_CORNER_HZ 300.0f
/* no speaker of a laptop or a phone goes lower, and it would eat the room of what is heard */
#define WIND_LOWEST_HZ 35.0f
/* TASTE: so much of it is let through, -30 dB. One stops noticing the rush at one's own ears; at
 * its true level nothing else could be heard in a breeze. */
#define WIND_NOTICED 0.032f
/* TASTE: so much of her own speed is wind to her. Whoever runs stops noticing that rush, and at its
 * full level a run over bare ground was louder than her sword. */
#define OWN_WIND_NOTICED 0.5f
/* TASTE: above this, a wind of some 6 m/s at her ears, 2 parts in 10 of the true range in dB: the
 * limiter would bend a gale, and her steps with it. A storm still sounds higher and more restless.
 */
#define WIND_FULL_PA 0.0225f
#define WIND_FULL_POWER 0.2f
/* TASTE: and below it half of the range, or a light wind that is seen in the grass would not be
 * heard */
#define WIND_LIGHT_POWER 0.5f
/* In a cross wind the ear in the lee is the loud one: the air breaks away from the head there. How
 * much louder is an assumption, 6 dB between the two. */
#define WIND_LEE_PART 0.33f
/* the eddies that the wind field is too coarse for: their spread over the mean, and their size */
#define WIND_EDDY_SPREAD 0.25f
#define WIND_EDDY_M 1.5f
#define WIND_CALM_MPS 0.05f
/* TASTE: the air is never quite still. As loud as a quiet night in the country, some 30 dB, so that
 * the sound does not seem switched off when she walks as fast as the wind. */
#define STILL_AIR_PA 0.0006f
#define STILL_AIR_HZ 500.0f

/* The rustle: blades that rub and knock against each other. So many knocks a second as the tips are
 * fast, each with the energy of that speed: the power goes with v^3. RUSTLE_PA is one square metre
 * of dense grass at 1 m whose tips go 1 m/s. TASTE: set so that a meadow in a breeze of 6 m/s
 * comes to some 43 dB; no measured level for grass was found. */
#define RUSTLE_PA 0.014f
#define RUSTLE_KNOCKS_PER_S 9000.0f /* of that same square metre */
#define RUSTLE_MIN_KNOCKS_PER_S 150.0f
#define RUSTLE_LOW_HZ 1500.0f
#define RUSTLE_SHORT_HZ 9000.0f /* thin short blades knock shorter ... */
#define RUSTLE_LONG_HZ 5000.0f  /* ... than those of a metre */
#define RUSTLE_DRY_LOUDER 3.0f  /* in power: dead grass of winter against green */
#define RUSTLE_DRY_HIGHER 1.3f
#define RUSTLE_WET_MM_H 1.0f /* rain that halves the power: wet blades stick together */
/* the tufts asked: every one near her, whose legs push them, and one in FAR_STRIDE^2 beyond */
#define NEAR_CELLS 8
#define FAR_CELLS 64
#define FAR_STRIDE 4
/* the grass is driest in the middle of winter and green from May to September */
#define DRIEST_DAY 20

typedef struct {
    float left, right;    /* power at the ears */
    float knocks, metres; /* weighted by the power */
} Rustle;

typedef struct {
    int32_t cells, stride; /* so far each way, one tuft in stride^2 */
    int32_t hole_cells;    /* and not those of the ring inside */
} RustleRing;

static void hear_wind(const HearingFrom *from, const Ears *ears, SoundBed *out);
static void hear_grass(const HearingFrom *from, const Ears *ears, SoundBed *out);
static void add_ring(const Grass *grass, const Ears *ears, RustleRing ring, Rustle *sum);
static float dryness(const SimClock *clock);

void hearing_init(Hearing *hearing, const Sim *sim) {
    footsteps_init(&hearing->steps, sim);
    sword_sounds_init(&hearing->sword, sim);
    stone_sounds_init(&hearing->stones, sim);
    bamboo_sounds_init(&hearing->bamboo, sim);
    wood_sounds_init(&hearing->wood, sim);
    jar_sounds_init(&hearing->jars, sim);
    bell_sounds_init(&hearing->bell, sim);
    snow_sounds_init(&hearing->snow, sim);
    arrow_sounds_init(&hearing->arrows, sim);
    skim_sounds_init(&hearing->skim, &sim->skim, sim_seed(sim));
    bandit_sounds_init(&hearing->bandits, sim);
    deer_sounds_init(&hearing->deer, sim);
    fowl_sounds_init(&hearing->fowl, sim);
    horse_sounds_init(&hearing->horse, sim);
    fight_sounds_init(&hearing->fight, sim_seed(sim));
    koi_sounds_init(&hearing->koi, &sim->koi_catch, sim_seed(sim) + 5);
    whet_sounds_init(&hearing->whet, sim_seed(sim));
    lamp_sounds_init(&hearing->lamps, sim_seed(sim) + 6, sim_time_s(sim));
    rope_sounds_init(&hearing->ropes, sim);
    thunder_init(&hearing->thunder, sim_seed(sim) + 7);
    firework_sounds_init(&hearing->fireworks, sim_seed(sim) + 8);
}

/* From her leap until they lie, all else is almost silent; what is struck in it is heard as ever.
 */
static float end_hushes(const FightTale *tale) {
    if (tale->beat == BEAT_LEAP) {
        return END_HUSHED * clampf(tale->beat_s / END_HUSHES_IN_S, 0, 1);
    }
    if (tale->beat == BEAT_ALL_FALL) {
        return END_HUSHED * clampf(1 - (tale->beat_s - END_HUSH_S) / END_COMES_BACK_S, 0, 1);
    }
    return tale->beat > BEAT_LEAP ? END_HUSHED : 0;
}

static void hear_the_end(FightSounds *sounds, const Duel *duel, const Ears *ears, SoundStep *out) {
    const FightTale *tale = &duel->tale;
    if (tale->beat == BEAT_LEAP && tale->dash_s > 0 && tale->dash_s <= SIM_DT_S) {
        fight_sounds_leap(sounds, duel->fight.all[tale->of[BANDIT_KINDS]].hips, ears, out);
    }
    out->hushed = end_hushes(tale);
    for (int32_t i = 0; i < out->strike_count; i++) {
        SoundSides *gain = &out->strikes[i].gain;
        gain->left /= 1 - out->hushed;
        gain->right /= 1 - out->hushed;
    }
}

/* What met rings; her power presses on the ears; and before the great one goes out from her
 * everything falls silent. */
static void hear_fight(FightSounds *sounds, const Duel *duel, const Ears *ears, SoundStep *out) {
    const FightTale *tale = &duel->tale;
    fight_sounds_hear(sounds, &duel->fight, ears, out);
    const TaleSign *sign = &tale->sign;
    const bool is_hers = tale->beat < BEAT_LEAP; /* later it is only the air of those who fall */
    if (is_hers &&
        (sign->kind == SIGN_CRACK || sign->kind == SIGN_RING || sign->kind == SIGN_WAVE)) {
        const float hard = (sign->kind == SIGN_CRACK ? 0.7f : 1.0f) * sign->hard;
        fight_sounds_power(sounds, sign->at, hard, ears, out);
    }
    if (tale->beat == BEAT_ALL_ON_HER) {
        const float left_s = ALL_PRESS_S - tale->beat_s;
        out->hushed = left_s < HUSH_S ? HUSHED : 0;
    }
    if (tale->beat >= BEAT_LEAP) {
        hear_the_end(sounds, duel, ears, out);
    }
}

void hearing_step(Hearing *hearing, const HearingFrom *from, SoundStep *out) {
    const Ears ears = hearing_ears(from);
    *out = (SoundStep){ 0 };
    hear_wind(from, &ears, &out->bed[SOUND_BED_WIND]);
    hear_grass(from, &ears, &out->bed[SOUND_BED_GRASS]);
    const FallWater water = sim_fall_water(from->sim);
    fall_sound_hear(&water, &ears, &out->bed[SOUND_BED_FALL_ROAR], &out->bed[SOUND_BED_FALL_HISS]);
    /* the last ones are left out when a step is full */
    thunder_hear(&hearing->thunder, &from->sim->storm, &ears, out);
    firework_sounds_hear(&hearing->fireworks, &from->sim->fireworks, &ears, out);
    sword_sounds_hear(&hearing->sword, from->sim, &ears, out);
    bamboo_sounds_hear(&hearing->bamboo, from->sim, &ears, out);
    wood_sounds_hear(&hearing->wood, from->sim, &ears, out);
    bell_sounds_hear(&hearing->bell, from->sim, &ears, out);
    jar_sounds_hear(&hearing->jars, from->sim, &ears, out);
    snow_sounds_hear(&hearing->snow, from->sim, &ears, out);
    arrow_sounds_hear(&hearing->arrows, from->sim, &ears, out);
    rope_sounds_hear(&hearing->ropes, &from->sim->bridge, &ears, out);
    const GrassMown *mown = &from->sim->grass.mown;
    sword_sounds_mow(&hearing->sword, mown->at, mown->shoots, &ears, out);
    whet_sounds_hear(&hearing->whet, &from->sim->whetstone, &ears, out);
    horse_sounds_hear(&hearing->horse, from->sim, &ears, out);
    footsteps_hear(&hearing->steps, from->sim, from->paved_at, &ears, out);
    bandit_sounds_hear(&hearing->bandits, from->sim, from->paved_at, &ears, out);
    stone_sounds_hear(&hearing->stones, from->sim, from->paved_at, &ears, out);
    const LampsHeard lamps = { &from->sim->lamp_orders, &from->sim->terrain,
                               sim_time_s(from->sim) };
    lamp_sounds_hear(&hearing->lamps, &lamps, &ears, out);
    koi_sounds_hear(&hearing->koi, &from->sim->koi_catch, &ears, out);
    deer_sounds_hear(&hearing->deer, from->sim, from->paved_at, &ears, out);
    fowl_sounds_hear(&hearing->fowl, from->sim, &ears, out);
    skim_sounds_hear(&hearing->skim, &from->sim->skim, &ears, out);
    const FlashStep *flash = &from->sim->flash;
    if (flash_is_now(flash)) {
        fight_sounds_flash(&hearing->fight, flash->from, flash->to, &ears, out);
    }
    if (from->sim->duel.runs) {
        const ThrownKatana *thrown = &from->sim->thrown;
        if (duel_opening_catches(&from->sim->duel.opening, &from->sim->sit)) {
            fight_sounds_fingers(&hearing->fight, katana_tip(&thrown->pose), 1, &ears, out);
        }
        if (duel_opening_drops(&from->sim->duel.opening)) {
            fight_sounds_earth(&hearing->fight, thrown->pose.guard, 1, &ears, out);
        }
        hear_fight(&hearing->fight, &from->sim->duel, &ears, out);
    }
}

Ears hearing_ears(const HearingFrom *from) {
    const Sim *sim = from->sim;
    if (from->ears_at) {
        return (Ears){ *from->ears_at, from->screen_right };
    }
    Vec3 at = sim->gait.body.joint[JOINT_HEAD];
    if (sim->hero_entity == SIM_NO_HERO) {
        at = (Vec3){ 0.5f * sim->terrain.last_x_m, 0.5f * sim->terrain.last_y_m, 0 };
        at.z = terrain_height(&sim->terrain, at.x, at.y) + STATURE_M;
    }
    return (Ears){ at, from->screen_right };
}

/* the air as it goes past her: running through calm air rushes too */
static void hear_wind(const HearingFrom *from, const Ears *ears, SoundBed *out) {
    const Sim *sim = from->sim;
    const float height_m = ears->at.z - terrain_height(&sim->terrain, ears->at.x, ears->at.y);
    const float share = wind_height_factor(height_m, WIND_ROUGHNESS_SHORT_GRASS_M);
    const Vec3 goes = from->ears_at ? (Vec3){ 0 } : sim_hero_motion(sim).vel;
    const Vec2 past = vec2_sub(vec2_scale(wind_at_ref(&sim->wind, ears->at.x, ears->at.y), share),
                               vec2_scale((Vec2){ goes.x, goes.y }, OWN_WIND_NOTICED));
    const float speed_mps = fmaxf(vec2_len(past), WIND_CALM_MPS);
    const float true_pa =
        WIND_NOTICED * WIND_TABLE_PA * powf(speed_mps / WIND_TABLE_MPS, WIND_POWER);
    const float range = true_pa > WIND_FULL_PA ? WIND_FULL_POWER : WIND_LIGHT_POWER;
    const float rush_pa = WIND_FULL_PA * powf(true_pa / WIND_FULL_PA, range);
    const float pa = sqrtf(rush_pa * rush_pa + STILL_AIR_PA * STILL_AIR_PA);
    const float stillness = STILL_AIR_PA * STILL_AIR_PA / (pa * pa);
    const float high_hz =
        lerpf(WIND_CORNER_HZ * speed_mps / WIND_TABLE_MPS, STILL_AIR_HZ, stillness);
    const float to_right = vec2_dot(past, ears->right) / speed_mps;
    out->pa =
        (SoundSides){ pa * (1 - WIND_LEE_PART * to_right), pa * (1 + WIND_LEE_PART * to_right) };
    out->noise = (SoundNoise){ WIND_LOWEST_HZ, high_hz, SOUND_HZ };
    out->unrest = range * WIND_POWER * WIND_EDDY_SPREAD;
    out->unrest_hz = speed_mps / WIND_EDDY_M;
}

static void hear_grass(const HearingFrom *from, const Ears *ears, SoundBed *out) {
    const Sim *sim = from->sim;
    Rustle sum = { 0 };
    if (sim->grass.is_sown) {
        add_ring(&sim->grass, ears, (RustleRing){ NEAR_CELLS, 1, 0 }, &sum);
        add_ring(&sim->grass, ears, (RustleRing){ FAR_CELLS, FAR_STRIDE, NEAR_CELLS }, &sum);
    }
    const float power = sum.left + sum.right;
    if (power <= 0) {
        *out = (SoundBed){ .noise = { RUSTLE_LOW_HZ, RUSTLE_SHORT_HZ, RUSTLE_KNOCKS_PER_S } };
        return;
    }
    const float dry = dryness(&sim->clock);
    const float wet = 1 / (1 + sim->atmosphere.rain_rate_mm_h / RUSTLE_WET_MM_H);
    const float pa = RUSTLE_PA * sqrtf(lerpf(1, RUSTLE_DRY_LOUDER, dry) * wet);
    const float high_hz = lerpf(RUSTLE_SHORT_HZ, RUSTLE_LONG_HZ, fminf(sum.metres / power, 1));
    const float knocks = RUSTLE_KNOCKS_PER_S * sum.knocks;
    out->pa = (SoundSides){ pa * sqrtf(sum.left), pa * sqrtf(sum.right) };
    out->noise = (SoundNoise){ RUSTLE_LOW_HZ, high_hz * lerpf(1, RUSTLE_DRY_HIGHER, dry),
                               clampf(knocks, RUSTLE_MIN_KNOCKS_PER_S, SOUND_HZ) };
}

/* PERF: a plain loop over tufts that lie far apart in memory; see the bench line "hearing" */
static void add_ring(const Grass *grass, const Ears *ears, RustleRing ring, Rustle *sum) {
    const GroundCell middle = ground_cell_of((Vec2){ ears->at.x, ears->at.y });
    /* on a lattice that stands still, or the sum would tremble as she walks */
    const int32_t ix0 = (middle.ix - ring.cells) & ~(ring.stride - 1);
    const int32_t iy0 = (middle.iy - ring.cells) & ~(ring.stride - 1);
    const GroundRect all = ground_rect_intersect(
        ground_bounds(grass->grid),
        ground_rect_intersect(grass->sway_rect, (GroundRect){ ix0, iy0, middle.ix + ring.cells,
                                                              middle.iy + ring.cells }));
    const float tuft_m2 = GROUND_CELL_M * GROUND_CELL_M * (float)(ring.stride * ring.stride);
    const float high_m = STATURE_M; /* her ears over the grass */
    for (int32_t iy = iy0; iy < all.iy1; iy += ring.stride) {
        for (int32_t ix = ix0; ix < all.ix1; ix += ring.stride) {
            const int32_t from_x = ix - middle.ix, from_y = iy - middle.iy;
            const bool is_inside = from_x >= -ring.hole_cells && from_x < ring.hole_cells &&
                                   from_y >= -ring.hole_cells && from_y < ring.hole_cells;
            if (is_inside || ix < all.ix0 || iy < all.iy0) {
                continue;
            }
            const int32_t tuft = ground_index(grass->grid, ix, iy);
            const int32_t sway = grass_sway_index(grass, (GroundCell){ ix, iy });
            const float length_m = (float)grass->length_cm[tuft] * GRASS_M_PER_CM;
            const Vec2 rate = { grass->rate_x[sway], grass->rate_y[sway] };
            const float tip_mps = length_m * vec2_len(rate);
            const Vec2 centre = ground_cell_centre((GroundCell){ ix, iy });
            const Vec2 way = vec2_sub(centre, (Vec2){ ears->at.x, ears->at.y });
            const float far_sq = vec2_dot(way, way) + high_m * high_m;
            const float knocks =
                (float)grass->cover[tuft] * (tuft_m2 / UINT8_MAX) * tip_mps / far_sq;
            const float power = knocks * tip_mps * tip_mps;
            const float side = 0.5f * vec2_dot(way, ears->right) / sqrtf(far_sq);
            sum->left += power * (0.5f - side);
            sum->right += power * (0.5f + side);
            sum->knocks += knocks;
            sum->metres += power * length_m;
        }
    }
}

/* 0 green .. 1 dead and dry */
static float dryness(const SimClock *clock) {
    const float turn = TAU_F * (float)(clock->day_of_year - DRIEST_DAY) / CLOCK_DAYS_PER_YEAR;
    return clampf(0.5f + cosf(turn), 0, 1);
}
