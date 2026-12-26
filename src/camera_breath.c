#include "camera_breath.h"

#include "sim.h"
#include "spring.h"

#define STAND_STEPS (4 * SIM_HZ) /* so long she stands before it comes nearer */
#define STILL_MPS 0.25f          /* slower is standing */
#define BREATH_PER_S 1.5f        /* nine tenths of the way in 2.6 s */
#define KICK_SHARE 0.015f
#define KICK_PEAK_STEPS 4.0f

static float wanted(CameraBreath *breath, const Sim *sim);

void camera_breath_step(CameraBreath *breath, const Sim *sim) {
    spring_step(&breath->nearer, &breath->per_s, wanted(breath, sim), BREATH_PER_S, SIM_DT_S);
}

void camera_breath_stop(CameraBreath *breath) {
    breath->nearer = breath->per_s = 0;
    breath->stood_steps = 0;
}

float camera_breath_kick(const CameraBreath *breath, int32_t blow_steps) {
    if (!breath->wish.kicks || blow_steps <= 0) {
        return 0;
    }
    const float x = (float)(blow_steps - 1) / KICK_PEAK_STEPS;
    return KICK_SHARE * x * x * expf(2 * (1 - x)); /* begins and ends at rest, 1 at the peak */
}

/* Once near it stays there after the sword is put away, until she goes. */
static float wanted(CameraBreath *breath, const Sim *sim) {
    const HeroMotion her = sim_hero_motion(sim);
    const Vec2 at_m = { her.pos.x, her.pos.y };
    const HeroPace pace = sim->hero.pace;
    const float mps = vec2_len((Vec2){ her.vel.x, her.vel.y });
    if (sim->sword.move != MOVE_SHEATHED) {
        breath->stood_steps = STAND_STEPS;
    } else if (mps > STILL_MPS) {
        breath->stood_steps = 0;
    } else if (breath->stood_steps < STAND_STEPS) {
        breath->stood_steps++;
    }
    const float near_pct = breath->stood_steps == STAND_STEPS ? (float)breath->wish.near_pct : 0;
    const float runs = clampf((mps - pace.walk_mps) / (pace.run_mps - pace.walk_mps), 0, 1);
    const float nearer = (near_pct - runs * (float)breath->wish.far_pct) / 100;
    /* the waterfall has a distance of its own */
    return nearer * (1 - waterfall_draws_the_eye(&sim->waterfall, at_m));
}
