#include "look_blow_flying.h"

#include "hero_shape.h"
#include "look_blow_letters.h"
#include "physics_constants.h"
#include "sim.h"

#define DUST_S 1.6f
#define DUST_FROM 0.25f /* a hand raises none */
#define DUST_MOST 130
#define DUST_SIGNS ".:',"
#define SPARK_STEPS 24.0f /* what flies off is gone after so many */
#define SPARK_LETTER 1.0f /* of the arc's */
#define SPARK_MOST 10
#define SPLINTER_MOST 6
#define SPARK_SLOWEST_MPS 1.5f
#define SPARK_FASTEST_MPS 4.5f /* taste, as is how many there are; their way is a throw */
#define CATCH_SPARKS 90        /* of a blade that is caught (add_catch) */
#define CATCH_LASTS_S 0.55f
#define CATCH_SLOWS_S 0.14f
#define CATCH_FLASH_S 0.0016f /* three pictures of a film that runs 34 times slower */
#define CATCH_RAYS 9
#define CATCH_LATE_S 0.0011f
#define CATCH_DROPS 160
#define CATCH_STRAWS 70
#define CATCH_SALT 0xca7cu

/* no vowel, no P and no S, so that no word can stand there (letter_ramp.glsl) */
static const char SPARK_SIGNS[] = "*+'.", SPLINTER_SIGNS[] = "/-\\'", CATCH_SIGNS[] = "----",
                  DROP_SIGNS[] = "o'*o";

static void add_streak(LookScene *look, Vec3 pos, Vec3 half_way, float half_thick_m, BlowLetter as);
static void add_catch_flash(LookScene *look, Vec3 at, float left);
static void add_catch_spark(LookScene *look, int32_t i, Vec3 from, Vec3 along, float held_s);
static void add_catch_straw(LookScene *look, int32_t i, Vec3 from, Vec3 along, float t);
static void add_catch_drop(LookScene *look, int32_t i, Vec3 from, float held_s);

void look_blow_add_sparks(LookScene *look, const BlowMark *mark, Vec3 from, float alpha) {
    const float age = (float)mark->age - 1 + alpha, left = 1 - age / SPARK_STEPS;
    if (age < 0 || left <= 0) {
        return;
    }
    const float t = age * SIM_DT_S, high_m = SPARK_LETTER * letter_height(look);
    const int32_t most = mark->is_wood ? SPLINTER_MOST : SPARK_MOST;
    const int32_t count = 4 + (int32_t)((float)(most - 4) * mark->strength);
    for (int32_t i = 0; i < count; i++) {
        const uint32_t own = hash2_u32(i, 0, mark->seed);
        const Vec3 any = { hash_unit(i, 1, mark->seed) - 0.5f, hash_unit(i, 2, mark->seed) - 0.5f,
                           hash_unit(i, 3, mark->seed) - 0.2f };
        const float mps = lerpf(SPARK_SLOWEST_MPS, SPARK_FASTEST_MPS, unit_from_u32(own));
        const Vec3 way = vec3_norm(vec3_add(mark->away, vec3_scale(any, 1.4f)));
        Vec3 vel = vec3_scale(way, mps), pos = vec3_add(from, vec3_scale(vel, t));
        pos.z -= 0.5f * GRAVITY_MPS2 * t * t;
        vel.z -= GRAVITY_MPS2 * t;
        const Vec3 along = vec3_norm(vel), to_eye = vec3_sub(look->camera.eye, pos);
        const Vec3 over = vec3_norm(vec3_cross(to_eye, along));
        const char *signs = mark->is_wood ? SPLINTER_SIGNS : SPARK_SIGNS;
        add_letter(look, (BlowLetter){ .pos = pos,
                                       .along = vec3_scale(along, 0.5f * LETTER_BROAD * high_m),
                                       .over = vec3_scale(over, 0.5f * high_m),
                                       .light = left,
                                       .white = mark->is_wood ? BLOW_SPLINTER : BLOW_SPARK,
                                       .glyph = sign_of(signs, own >> 8) });
    }
}

void look_blow_add_dust(LookScene *look, const BanditKnock *knock, uint32_t seed, float alpha) {
    const float t = ((float)knock->steps + alpha) * SIM_DT_S, hard = fminf(knock->hard, 1.2f);
    if (t > DUST_S || hard < DUST_FROM) {
        return;
    }
    const float gone = 1 - expf(-3.5f * t);
    const float lies_m =
        snow_depth_m(look->snow, look->terrain, (Vec2){ knock->at.x, knock->at.y });
    for (int32_t i = 0; i < (int32_t)(DUST_MOST * hard); i++) {
        const float turn = TAU_F * hash_unit(i, 1, seed), own = hash_unit(i, 2, seed);
        const float far_m = 0.10f + (0.25f + 0.75f * own) * 0.9f * hard * gone;
        const float up_m = 0.03f + (0.04f + 0.30f * hash_unit(i, 3, seed) * hard) * gone;
        const float half_m = lerpf(0.010f, 0.026f, hash_unit(i, 4, seed)) * (1 + t);
        const Vec3 pos = { knock->at.x + far_m * cosf(turn), knock->at.y + far_m * sinf(turn),
                           knock->at.z + lies_m + up_m };
        const Vec3 across = { look->camera.eye.y - pos.y, pos.x - look->camera.eye.x, 0 };
        const float left = 1 - t / DUST_S;
        add_streak(look, pos, vec3_scale(vec3_norm(across), 0.6f * half_m), half_m,
                   (BlowLetter){ .light = left * left,
                                 .white = BLOW_DUST,
                                 .glyph = sign_of(DUST_SIGNS, hash2_u32(i, 5, seed)) });
    }
}

void look_blow_add_catch(LookScene *look, const Sim *sim) {
    const HeroSit *sit = &sim->sit;
    /* first one sees her fingers close */
    const float held_s = sit->held_s - look->back_s - CATCH_LATE_S;
    if (!sit->sits || sit->held_s < 0 || held_s < 0) {
        return;
    }
    const Vec3 along = vec3_scale(sit->to_thrower, -1);
    if (held_s < CATCH_FLASH_S) {
        add_catch_flash(look, sim->shock.at, 1 - held_s / CATCH_FLASH_S);
    }
    for (int32_t i = 0; i < CATCH_SPARKS && held_s < CATCH_LASTS_S; i++) {
        add_catch_spark(look, i, sim->shock.at, along, held_s);
    }
    for (int32_t i = 0; i < CATCH_STRAWS && sim->hero_has_hat; i++) {
        add_catch_straw(look, i, sim->shock.at, along, held_s - 0.004f);
    }
    for (int32_t i = 0; i < CATCH_DROPS; i++) {
        add_catch_drop(look, i, sim->shock.at, held_s);
    }
}

static void add_streak(LookScene *look, Vec3 pos, Vec3 half_way, float half_thick_m,
                       BlowLetter as) {
    const Vec3 to_eye = vec3_sub(look->camera.eye, pos);
    as.pos = pos;
    as.along = half_way;
    as.over = vec3_scale(vec3_norm(vec3_cross(to_eye, half_way)), half_thick_m);
    add_letter(look, as);
}

static void add_catch_flash(LookScene *look, Vec3 at, float left) {
    const Vec3 right = look->camera.right, up = look->camera.up;
    for (int32_t i = 0; i < CATCH_RAYS; i++) {
        const float turn = PI_F * ((float)i + 0.5f * hash_unit(i, 1, CATCH_SALT)) / CATCH_RAYS;
        const float half_m =
            lerpf(0.03f, 0.085f, hash_unit(i, 2, CATCH_SALT)) * (0.4f + 0.6f * left);
        const Vec3 way = vec3_add(vec3_scale(right, cosf(turn)), vec3_scale(up, sinf(turn)));
        add_streak(look, at, vec3_scale(way, half_m), 0.007f,
                   (BlowLetter){ .light = left, .white = BLOW_SPARK, .glyph = '-' - ' ' });
    }
}

static void add_catch_spark(LookScene *look, int32_t i, Vec3 from, Vec3 along, float held_s) {
    const float slides = hash_unit(i, 1, CATCH_SALT); /* where of the blade, and when */
    const float t = held_s - 0.008f * slides * slides;
    const float lives_s = CATCH_LASTS_S * (0.2f + 0.8f * hash_unit(i, 2, CATCH_SALT));
    if (t < 0 || t > lives_s) {
        return;
    }
    const float any = hash_unit(i, 3, CATCH_SALT), mps = lerpf(2.0f, 11.0f, any * any);
    const float turn = TAU_F * hash_unit(i, 4, CATCH_SALT);
    const float wide = 0.75f * hash_unit(i, 5, CATCH_SALT);
    const Vec3 up = { 0, 0, 1 }, side = vec3_cross(up, along);
    /* on past her for most of them, back along the steel for some */
    const float goes = i % 5 == 0 ? -0.8f : 1;
    const Vec3 off = vec3_add(vec3_scale(side, cosf(turn)), vec3_scale(up, sinf(turn) + 0.35f));
    const Vec3 way = vec3_norm(vec3_add(vec3_scale(along, goes), vec3_scale(off, wide)));
    /* so light a crumb is slowed by the air */
    const float slowed = expf(-t / CATCH_SLOWS_S), way_m = mps * CATCH_SLOWS_S * (1 - slowed);
    Vec3 pos = vec3_add(from, vec3_scale(way, way_m)), vel = vec3_scale(way, mps * slowed);
    pos.z -= 0.45f * GRAVITY_MPS2 * t * t;
    vel.z -= 0.9f * GRAVITY_MPS2 * t;
    const float speed_mps = vec3_len(vel), left = 1 - t / lives_s;
    /* what an eye sees of it: the way it goes in a sixtieth of a second */
    const float half_m = clampf(0.5f * speed_mps / 60, 0.006f, 0.075f);
    add_streak(look, pos, vec3_scale(vel, half_m / fmaxf(speed_mps, 1e-3f)),
               lerpf(0.004f, 0.010f, hash_unit(i, 6, CATCH_SALT)) * (0.4f + 0.6f * left),
               (BlowLetter){ .light = left,
                             .white = BLOW_SPARK,
                             .glyph = sign_of(CATCH_SIGNS, (uint32_t)i) });
}

/* bits of straw and dust off the brim of her hat, that is a hand's breadth on */
static void add_catch_straw(LookScene *look, int32_t i, Vec3 from, Vec3 along, float t) {
    const float lives_s = lerpf(0.25f, 1.3f, hash_unit(i, 21, CATCH_SALT));
    if (t < 0 || t > lives_s) {
        return;
    }
    const Vec3 up = { 0, 0, 1 }, side = vec3_cross(up, along);
    const float aside = hash_unit(i, 22, CATCH_SALT) - 0.5f,
                mps = lerpf(0.8f, 3.4f, hash_unit(i, 23, CATCH_SALT));
    const Vec3 begins = vec3_add(vec3_add(from, vec3_scale(along, 0.09f + 0.10f * aside * aside)),
                                 vec3_scale(side, 0.26f * aside));
    const Vec3 way =
        vec3_norm(vec3_add(vec3_add(vec3_scale(along, 0.5f - hash_unit(i, 24, CATCH_SALT)),
                                    vec3_scale(side, 1.6f * aside)),
                           vec3_scale(up, 0.15f + 0.9f * hash_unit(i, 25, CATCH_SALT))));
    /* light: the air stops it, then it sinks */
    const float slow_s = 0.10f, way_m = mps * slow_s * (1 - expf(-t / slow_s));
    Vec3 pos = vec3_add(begins, vec3_scale(way, way_m));
    pos.z -= 0.45f * (t - 0.09f * (1 - expf(-t / 0.09f)));
    const float turn =
        9 * t * (hash_unit(i, 26, CATCH_SALT) - 0.5f) + 6 * hash_unit(i, 27, CATCH_SALT);
    const Vec3 lies = vec3_add(vec3_scale(look->camera.right, cosf(turn)),
                               vec3_scale(look->camera.up, sinf(turn)));
    const float half_m = lerpf(0.0015f, 0.0080f, powf(hash_unit(i, 28, CATCH_SALT), 2));
    add_streak(look, pos, vec3_scale(lies, half_m), 0.0028f,
               (BlowLetter){ .light = 0.8f * (1 - t / lives_s) * shape_smooth(0, 0.03f, t),
                             .white = BLOW_SPLINTER,
                             .glyph = sign_of(SPLINTER_SIGNS, (uint32_t)i) });
}

/* out of the water that is near her, as the ring comes by */
static void add_catch_drop(LookScene *look, int32_t i, Vec3 from, float held_s) {
    const float turn = TAU_F * hash_unit(i, 11, CATCH_SALT);
    const float far_m = lerpf(0.9f, 3.6f, hash_unit(i, 12, CATCH_SALT));
    const float t = held_s - far_m / SHOCK_MPS,
                up_mps = lerpf(1.2f, 3.2f, hash_unit(i, 13, CATCH_SALT)) / (0.7f + 0.3f * far_m);
    const Vec2 out = { cosf(turn), sinf(turn) };
    const Vec2 at = { from.x + far_m * out.x, from.y + far_m * out.y };
    float level_m;
    if (t < 0 || t > 2 * up_mps / GRAVITY_MPS2 ||
        !look_land_level_near(&look->land, (Vec3){ at.x, at.y, look->her.z }, &level_m) ||
        level_m < terrain_height(look->terrain, at.x, at.y) + 0.03f) {
        return;
    }
    const float out_mps = 0.3f + 0.7f * hash_unit(i, 14, CATCH_SALT);
    const Vec3 vel = { out_mps * out.x, out_mps * out.y, up_mps - GRAVITY_MPS2 * t };
    const Vec3 pos = { at.x + out_mps * t * out.x, at.y + out_mps * t * out.y,
                       level_m + up_mps * t - 0.5f * GRAVITY_MPS2 * t * t };
    const float size_m = lerpf(0.008f, 0.020f, hash_unit(i, 15, CATCH_SALT));
    add_streak(
        look, pos, vec3_scale(vec3_norm(vel), size_m * 1.3f), size_m * 0.8f,
        (BlowLetter){ .light = 0.35f, .white = 0.4f, .glyph = sign_of(DROP_SIGNS, (uint32_t)i) });
}
