#include "villager_pose.h"

#include "villager_company.h"
#include "villager_day.h"
#include "villager_fire.h"
#include "villager_load.h"
#include "villager_people.h"
#include "villager_watch.h"

#define BOW_RAD 0.62f
#define SEATED_HIPS_M 0.10f /* the hip joints over the seat */
#define SEATED_BACK_M 0.46f
#define SITS_LEAN_RAD 0.55f
#define HAULS_LEAN 0.30f /* back, against the weight of the beam */
#define RESTS_APART_S 20.0f /* two who stand together do not sway together */

static void sit_down(Villager *v, const VillagersAround *around);
static HeroMotion motion_of(const Villager *v);

void villager_pose_at_once(Villager *v, const VillagersAround *around) {
    const HeroMotion motion = motion_of(v);
    hero_gait_stand_as(&v->gait, &v->build, &motion, &around->ground);
    villager_load_take(v, around->ground.terrain);
}

void villagers_pose(Villagers *all, const VillagersAround *around) {
    for (int32_t i = 0; i < all->count; i++) {
        Villager *v = &all->all[i];
        const VillagerPerson *who = &VILLAGER_PEOPLE[v->kind];
        if (v->sleeps || villager_is_in(v)) {
            continue;
        }
        const float down = v->stoop * v->stoop * (3 - 2 * v->stoop);
        /* as she with the basket does */
        const bool picks = v->tool == TOOL_NONE && v->kind != VILLAGER_CHILD;
        const VillagerPerson *as = picks ? &VILLAGER_PEOPLE[VILLAGER_WOMAN] : who;
        const float work_bow_rad = as->work_bow_rad, work_sink_m = as->work_sink_m;
        v->gait.stance = (HeroStance){
            .lean = who->lean - HAULS_LEAN * v->day.hauls,
            .sink_m = who->sink_m + work_sink_m * down,
            .steady = v->tool == TOOL_POLE || v->tool == TOOL_BROOM ? 0.8f : 0,
            .rests_later_s = RESTS_APART_S * v->own,
            .chest_rad = villager_work_twist_rad(v),
            .bow_rad = fmaxf(hero_bow_rad(&v->bow, BOW_RAD * who->bow), work_bow_rad * down) +
                       villager_work_bow_rad(v) + villager_nod_rad(v),
        };
        villager_fire_stance(v, &v->gait.stance);
        villager_watch_step(v, &around->festival, around->dt_s);
        villager_watch_stance(v, &v->gait.stance);
        sit_down(v, around);
        const HeroMotion motion = motion_of(v);
        /* in the doorway the floor is where he is, whatever the walls and the land there */
        const bool in_door = v->day.stage == DAY_IN || v->day.stage == DAY_OUT;
        const EntitySurroundings under = { around->ground.terrain,
                                           in_door && !v->on_ground ? NULL
                                                                    : around->ground.colliders };
        v->gait.walk = around->walk;
        hero_gait_step(&v->gait, &motion, &under, around->dt_s);
        villager_load_step(v, around->ground.terrain, around->dt_s);
        villager_fire_arms(v);
        villager_watch_arms(v, &around->festival);
    }
}

/* the hips go back and down on to the seat, the trunk forward over the feet on the way */
static void sit_down(Villager *v, const VillagersAround *around) {
    if (v->day.sit <= 0) {
        return;
    }
    const float part = v->day.sit * v->day.sit * (3 - 2 * v->day.sit);
    const float up_m = around->ways->spot[v->day.spot].seat_m + SEATED_HIPS_M - v->body.pos.z;
    HeroStance *stance = &v->gait.stance;
    stance->sink_m += (v->build.hip_m - up_m) * part;
    stance->back_m = SEATED_BACK_M * part;
    stance->lean = 0.05f;
    stance->bow_rad += SITS_LEAN_RAD * sinf(PI_F * part);
}

static HeroMotion motion_of(const Villager *v) {
    return (HeroMotion){ .pos = v->body.pos,
                         .vel = v->body.vel,
                         .facing_rad = v->facing_rad,
                         .grounded = v->body.grounded,
                         .accel_mps2 = v->accel_mps2,
                         .heading_rad = v->heading_rad,
                         .turn_radps = v->turn_radps };
}
