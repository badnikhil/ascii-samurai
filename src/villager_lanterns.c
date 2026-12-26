#include "villager_lanterns.h"

#include <math.h>

#include "village_posts.h"

/* all by the sine of the height of the sun */
#define LIGHTS_FROM 0.10f
#define NIGHT_FROM (-0.12f)
#define PUTS_OUT_FROM (-0.03f)
#define BURNT_DOWN 0.45f
#define NEXT_BURNT_DOWN 0.03f

static bool is_done(const Villagers *all, const VillagersAround *around, int32_t post);

bool villager_is_evening(const VillagersAround *around) {
    return around->calendar_day - floor(around->calendar_day) > 0.5;
}

bool villager_lanterns_wait(const Villagers *all, const VillagersAround *around) {
    const bool is_time = villager_is_evening(around) ? around->sun_z < LIGHTS_FROM
                                                     : around->sun_z > PUTS_OUT_FROM;
    for (int32_t i = 0; is_time && i < around->village->post_count; i++) {
        if (!is_done(all, around, i)) {
            return true;
        }
    }
    return false;
}

static bool is_done(const Villagers *all, const VillagersAround *around, int32_t post) {
    return (bool)(all->lit >> post & 1) == villager_is_evening(around);
}

int32_t villager_lantern_next(const Villagers *all, const Villager *v,
                              const VillagersAround *around) {
    int32_t best = -1;
    float best_m = INFINITY;
    for (int32_t i = 0; i < around->ways->spot_count; i++) {
        const VillageSpot *spot = &around->ways->spot[i];
        const float far_m =
            vec2_len(vec2_sub(spot->at_m, (Vec2){ v->body.pos.x, v->body.pos.y }));
        if (spot->kind == SPOT_LANTERN && !is_done(all, around, spot->of) && far_m < best_m) {
            best_m = far_m;
            best = i;
        }
    }
    return best;
}

void villager_lantern_tell(Villagers *all, const VillagersAround *around, int32_t post,
                           bool burns) {
    const Vec2 lamp = village_post_lamp_m(&around->village->posts[post]);
    all->lit = burns ? all->lit | 1u << post : all->lit & ~(1u << post);
    if (around->lamps) { /* told the same again it does nothing */
        (void)(burns ? lamp_orders_light(around->lamps, lamp, around->now_s)
                     : lamp_orders_put_out(around->lamps, lamp, around->now_s));
    }
}

void villagers_keep_lanterns(Villagers *all, const VillagersAround *around, bool jumped) {
    if (all->count == 0) { /* nobody lives here */
        return;
    }
    for (int32_t i = 0; i < around->village->post_count; i++) {
        if (jumped) {
            villager_lantern_tell(all, around, i, around->sun_z < NIGHT_FROM);
        } else if (all->lit >> i & 1 && !villager_is_evening(around) &&
                   around->sun_z > BURNT_DOWN + NEXT_BURNT_DOWN * (float)i) {
            villager_lantern_tell(all, around, i, false);
        }
    }
}
