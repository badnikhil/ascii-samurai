#include "look_fireworks.h"

#include "fire_stand.h"
#include "look_scene.h"
#include "sim.h"

/* TASTE: a burst this far off lights as strongly as a full moon many times over; the rest goes with
 * the square of the distance */
#define LIGHTS_AT_M 150.0f
#define MUZZLE_S 0.40f /* the fire out of a tube is a lamp for so long, */
#define MUZZLE_LAMP 7.0f
#define MUZZLE_LAMP_UP_M 0.35f
#define FUSE_LAMP 0.5f /* and a small one while the fuse burns */
#define PRESSED 1.5f /* the eye presses strong light together */
#define WHITER 0.16f /* what is lit is never quite as strong in colour as the star itself */
#define LEAST_LIGHT 0.004f
#define DIRECT 2.2f
#define LIT 2.10f
#define LEAST_SHARE 0.35f /* of these two, where a burst is only just the strongest light */
#define TAKES_OVER 3.0f   /* and so soon its colour drives out that of the moon */
#define SHADE 0.075f
#define MOON_LEFT 0.35f /* of the blue in what lies in shadow */
#define OF_NOON 0.55f

#define MUZZLE_SPARKS 220
#define MUZZLE_MPS 17.0f
#define FUSE_SPARKS 5
#define FUSE_MPS 2.2f
#define FUSE_AT 0.83f /* of the height of the tube */
#define SEEN_M 60.0f

typedef struct {
    Vec3 from; /* the sum of the ways to all that shine, each by its strength */
    Rgbf light;
} Shining;

static void add_light(Shining *sum, Vec3 way, Rgbf colour, float shines) {
    const float near = fminf(LIGHTS_AT_M / fmaxf(vec3_len(way), 0.1f), 1.1f);
    const float light = shines * near * near;
    sum->from = vec3_add(sum->from, vec3_scale(vec3_norm(way), light));
    sum->light = rgbf_add(sum->light, rgbf_scaled(colour, light));
}

/* One light with shadows stands for all that burn at once: it comes from between them. */
void look_fireworks_light(LookScene *look, const Sim *sim, Vec3 about) {
    const Fireworks *all = &sim->fireworks;
    look->fireworks = all;
    look->fireworks_light = 0;
    if (look->tricks_off & LOOK_FIREWORKS) {
        return;
    }
    Shining sum = { 0 };
    for (uint32_t i = 0; i < FIREWORKS_KEPT && i < all->count; i++) {
        const Firework *one = &all->all[i];
        const float age_s = one->age_s - look->back_s, burst_s = age_s - one->flies_s;
        const float shines = firework_shines(one, burst_s);
        if (shines > 0) {
            add_light(&sum, vec3_sub(firework_middle(one, burst_s), about),
                      firework_colour(one, burst_s), shines);
        }
    }
    const float most = fmaxf(fmaxf(sum.light.r, sum.light.g), sum.light.b);
    if (most < LEAST_LIGHT) {
        return;
    }
    LookLight *of = &look->light;
    const float light = (1 - expf(-PRESSED * most)) * (1 - of->day);
    const Rgbf hue = rgbf_mixed(rgbf_scaled(sum.light, 1 / most), (Rgbf){ 1, 1, 1 }, WHITER);
    of->to_light = vec3_norm(sum.from);
    of->shaded = fmaxf(of->shaded * (1 - light), fminf(4 * light, 1));
    const float takes = fminf(TAKES_OVER * light, 1), strong = lerpf(LEAST_SHARE, 1, light);
    of->direct = rgbf_mixed(of->direct, rgbf_scaled(hue, DIRECT * strong), takes);
    of->lit = rgbf_mixed(of->lit, rgbf_scaled(hue, LIT * strong), takes);
    look->fireworks_light = takes;
    of->shade = rgbf_add(rgbf_scaled(of->shade, lerpf(1, MOON_LEFT, takes)),
                         rgbf_scaled(hue, SHADE * light));
    of->sky = rgbf_scaled(of->sky, lerpf(1, MOON_LEFT, takes));
    of->of_noon = fmaxf(of->of_noon, OF_NOON * light);
}

int32_t look_fireworks_lamps(LookScene *look, const Sim *sim, int32_t lamps) {
    const Fireworks *all = &sim->fireworks;
    const Firework *last = fireworks_last(all);
    const float age_s = last ? last->age_s - look->back_s : MUZZLE_S;
    if ((look->tricks_off & LOOK_FIREWORKS) || lamps >= LOOK_LAMPS ||
        (all->fuse_s <= 0 && age_s >= MUZZLE_S)) {
        return lamps;
    }
    const Vec3 tube = all->fuse_s > 0
                          ? firework_tube(all, (int32_t)(all->count % FIREWORK_TUBES))
                          : last->from;
    const Vec3 at = vec3_sub(tube, look->set.at);
    const float strong = fmaxf(all->fuse_s > 0 ? FUSE_LAMP : 0,
                               MUZZLE_LAMP * fmaxf(1 - age_s / MUZZLE_S, 0));
    look->set.lamp[lamps] = (LookLamp){ .kind = LAMP_FIRE };
    look->set.lamps[lamps++] = (Vec4){ at.x, at.y, at.z + MUZZLE_LAMP_UP_M, strong };
    return lamps;
}

/* wooden tubes bound with rope, as they were, side by side */
static void add_tubes(LookScene *look, const Fireworks *all) {
    static const SetWeave WOOD = { "|H|I", SET_BEAM, { 0.040f, 0.080f }, 1.5f, 0.25f };
    static const SetWeave ROPE = { "=%", SET_BEAM, { 0.035f, 0.034f }, 2.4f, 0.15f };
    static const float BOUND_AT[] = { 0.12f, 0.42f, 0.66f };
    LookSet set = { .mesh = look->things };
    const Vec2 leans = vec2_scale(all->leans, 0.6f * FIREWORK_TUBE_M);
    for (int32_t i = 0; i < FIREWORK_TUBES; i++) {
        const Vec3 top = vec3_sub(firework_tube(all, i), look->origin);
        const Vec3 foot = { top.x - leans.x, top.y - leans.y, top.z - FIREWORK_TUBE_M };
        const Vec2 wide = { FIREWORK_TUBE_HALF_M, FIREWORK_TUBE_HALF_M };
        fire_stand_rod(&set, foot, top, wide, &WOOD);
        for (size_t k = 0; k < sizeof BOUND_AT / sizeof BOUND_AT[0]; k++) {
            const float at = BOUND_AT[k] / FIREWORK_TUBE_M, over = 0.055f / FIREWORK_TUBE_M;
            fire_stand_rod(&set, vec3_lerp(foot, top, at), vec3_lerp(foot, top, at + over),
                           vec2_scale(wide, 1.22f), &ROPE);
        }
    }
    look->things = set.mesh;
}

void look_fireworks_collect(LookScene *look, const Sim *sim) {
    const Fireworks *all = &sim->fireworks;
    if (!all->has_battery || vec3_len(vec3_sub(all->battery, look->camera.eye)) > SEEN_M ||
        (look->tricks_off & LOOK_FIREWORKS)) {
        return;
    }
    add_tubes(look, all);
    const float new_s = (float)look->fires.new_steps * SIM_DT_S;
    const Firework *last = fireworks_last(all);
    if (last && last->age_s < new_s) {
        look_fires_burst(&look->fires,
                         (LookBurst){ .at = vec3_sub(last->from, look->origin),
                                      .mps = vec3_scale(vec3_norm(last->mps), MUZZLE_MPS),
                                      .count = MUZZLE_SPARKS });
    }
    if (all->fuse_s > 0 && new_s > 0) {
        const int32_t tube = (int32_t)(all->count % FIREWORK_TUBES);
        Vec3 at = vec3_sub(firework_tube(all, tube), look->origin);
        at.z -= (1 - FUSE_AT) * FIREWORK_TUBE_M;
        look_fires_burst(&look->fires, (LookBurst){ .at = at, .mps = { 0, 0, FUSE_MPS },
                                                    .count = FUSE_SPARKS });
    }
}
