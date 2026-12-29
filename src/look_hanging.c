#include "look_hanging.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "crew.h"
#include "hanging_cut.h"
#include "hanging_shot.h"
#include "hash.h"
#include "look_hanging_mesh.h"
#include "look_scene.h"
#include "sim.h"
#include "sim_grass_fire.h"

#define WAKE_M 20.0f /* well outside the picture of the farthest camera */
#define STAYS_AWAKE_M \
    2.0f /* so much nearer what is awake counts: none goes to sleep and wakes by turns */
#define IN_SIGHT_M 15.0f /* nearer than this it needs a history when it wakes */
#define HISTORY_STEPS 120
#define FINE_TO_M 24.0f /* so far from the eye the mesh is finer than the nodes, at full quality */
#define FINE_LEAST_M 6.0f
#define BURNING_ENDS_MAX 48
#define SCRAPS_PER_STEP 0.045f /* from each thread that burns */
#define STEPS_MOST 8 /* in one picture; more is a jump in time */

typedef struct {
    LookHangings *hangings;
    const HangingAir *air;
} Swaying;

static void find_all(LookHangings *hangings, const LookScene *look, const LookFrom *from);
static void choose_awake(LookHangings *hangings, const LookScene *look, const Sim *sim,
                         bool is_jump);
static HangingAir air_of(const Sim *sim, const Flames *flames);
static int32_t finer_at(const LookScene *look, float far_m);
static bool is_under_roof(const LookScene *look, const HungCloth *hung);
static bool sweep_of(const HeroSword *sword, int32_t back, CutSweep *out);
static void step_one(void *about, int32_t i);
static void move_all(LookHangings *hangings, const Sim *sim, struct Crew *crew, int32_t steps);
static void shoot_through(LookHangings *hangings, const Arrows *arrows);
static void throw_scraps(LookHangings *hangings, const HungCloth *hung, uint32_t step);
static int32_t find_burning(const LookHangings *hangings, BurningEnd out[BURNING_ENDS_MAX]);
static bool is_in_picture(const LookScene *look, const Hanging *what);

bool look_hangings_init(LookHangings *hangings) {
    hangings->awake = malloc(HANGINGS_AWAKE_MAX * sizeof *hangings->awake);
    hangings->vertices = malloc(HUNG_VERTICES_MAX * sizeof *hangings->vertices);
    hangings->indices = malloc(HUNG_INDICES_MAX * sizeof *hangings->indices);
    for (int32_t i = 0; i < HANGINGS_AWAKE_MAX; i++) {
        hangings->which[i] = -1;
    }
    return hangings->awake && hangings->vertices && hangings->indices;
}

void look_hangings_free(LookHangings *hangings) {
    free(hangings->awake);
    free(hangings->vertices);
    free(hangings->indices);
    *hangings = (LookHangings){ 0 };
}

void look_hangings_collect(LookScene *look, const LookFrom *from) {
    LookHangings *hangings = &look->hangings;
    const Sim *sim = from->sim;
    find_all(hangings, look, from);
    hangings->vertex_count = hangings->index_count = 0;
    if (hangings->count == 0 || (look->tricks_off & LOOK_CLOTH)) {
        return;
    }
    const int32_t steps = (int32_t)(sim_step_count(sim) - hangings->step);
    const bool is_jump = !hangings->has_steps || steps < 0 || steps > STEPS_MOST;
    hangings->step = sim_step_count(sim);
    hangings->has_steps = true;
    hangings->had_her = hangings->had_her && !is_jump;
    choose_awake(hangings, look, sim, is_jump);
    move_all(hangings, sim, look->crew, is_jump ? 0 : steps);
    shoot_through(hangings, &sim->arrows);
    const Vec3 eye = vec3_sub(look->camera.eye, look->origin);
    for (int32_t i = 0; i < HANGINGS_AWAKE_MAX; i++) {
        if (hangings->which[i] >= 0 && is_in_picture(look, &hangings->awake[i].what)) {
            const HungCloth *hung = &hangings->awake[i];
            HungMesher mesher = { .to = hangings,
                              .hung = hung,
                              .from = vec3_sub(hung->origin, look->origin),
                              .alpha = from->alpha,
                              .eye = eye,
                              .now_s = (sim_step_count(sim) + (double)from->alpha) / SIM_HZ };
            mesher.far_m = vec3_len(vec3_sub(mesher.from, eye));
            mesher.finer = finer_at(look, mesher.far_m);
            if (is_under_roof(look, hung)) {
                mesher.from.z += look->cut.moves.y;
            }
            hung_mesh_add(&mesher);
        }
    }
    hung_mesh_add_scraps(hangings, look->origin, eye);
}

static int32_t finer_at(const LookScene *look, float far_m) {
    const float fine_to_m = lerpf(FINE_LEAST_M, FINE_TO_M, look->quality.of[QUALITY_FAR]);
    return far_m < fine_to_m ? HUNG_FINER_MAX : 1;
}

/* the curtain of the house she is in goes up with its eaves (look_house.h) */
static bool is_under_roof(const LookScene *look, const HungCloth *hung) {
    return look->set.hanging_count > 0 && hung->what.kind == HANGING_CURTAIN;
}

/* only when there is another set or village */
static void find_all(LookHangings *hangings, const LookScene *look, const LookFrom *from) {
    if (hangings->of_village == look->village.made && hangings->of_dress == from->dress) {
        return;
    }
    hangings->of_village = look->village.made;
    hangings->of_dress = from->dress;
    hangings->has_steps = false;
    const Village *village = &from->sim->village;
    hangings->count = village->hanging_count;
    memcpy(hangings->all, village->hangings, sizeof village->hangings);
    for (int32_t i = 0; from->dress && i < look->set.hanging_count; i++) {
        Hanging *what = &hangings->all[hangings->count++];
        *what = look->set.hanging[i];
        what->at = vec3_add(what->at, look->set.at);
        what->floor_m += look->set.at.z;
    }
}

static float far_from(const LookScene *look, const Hanging *what) {
    return hypotf(what->at.x - look->about.x, what->at.y - look->about.y);
}

/* the nearest ones, as many as there are places */
static void choose_awake(LookHangings *hangings, const LookScene *look, const Sim *sim,
                         bool is_jump) {
    float far_m[HUNG_MAX];
    bool wanted[HUNG_MAX] = { false }, moves[HUNG_MAX] = { false };
    for (int32_t i = 0; i < hangings->count; i++) {
        far_m[i] = far_from(look, &hangings->all[i]);
    }
    for (int32_t i = 0; i < HANGINGS_AWAKE_MAX; i++) {
        hangings->which[i] = is_jump ? -1 : hangings->which[i];
        if (hangings->which[i] >= 0) {
            far_m[hangings->which[i]] -= STAYS_AWAKE_M;
            moves[hangings->which[i]] = true;
        }
    }
    for (int32_t n = 0; n < HANGINGS_AWAKE_MAX; n++) {
        int32_t nearest = -1;
        for (int32_t i = 0; i < hangings->count; i++) {
            if (!wanted[i] && far_m[i] < WAKE_M && (nearest < 0 || far_m[i] < far_m[nearest])) {
                nearest = i;
            }
        }
        if (nearest >= 0) {
            wanted[nearest] = true;
        }
    }
    int32_t next = 0;
    for (int32_t i = 0; i < HANGINGS_AWAKE_MAX; i++) {
        if (hangings->which[i] >= 0 && wanted[hangings->which[i]]) {
            continue;
        }
        while (next < hangings->count && (!wanted[next] || moves[next])) {
            next++;
        }
        hangings->which[i] = next < hangings->count ? next : -1;
        if (next < hangings->count) {
            const Hanging *what = &hangings->all[next];
            const HangingAir air = air_of(sim, NULL);
            hanging_wake(&hangings->awake[i], what, &air,
                         far_m[next] < IN_SIGHT_M ? HISTORY_STEPS : 0);
            next++;
        }
    }
}

static HangingAir air_of(const Sim *sim, const Flames *flames) {
    return (HangingAir){ .wind = &sim->wind,
                         .shock = &sim->bell.push,
                         .land = &sim->terrain,
                         .wet = sim->wetness.open.soft,
                         .flames = flames };
}

/* the way of her blade in one of the last steps; back: 0 the newest */
static bool sweep_of(const HeroSword *sword, int32_t back, CutSweep *out) {
    const int32_t now = (sword->trail_head - back + SWORD_TRAIL_STEPS) % SWORD_TRAIL_STEPS;
    const int32_t was = (now - 1 + SWORD_TRAIL_STEPS) % SWORD_TRAIL_STEPS;
    if (!sword->trail_cuts[now]) {
        return false;
    }
    *out = (CutSweep){ .from = { sword->trail[was][0], sword->trail[was][1] },
                       .to = { sword->trail[now][0], sword->trail[now][1] },
                       .min = { -INFINITY, -INFINITY, -INFINITY }, /* no box */
                       .max = { INFINITY, INFINITY, INFINITY } };
    return true;
}

/* PERF: for the crew: no cloth reads what another one writes. All of them took 1 ms in one thread,
 * and just in the pictures that have a step of the simulation to do too. */
static void step_one(void *about, int32_t i) {
    const Swaying *all = about;
    if (all->hangings->which[i] >= 0) {
        hanging_step(&all->hangings->awake[i], all->air, SIM_DT_S);
    }
}

/* When a picture holds more than one step she goes her way through all of them evenly. */
static void move_all(LookHangings *hangings, const Sim *sim, struct Crew *crew, int32_t steps) {
    const bool has_her = sim->hero_entity != SIM_NO_HERO;
    Skeleton body = sim->gait.body;
    const Vec3 *now = sim->gait.body.joint;
    const Sheath worn = hero_sheath_at(&sim->sword, 1);
    const Vec3 sheath[2] = { vec3_sub(worn.mouth, vec3_scale(worn.to_tip, HILT_M)),
                             vec3_add(worn.mouth, vec3_scale(worn.to_tip, BLADE_M)) };
    const Vec3 *was_sheath = hangings->had_her ? hangings->her_sheath : sheath;
    const Flames flames = sim_flames(sim);
    const bool knows_way = hangings->had_her && steps > 1;
    for (int32_t k = 0; k < steps; k++) {
        Vec3 stick[4]; /* both ends before this step, both after it */
        for (int32_t i = 0; i < 4; i++) {
            const float way = (float)(k + i / 2) / (float)steps;
            stick[i] = vec3_lerp(was_sheath[i % 2], sheath[i % 2], way);
        }
        if (knows_way) {
            for (int32_t j = 0; j < JOINT_COUNT; j++) {
                const Vec3 was = hangings->her_joints[j];
                body.prev[j] = vec3_lerp(was, now[j], (float)k / (float)steps);
                body.joint[j] = vec3_lerp(was, now[j], (float)(k + 1) / (float)steps);
            }
        }
        CutSweep cut;
        HangingAir air = air_of(sim, &flames);
        BurningEnd burning[BURNING_ENDS_MAX];
        air.burning = burning;
        air.burning_count = find_burning(hangings, burning);
        air.body = has_her ? &body : NULL;
        air.has_hat = sim->hero_has_hat;
        air.stick = stick;
        air.cut = has_her && sweep_of(&sim->sword, steps - 1 - k, &cut) ? &cut : NULL;
        crew_share(crew, step_one, &(Swaying){ hangings, &air }, HANGINGS_AWAKE_MAX);
        for (int32_t i = 0; i < HANGINGS_AWAKE_MAX; i++) {
            if (hangings->which[i] >= 0) {
                throw_scraps(hangings, &hangings->awake[i], hangings->step + (uint32_t)k);
            }
        }
        scraps_step(&hangings->scraps, &sim->wind, &sim->terrain, SIM_DT_S);
    }
    if (steps == 0 && hangings->had_her) {
        return;
    }
    memcpy(hangings->her_joints, now, sizeof hangings->her_joints);
    memcpy(hangings->her_sheath, sheath, sizeof sheath);
    hangings->had_her = has_her;
}

/* the ways of all arrows since the last picture */
static void shoot_through(LookHangings *hangings, const Arrows *arrows) {
    if (arrows->passed - hangings->passed > ARROW_PASSES) {
        hangings->passed = arrows->passed - ARROW_PASSES;
    }
    for (; hangings->passed != arrows->passed; hangings->passed++) {
        const ArrowPass *pass = &arrows->passes[hangings->passed % ARROW_PASSES];
        for (int32_t i = 0; i < HANGINGS_AWAKE_MAX; i++) {
            if (hangings->which[i] >= 0) {
                hanging_shot(&hangings->awake[i], pass->from, pass->to, pass->burns);
            }
        }
    }
}

bool look_hangings_burn(const LookHangings *hangings) {
    bool do_burn = false;
    for (int32_t i = 0; i < HANGINGS_AWAKE_MAX; i++) {
        do_burn |= hangings->which[i] >= 0 && hangings->awake[i].burns;
    }
    return do_burn;
}

static int32_t find_burning(const LookHangings *hangings, BurningEnd out[BURNING_ENDS_MAX]) {
    int32_t count = 0;
    for (int32_t n = 0; n < HANGINGS_AWAKE_MAX; n++) {
        const HungCloth *hung = &hangings->awake[n];
        if (hangings->which[n] < 0 || !hung->burns) {
            continue;
        }
        for (int32_t i = 0; i < hung->cloth.piece_count; i++) {
            const ClothPiece *piece = &hung->cloth.pieces[i];
            for (int32_t k = 0; k < threads_of(hung, piece) && count < BURNING_ENDS_MAX; k++) {
                const int32_t end = node_on(hung, piece, k, nodes_along(hung, piece) - 1);
                if (hung->parts[i].burns[k]) {
                    out[count++] = (BurningEnd){ vec3_add(hung->origin, hung->cloth.pos[end]),
                                                 hung->what.seed };
                }
            }
        }
    }
    return count;
}

static void throw_scraps(LookHangings *hangings, const HungCloth *hung, uint32_t step) {
    for (int32_t i = 0; i < hung->cloth.piece_count && hung->burns; i++) {
        const ClothPiece *piece = &hung->cloth.pieces[i];
        for (int32_t k = 0; k < threads_of(hung, piece); k++) {
            const uint32_t dice = hash2_u32(k + 8 * i, (int32_t)step, hung->what.seed);
            if (hung->parts[i].burns[k] && hash_unit(0, 0, dice) < SCRAPS_PER_STEP) {
                const int32_t end = node_on(hung, piece, k, nodes_along(hung, piece) - 1);
                scraps_throw(&hangings->scraps, vec3_add(hung->origin, hung->cloth.pos[end]));
            }
        }
    }
}

/* or so little outside that its shadow may fall into it */
static bool is_in_picture(const LookScene *look, const Hanging *what) {
    const float room = 1.6f;
    const Vec4 at = mat4_point(&look->to_screen, vec3_sub(what->at, look->origin));
    return at.w > 0 && fabsf(at.x) < room * at.w && fabsf(at.y) < room * at.w;
}
