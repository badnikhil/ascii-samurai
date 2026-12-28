#include "look_storm.h"

#include "look_blow_letters.h"
#include "physics_constants.h"
#include "sim.h"

/* ---- how it shines: a stroke, and one or two more through the same channel ---- */
#define STROKES 3
#define STROKES_LAST_S 0.55f /* after that nothing shines any more */
#define SHINES_S 0.045f      /* a stroke is as bright as it gets, */
#define GOES_OUT_S 0.030f    /* and then falls to 1/e in so long */
static const struct {
    float at_s, light;
} STROKE[STROKES] = { { 0, 1 }, { 0.115f, 0.55f }, { 0.215f, 0.80f } };
/* with the setting `lightning` soft: one swell and no flicker */
#define SOFT_LIGHT 0.40f
#define SOFT_RISES_S 0.12f
#define SOFT_FADES_S 0.22f
#define BLIND 2.4f        /* powers of 2, after one nearby */
#define SEES_AGAIN_S 0.8f
#define FAR_LIGHT 0.55f   /* what is left of the light of one far off; taste: less than is true */
#define FAR_M 300.0f
#define IN_CLOUD_LIGHT 0.35f

/* the light: blue-white, a bright day's for a moment; and hardly any where it does not come to */
static const Rgbf BOLT_DIRECT = { 1.9f, 2.3f, 3.1f }, BOLT_SKY = { 0.05f, 0.07f, 0.12f };
static const Rgbf BOLT_LIT = { 1.30f, 1.60f, 2.20f }, BOLT_SHADE = { 0.022f, 0.032f, 0.060f };
#define COLOURS_SEEN 0.08f /* LookLight.day in it: the eye has no time for more */

#define COLOURS_LEFT 0.45f /* LookLight.colourful */

/* ---- the bolt ---- */
#define WAVES 10       /* each half as long as the one before */
#define FIRST_KNOTS 3.0f
#define BENDS 0.16f    /* the widest, of its length */
#define FINER 0.56f
#define BRANCHES 11
#define BRANCH_SHARE 0.42f /* the longest, of the way that is left to the ground */
#define TWIGS 3            /* of each branch */
#define NEAR_BRANCHES 18     /* and as many more in its last NEAR_M: the nearer the shorter */
#define NEAR_M 60.0f
#define NEAREST_BRANCH_M 0.4f
#define NEAR_BRANCH_LONG 0.9f /* the longest of these, of the height at which it leaves */
#define AIMED_LARGE 0.5f /* its letters: seen from so near it would be a tube */
#define JAGS_LEAST 0.30f /* times BENDS: the smallest bends of a bolt, however straight it is */
#define LETTERS_APART 0.5f  /* of their height: they touch */
#define STRANDS_APART 0.40f
#define GLOW_LETTERS 3
#define GLOW_WIDE 2.6f      /* so far out, in heights of a letter */
#define LETTER_PX 17.0f     /* of a picture 1080 high */
#define LETTER_LEAST_M 0.05f
#define UNSEEN_STRIDE_M 1.0f /* PERF: beside the picture, where most of a bolt is, no letters; */
#define UNSEEN_STRIDE 0.03f  /* near the eye, of its distance: or one leaps into the picture */
#define UNSEEN_STRIDE_LEAST_M 0.08f
#define GLOWS_AFTER_S 0.24f
#define AFTERGLOW 0.50f
/* after the last stroke the channel breaks: each piece of it goes out in its own time */
#define BREAKS_FROM_S 0.24f
#define BREAKS_FOR_S 0.20f
#define PIECE_GOES_OUT_S 0.05f
#define PIECE_M 0.25f
#define CLINGS_S 0.20f /* so much later the end at a blade goes out, */
#define CLINGS_M 1.5f  /* and a third of that so far over it */

typedef struct {
    Vec3 from, to;
    uint32_t seed;
    float bends; /* times BENDS */
} Channel;

/* PERF: of each wave the two knots that were asked for last: along a channel the next letter lies
 * mostly between the same two. Without it a bolt took 6 ms. Begin with NO_KNOTS. */
typedef struct {
    int32_t knot[WAVES]; /* 1 + the first of the two; 0: none yet */
    Vec2 aside[WAVES][2];
} KnownKnots;
#define NO_KNOTS { { 0 }, { { { 0, 0 } } } }

typedef struct { /* where a branch leaves its stem */
    float share;   /* of the way down it */
    float longest; /* the branch, against what is left of that way */
} Fork;

typedef struct { /* how a channel is drawn */
    float light;
    float age_s; /* since the first stroke */
    float large;    /* its letters, against LETTER_PX */
    const char *signs;
    bool clings; /* to a blade: it goes out from the sky down, and at the blade last */
    float glows; /* 0..1: how many of the signs in the air beside it */
    int32_t strands; /* more letters side by side, on each side of the middle one */
} ChannelLook;

/* ---- the tree, and the drops ---- */
#define SPARKS 1400
#define SPARK_MPS 13.0f
/* where it was aimed at: a few to each side, or they would fall as one ball */
#define BLADE_BURSTS 3
#define BLADE_SPARKS 14
#define BLADE_SPARK_MPS 6.0f
#define BLADE_SPARKS_RISE 0.35f
#define BARK 500
#define BARK_FROM 0.4f /* of its height, below its top */
#define SCAR_GLOWS_S 14.0f
#define SCAR_SEEN_M 80.0f
#define SCAR_LETTER_M 0.16f
#define SHAKEN_M 24.0f
#define SHAKEN_DROPS 90 /* of a tree */
#define SHAKEN_S 1.5f
#define SALT 0x5702u

static float strokes_light(float age_s, bool is_soft);
static Vec3 comes_from(const Strike *strike, Vec3 at);
static void add_bolt(LookScene *look, const Strike *strike, float light);
static void throw_sparks(LookScene *look, const Strike *strike);
static void add_channel(LookScene *look, const Channel *channel, ChannelLook how);
static float clinging_left(float up_m, float age_s);
static float piece_left(int32_t piece, uint32_t seed, float age_s);
static void add_glow_letters(LookScene *look, Vec3 at, Vec3 aside, float high_m, uint32_t own,
                             ChannelLook how);
static Channel branch_of(const Channel *stem, int32_t nth, Fork fork, float ground_m);
static float forks_at(const Channel *stem, int32_t nth);
static float forks_near_foot(const Channel *stem, int32_t nth);
static Vec3 channel_at(const Channel *channel, float share, KnownKnots *known);
static Vec2 knot_aside(int32_t knot, uint32_t seed);
static float letter_m_at(const LookScene *look, Vec3 at);
static bool is_seen(const LookScene *look, Vec3 at);
static void add_scar(LookScene *look, const Sim *sim);
static void shake_trees(LookScene *look, const Sim *sim);

void look_storm_light(LookScene *look, const Sim *sim, Vec3 about) {
    const Strike *strike = storm_last(&sim->storm);
    look->storm = (LookStorm){ 0 };
    if (!strike || (look->tricks_off & LOOK_STORM)) {
        return;
    }
    const float age_s = fmaxf(strike->age_s - look->back_s, 0);
    const float shines = strokes_light(age_s, look->has_soft_lightning);
    const float far_m = vec3_len(vec3_sub(strike->foot, about));
    const float near = lerpf(FAR_LIGHT, 1, expf(-far_m / FAR_M));
    const float light = strike->is_in_cloud ? 0 : shines * near;
    look->storm = (LookStorm){
        .light = light,
        .cloud = vec3_sub(strike->cloud, look->origin),
        .in_cloud = strike->is_in_cloud ? IN_CLOUD_LIGHT * shines : shines,
        .hangs_s = light > 0 ? age_s : 0,
        .blind = strike->is_in_cloud || look->has_soft_lightning
                     ? 0
                     : BLIND * near * (1 - light) * expf(-age_s / SEES_AGAIN_S),
    };
    if (light <= 0) {
        return;
    }
    LookLight *of = &look->light;
    of->to_light = comes_from(strike, about);
    of->shaded = fmaxf(of->shaded * (1 - light), fminf(4 * light, 1));
    of->direct = rgbf_mixed(of->direct, BOLT_DIRECT, light);
    of->sky = rgbf_mixed(of->sky, BOLT_SKY, light);
    of->lit = rgbf_mixed(of->lit, BOLT_LIT, light);
    of->shade = rgbf_mixed(of->shade, BOLT_SHADE, light);
    of->day = lerpf(of->day, COLOURS_SEEN, light);
    of->colourful = lerpf(of->colourful, COLOURS_LEFT, light);
    of->of_noon = fmaxf(of->of_noon, light);
}

static float strokes_light(float age_s, bool is_soft) {
    if (age_s > STROKES_LAST_S) {
        return 0;
    }
    if (is_soft) {
        return SOFT_LIGHT * smoothf(0, SOFT_RISES_S, age_s) *
               (1 - smoothf(SOFT_RISES_S, SOFT_RISES_S + 2 * SOFT_FADES_S, age_s));
    }
    float light = 0;
    for (int32_t i = 0; i < STROKES; i++) {
        const float since_s = age_s - STROKE[i].at_s;
        if (since_s >= 0) {
            light = fmaxf(light, STROKE[i].light *
                                     expf(-fmaxf(since_s - SHINES_S, 0) / GOES_OUT_S));
        }
    }
    return light;
}

/* A bolt is an upright line of light, and most of what falls on a place comes from its lower part:
 * from half the height, as an angle, at which it comes out of the cloud. */
static Vec3 comes_from(const Strike *strike, Vec3 at) {
    const Vec3 way = vec3_sub(strike->foot, at);
    const float flat_m = fmaxf(hypotf(way.x, way.y), 1);
    const float up_rad = 0.5f * atan2f(strike->cloud.z - at.z, flat_m), level = cosf(up_rad);
    return vec3_norm((Vec3){ level * way.x / flat_m, level * way.y / flat_m, sinf(up_rad) });
}

void look_storm_add(LookScene *look, const Sim *sim) {
    if (look->tricks_off & LOOK_STORM) {
        return;
    }
    const Strike *last = storm_last(&sim->storm);
    if (last && !last->is_in_cloud) {
        Strike there = *last;
        const Strike *strike = &there;
        if (last->is_aimed && sim->sword.move == MOVE_RAISED) {
            there.foot = sim->sword.sweep.tip; /* it clings to the blade, which goes on moving */
        }
        const float age_s = fmaxf(strike->age_s - look->back_s, 0);
        const float shines = strokes_light(age_s, look->has_soft_lightning);
        const float light = fmaxf(shines, AFTERGLOW * expf(-age_s / GLOWS_AFTER_S));
        if (light > 0.02f) {
            add_bolt(look, strike, light);
        }
        if (strike->age_s < (float)look->fires.new_steps * SIM_DT_S) {
            throw_sparks(look, strike);
        }
    }
    add_scar(look, sim);
    shake_trees(look, sim);
}

/* where it strikes, once: what glows, and of a tree its bark */
static void throw_sparks(LookScene *look, const Strike *strike) {
    LookBurst burst = { .at = vec3_sub(strike->foot, look->origin),
                        .mps = { 0, 0, SPARK_MPS },
                        .count = SPARKS };
    if (strike->is_aimed) {
        burst.count = BLADE_SPARKS;
        for (int32_t i = 0; i < BLADE_BURSTS; i++) {
            const float turn = TAU_F * (float)i / BLADE_BURSTS;
            const Vec3 way = { cosf(turn), sinf(turn), BLADE_SPARKS_RISE };
            burst.mps = vec3_scale(way, BLADE_SPARK_MPS);
            look_fires_burst(&look->fires, burst);
        }
        return;
    }
    look_fires_burst(&look->fires, burst);
    if (strike->tree != STRIKE_NO_TREE) {
        burst.at.z -= BARK_FROM * look->trees.shapes.made_from[strike->tree].height_m;
        burst.count = BARK;
        burst.is_wood = true;
        look_fires_burst(&look->fires, burst);
    }
}

/* Only the first stroke runs into the branches; the others find the way that is open already. */
static void add_bolt(LookScene *look, const Strike *strike, float light) {
    const Channel stem = { strike->cloud, strike->foot, strike->shape, strike->bends };
    const float finer = lerpf(0.4f, 1, look->quality.of[QUALITY_SMALL]);
    const float large = strike->is_aimed ? AIMED_LARGE : 1;
    const float age_s = strike->age_s, in_branches = age_s < STROKE[1].at_s ? 1 : 0.35f;
    for (int32_t i = 0; i < BRANCHES + NEAR_BRANCHES; i++) {
        const float share = i < BRANCHES ? forks_at(&stem, i) : forks_near_foot(&stem, i);
        const Fork fork = { share, i < BRANCHES ? BRANCH_SHARE : NEAR_BRANCH_LONG };
        const Channel branch = branch_of(&stem, i, fork, strike->foot.z);
        const float fades = light * in_branches;
        add_channel(look, &branch,
                    (ChannelLook){ .light = 0.75f * fades,
                                   .age_s = age_s,
                                   .large = fminf(large, 0.9f),
                                   .signs = "|I!l",
                                   .glows = 0.3f * finer });
        for (int32_t k = 0; k < TWIGS; k++) {
            const Fork on_branch = { forks_at(&branch, k), BRANCH_SHARE };
            const Channel twig = branch_of(&branch, k, on_branch, strike->foot.z);
            add_channel(look, &twig, (ChannelLook){ 0.45f * fades, age_s, 0.7f, "|!:|", 0, 0, 0 });
        }
    }
    add_channel(look, &stem,
                (ChannelLook){ .light = light,
                               .age_s = age_s,
                               .large = large,
                               .signs = "#XNH",
                               .clings = strike->is_aimed,
                               .glows = finer,
                               .strands = 1 });
}

static float forks_at(const Channel *stem, int32_t nth) {
    return 0.08f + 0.80f * hash_unit(nth, 2, stem->seed);
}

/* as many between half a metre and one as between 30 m and 60 */
static float forks_near_foot(const Channel *stem, int32_t nth) {
    const float up_m = NEAREST_BRANCH_M *
                       powf(NEAR_M / NEAREST_BRANCH_M, hash_unit(nth, 2, stem->seed));
    return 1 - fminf(up_m / vec3_len(vec3_sub(stem->to, stem->from)), 1);
}

/* it leaves the stem downward and to one side */
static Channel branch_of(const Channel *stem, int32_t nth, Fork fork, float ground_m) {
    const uint32_t seed = hash2_u32(nth, 1, stem->seed);
    KnownKnots known = NO_KNOTS;
    const Vec3 from = channel_at(stem, fork.share, &known);
    const float turn = TAU_F * hash_unit(nth, 3, stem->seed);
    const float long_m = fork.longest * vec3_len(vec3_sub(stem->to, from)) *
                         (0.25f + 0.75f * hash_unit(nth, 4, stem->seed));
    const float aside_m = long_m * (0.45f + 0.5f * hash_unit(nth, 5, stem->seed));
    const float low_m = fmaxf(from.z - long_m, ground_m + 0.1f * (from.z - ground_m));
    return (Channel){ from, { from.x + aside_m * cosf(turn), from.y + aside_m * sinf(turn), low_m },
                      seed, stem->bends };
}

/* a broken line: into each wave of it the next lays one of half the length */
static Vec3 channel_at(const Channel *channel, float share, KnownKnots *known) {
    const float long_m = vec3_len(vec3_sub(channel->to, channel->from));
    Vec2 off = { 0, 0 };
    float knots = FIRST_KNOTS, widest_m = BENDS * long_m;
    for (int32_t wave = 0; wave < WAVES; wave++) {
        const int32_t knot = (int32_t)(share * knots);
        const float part = share * knots - (float)knot;
        if (known->knot[wave] != knot + 1) {
            const uint32_t seed = hash2_u32(wave, 7, channel->seed);
            known->knot[wave] = knot + 1;
            known->aside[wave][0] = knot_aside(knot, seed);
            known->aside[wave][1] = knot_aside(knot + 1, seed);
        }
        const Vec2 *aside = known->aside[wave];
        const float bends = lerpf(channel->bends, fmaxf(channel->bends, JAGS_LEAST),
                                  (float)wave / (WAVES - 1));
        const float near_end = fminf(fminf(share, 1 - share) * knots, 1); /* 0 at its ends */
        const float wide_m = bends * widest_m * near_end;
        off.x += wide_m * (lerpf(aside[0].x, aside[1].x, part) - 0.5f);
        off.y += wide_m * (lerpf(aside[0].y, aside[1].y, part) - 0.5f);
        knots *= 2;
        widest_m *= FINER;
    }
    const Vec3 at = vec3_lerp(channel->from, channel->to, share);
    return (Vec3){ at.x + off.x, at.y + off.y, at.z };
}

static Vec2 knot_aside(int32_t knot, uint32_t seed) {
    return (Vec2){ hash_unit(knot, 0, seed), hash_unit(knot, 1, seed) };
}

/* letters one after the other, each turned the way the channel goes there */
static void add_channel(LookScene *look, const Channel *channel, ChannelLook whole) {
    const float long_m = vec3_len(vec3_sub(channel->to, channel->from));
    Vec3 at = channel->from;
    float share = 0;
    KnownKnots known = NO_KNOTS;
    for (int32_t nth = 0; share < 1 && whole.light > 0.02f; nth++) {
        if (!is_seen(look, at)) {
            const float stride_m = UNSEEN_STRIDE * vec3_len(vec3_sub(at, look->camera.eye));
            share += clampf(stride_m, UNSEEN_STRIDE_LEAST_M, UNSEEN_STRIDE_M) / long_m;
            share = fminf(share, 1);
            at = channel_at(channel, share, &known);
            continue;
        }
        ChannelLook how = whole;
        const int32_t piece = (int32_t)(share * long_m / PIECE_M);
        how.light *= how.clings ? clinging_left((1 - share) * long_m, how.age_s)
                                : piece_left(piece, channel->seed, how.age_s);
        const float high_m = how.large * letter_m_at(look, at);
        Vec3 next = at;
        while (share < 1 && vec3_len(vec3_sub(next, at)) < LETTERS_APART * high_m) {
            share = fminf(share + 0.2f * high_m / long_m, 1);
            next = channel_at(channel, share, &known);
        }
        const Vec3 way = vec3_norm(vec3_sub(next, at)), middle = vec3_lerp(at, next, 0.5f);
        at = next;
        if (!is_seen(look, middle) || how.light < 0.02f) {
            continue;
        }
        const uint32_t own = hash2_u32(nth, 3, channel->seed);
        const Vec3 aside = vec3_norm(vec3_cross(way, look->camera.fwd));
        for (int32_t i = -how.strands; i <= how.strands; i++) { /* the middle one brightest */
            const float off_m = (float)i * STRANDS_APART * high_m;
            add_letter(look,
                       (BlowLetter){ .pos = vec3_add(middle, vec3_scale(aside, off_m)),
                                     .along = vec3_scale(aside, 0.5f * LETTER_BROAD * high_m),
                                     .over = vec3_scale(way, 0.5f * high_m),
                                     .light = how.light * (i == 0 ? 1 : 0.6f),
                                     .white = BLOW_BOLT,
                                     .glyph = sign_of(how.signs, own + (uint32_t)(i + 1)) });
        }
        add_glow_letters(look, middle, aside, high_m, own, how);
    }
}

/* 1, and 0 once this piece of the broken channel is out */
static float piece_left(int32_t piece, uint32_t seed, float age_s) {
    const float from_s = BREAKS_FROM_S + BREAKS_FOR_S * hash_unit(piece, 11, seed);
    return 1 - smoothf(from_s, from_s + PIECE_GOES_OUT_S, age_s);
}

static float clinging_left(float up_m, float age_s) { /* up_m: over the blade */
    const float from_s = BREAKS_FROM_S + CLINGS_S * expf(-up_m / CLINGS_M);
    return 1 - smoothf(from_s, from_s + PIECE_GOES_OUT_S, age_s);
}

/* the air beside a letter of the bolt: most signs close to it, those farther out thinner */
static void add_glow_letters(LookScene *look, Vec3 at, Vec3 aside, float high_m, uint32_t own,
                             ChannelLook how) {
    static const char SIGNS[] = "*+:.";
    for (int32_t i = 0; i < GLOW_LETTERS; i++) {
        const float out = 2 * hash_unit(i, 1, own) - 1, far = fabsf(out); /* -1 .. 1 */
        if (hash_unit(i, 2, own) > how.glows) {
            continue;
        }
        const float off_m = high_m * (copysignf(0.4f, out) + GLOW_WIDE * out * far);
        add_letter(look, (BlowLetter){ .pos = vec3_add(at, vec3_scale(aside, off_m)),
                                       .along = vec3_scale(look->camera.right,
                                                           0.35f * LETTER_BROAD * high_m),
                                       .over = vec3_scale(look->camera.up, 0.35f * high_m),
                                       .light = how.light * (1 - 0.8f * far),
                                       .white = BLOW_BOLT_GLOW,
                                       .glyph = sign_of(SIGNS, (uint32_t)(4 * far)) });
    }
}

/* as large in the picture wherever it is, but near by as large as a thing */
static float letter_m_at(const LookScene *look, Vec3 at) {
    const float deep_m = vec3_dot(vec3_sub(at, look->camera.eye), look->camera.fwd);
    return fmaxf(LETTER_PX / 1080 * 2 * look->camera.half_view * deep_m, LETTER_LEAST_M);
}

static bool is_seen(const LookScene *look, Vec3 at) {
    const Vec4 there = mat4_point(&look->to_screen, vec3_sub(at, look->origin));
    return there.w > 0 && fmaxf(fabsf(there.x), fabsf(there.y)) < 1.1f * there.w;
}

/* ---- the tree it struck ---- */

/* The bark is blown off in a strip down the trunk: it glows for a while, then the pale wood shows. */
static void add_scar(LookScene *look, const Sim *sim) {
    const int32_t i = sim->storm.scorched_tree;
    const TreeShapes *shapes = &look->trees.shapes;
    if (i == STRIKE_NO_TREE || i >= shapes->made_count) {
        return;
    }
    const Vec3 foot = sim->trees.items[i].foot;
    if (vec3_len(vec3_sub(foot, look->camera.eye)) > SCAR_SEEN_M) {
        return;
    }
    const float glows = expf(-sim->storm.scorched_s / SCAR_GLOWS_S);
    for (int32_t k = shapes->first_wood[i]; k < shapes->first_wood[i + 1]; k++) {
        const TreeWood *wood = &shapes->wood[k];
        if (wood->from_swing > 0 || wood->to_swing > 0) { /* a bough */
            continue;
        }
        const float long_m = vec3_len(vec3_sub(wood->to, wood->from));
        const int32_t letters = 1 + (int32_t)(long_m / (0.8f * SCAR_LETTER_M));
        for (int32_t n = 0; n < letters; n++) {
            const float share = ((float)n + 0.5f) / (float)letters;
            Vec3 at = vec3_add(foot, vec3_lerp(wood->from, wood->to, share));
            const Vec3 to_eye = vec3_norm(vec3_sub(look->camera.eye, at));
            const float turns = 0.7f * sinf(1.3f * at.z); /* it winds round the trunk */
            const Vec3 out = vec3_add(to_eye, vec3_scale(look->camera.right, turns));
            at = vec3_add(at, vec3_scale(vec3_norm(out),
                                         1.1f * lerpf(wood->from_m, wood->to_m, share)));
            const float beat = 0.7f + 0.3f * sinf(5 * look->time_s + 7 * at.z);
            add_letter(look, (BlowLetter){ .pos = at,
                                           .along = vec3_scale(look->camera.right,
                                                               0.5f * LETTER_BROAD * SCAR_LETTER_M),
                                           .over = { 0, 0, 0.5f * SCAR_LETTER_M },
                                           .light = glows * beat,
                                           .white = BLOW_SCAR,
                                           .glyph = sign_of("/|%!", hash2_u32(n, k, SALT)) });
        }
    }
}

/* ---- thunder in the trees ---- */

/* The push of the thunder lets go what hangs on needles and leaves: all of it falls at once. */
static void shake_trees(LookScene *look, const Sim *sim) {
    const Shock *thunder = &sim->storm.thunder;
    const float age_s = thunder->age_s - look->back_s;
    if (!thunder->is_on || age_s <= 0 || age_s > SHAKEN_S) {
        return;
    }
    const Trees *trees = &sim->trees;
    const Vec2 about = { look->about.x, look->about.y };
    const TreeSquares near = trees_squares(trees, about, SHAKEN_M);
    const int32_t drops = (int32_t)(SHAKEN_DROPS * thunder->hard);
    const float high_m = letter_height(look);
    for (int32_t y = near.y0; y <= near.y1; y++) {
        const int32_t *first = &trees->first_in_square[y * trees->squares_x];
        for (int32_t i = first[near.x0]; near.x0 <= near.x1 && i < first[near.x1 + 1]; i++) {
            const Tree *tree = &trees->items[i];
            for (int32_t k = 0; k < drops && !tree->is_felled; k++) {
                const float turn = TAU_F * hash_unit(k, 1, tree->seed);
                const float out_m = tree->crown_m * sqrtf(hash_unit(k, 2, tree->seed));
                const float up_m = lerpf(tree->crown_base_m, 0.8f * tree->height_m,
                                         hash_unit(k, 3, tree->seed));
                const float falls_s = fmaxf(age_s - 0.35f * hash_unit(k, 4, tree->seed), 0);
                const float left_m = up_m - 0.5f * GRAVITY_MPS2 * falls_s * falls_s;
                if (falls_s <= 0 || left_m < 0) {
                    continue;
                }
                const Vec3 off = { out_m * cosf(turn), out_m * sinf(turn), left_m };
                add_letter(look, (BlowLetter){ .pos = vec3_add(tree->foot, off),
                                               .along = vec3_scale(look->camera.right,
                                                                   0.35f * LETTER_BROAD * high_m),
                                               .over = vec3_scale(look->camera.up, 0.35f * high_m),
                                               .light = 1,
                                               .white = BLOW_DROP,
                                               .glyph = sign_of("'|:'", hash2_u32(k, i, SALT)) });
            }
        }
    }
}
