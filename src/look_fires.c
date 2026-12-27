#include "look_fires.h"

#include "fire_stand.h"
#include "look_scene.h"
#include "sim.h"

#define LAMP_PER_M 8.0f     /* how strong a lamp it is for each metre of half its breadth */
#define LAMP_UP 1.1f         /* of the same: so high over the embers */
#define LAMP_LEAST_UP_M 0.18f
#define FED_BURSTS_S 0.6f
#define LEAST_BURNS 0.02f /* below it no flame is left to be seen */
#define SEEN_M 50.0f /* PERF: one farther off is only a lamp */

int32_t look_fires_collect(LookScene *look, const LookFrom *from, int32_t lamps) {
    const Sim *sim = from->sim;
    LookFires *fires = &look->fires;
    LookSet *set = &look->set;
    const int32_t step = (int32_t)sim_step_count(sim);
    fires->new_steps = step - fires->step;
    fires->step = step;
    fires->fire_count = fires->burst_count = 0;
    LookSet stands = { .mesh = look->things };
    fires->stand_first = look->things.index_count;
    for (int32_t i = 0; i < sim->fires.count && lamps < LOOK_LAMPS; i++) {
        const Fire *fire = &sim->fires.all[i];
        const float up_m = LAMP_LEAST_UP_M + LAMP_UP * fire->wide_m;
        const Vec3 off = vec3_sub(fire->at, set->at);
        set->lamp[lamps] = (LookLamp){ .kind = LAMP_FIRE };
        set->lamps[lamps++] =
            (Vec4){ off.x, off.y, off.z + up_m, LAMP_PER_M * fire->wide_m * fire->burns };
        if (vec3_len(vec3_sub(fire->at, look->about)) > SEEN_M) {
            continue;
        }
        if (fire->burns > LEAST_BURNS) {
            look_fires_add(fires, (LookFire){
                                      .at = vec3_sub(fire->at, look->origin),
                                      .wide_m = fire->wide_m,
                                      .burns = fire->burns,
                                      .steams = fire->hisses,
                                      .bursts = (float)fire->fed_steps * SIM_DT_S < FED_BURSTS_S,
                                  });
        }
        if (fire->up_m > 0) {
            fire_stand_add(&stands, vec3_sub(fire->at, look->origin), fire->wide_m, fire->up_m);
        }
    }
    look->things = stands.mesh;
    fires->stand_count = look->things.index_count - fires->stand_first;
    return lamps;
}

void look_fires_add(LookFires *fires, LookFire fire) {
    if (fires->fire_count < FIRES_SHOWN) {
        fires->fire[fires->fire_count++] = fire;
    }
}

void look_fires_burst(LookFires *fires, LookBurst burst) {
    if (fires->burst_count < FIRE_BURSTS) {
        fires->burst[fires->burst_count++] = burst;
    }
}
