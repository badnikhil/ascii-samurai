/* fight_body: a fighter from the ground up. The feet carry the hips, the hips the trunk; each goes
 * after the one below it as fast as a body can. */
#include "fighter_parts.h"
#include "physics_constants.h"
#include "rotation.h"

#define HER_SWORD_KG 1.1f
/* springs: how fast they are, and what they stop at */
#define FACE_RADPS 9.0f
#define FACE_MOST_RADPS 4.5f
#define FACE_PULLS_RAD 0.7f /* farther off nothing pulls harder */
#define CHEST_RADPS 17.0f
#define CHEST_DAMPED 0.8f
#define CHEST_MOST_RAD 0.85f
#define LEAN_RADPS 11.0f
#define LEAN_DAMPED 0.8f
#define LEAN_MOST 0.55f
#define LEANS_INTO_PUSH 0.15f /* tangent for each g that speeds him up */
#define HIPS_RADPS 13.0f
#define HIPS_FOLLOW_MPS 3.0f /* to where his legs hold them */
#define POSTURE_PER_S 5.0f
#define SLACKENS 2.0f /* of the time he reels: so much sooner his arms hang */
/* the cut, and the step in */
#define SETS_OUT_FROM 0.10f  /* of the wind-up: his weight goes first */
#define FOOT_GOES_FROM 0.50f /* the foot comes down with the blow */
#define STEP_IN_MOST_M 0.42f
#define STEP_IN_PER_S 5.0f
#define STEP_IN_MPS 1.2f
#define FRONT_FOOT_M 0.27f
#define RUN_IN_M 0.35f
#define RUN_IN_S 0.22f
/* who runs leans into it, and more while he gets faster */
#define RUN_LEANS 0.04f
#define RUN_LEANS_MOST_MPS 4.0f
#define SPEEDS_UP_LEANS 0.09f
#define SPEEDS_UP_MOST_MPS 2.0f
/* he bends to a sword that sticks in the ground, an arm's length from it */
#define BENDS_AHEAD 1.4f
#define BENDS_DOWN 0.6f
#define COMES_UP 0.6f /* of that while he draws it */
#define TAKES_FROM_M 0.46f
#define TAKES_PER_S 4.0f
#define TAKES_BACK_MPS 0.6f
#define TAKES_ON_MPS 0.3f
/* in fear, if he wishes nothing, half a step back */
#define FEAR_NEAR_M 0.08f
#define FEAR_PER_S 3.0f
#define FEAR_MPS 0.8f
#define BOW 0.06f

typedef struct { /* at whom or what he goes, and how */
    Vec2 way;
    float far_m, face_rad;
    float share;    /* of the phase */
    float runs_mps; /* that way */
    bool strikes, runs, may_wait;
} Aim;

static void dash(Fighter *f, const Terrain *terrain);
static void fly(Fighter *f, const Fighter *was, float share);
static float phase_share(const Fighter *f);
static void wants_go_on(Fighter *f, float dt_s);
static void bends_to_sword(Fighter *f);
static Aim aim_of(const Fight *fight, int32_t which);
static void foot_sets_out(Fighter *f, const Aim *aim);
static FeetWish feet_wish(const Fighter *f, const Aim *aim);
static Vec2 goes_where(const Fighter *f);
static void leans_on_hers(Fighter *f, Vec2 way, float dt_s);
static Vec2 hips_go(Fighter *f, const FeetWish *feet, const Terrain *terrain, float dt_s);
static void hips_rise(Fighter *f, float dt_s);
static float feet_let_m(const Fighter *f);
static float standing_lets_m(const Fighter *f);
static float foot_lets_m(const Fighter *f, int32_t side);
static void turns(Fight *fight, int32_t which, float to_face_rad, float dt_s);
static void leans(Fighter *f, Vec2 push_mps2, float dt_s);
static float run_leans(const Fighter *f);
static float spring(float off, float speed, float radps, float damped);
static void push_apart(Fighter *p, Fighter *q);
static StanceHand hangs(const Fighter *f, int32_t side);
static StanceHand left_hand(const Fighter *f);

void fighter_body_moves(Fight *fight, int32_t which, const Terrain *terrain, float dt_s) {
    Fighter *f = &fight->all[which];
    if (f->phase == PHASE_FALLS) {
        return;
    }
    if (f->wish.dashes) {
        dash(f, terrain);
        return;
    }
    wants_go_on(f, dt_s);
    const Aim aim = aim_of(fight, which);
    foot_sets_out(f, &aim);
    const FeetWish feet = feet_wish(f, &aim);
    if (f->pressed) {
        leans_on_hers(f, aim.way, dt_s);
    }
    const Vec2 push_mps2 = hips_go(f, &feet, terrain, dt_s);
    hips_rise(f, dt_s);
    turns(fight, which, aim.face_rad, dt_s);
    leans(f, push_mps2, dt_s);
}

static float next_share(Fighter *f) { /* evenly over the parts of the step that are left */
    const float share = 1 / (float)f->parts_left;
    f->parts_left = f->parts_left > 1 ? f->parts_left - 1 : 1;
    return share;
}

/* She is there before an eye has followed; the feet come down under her. */
static void dash(Fighter *f, const Terrain *terrain) {
    const float share = next_share(f);
    const Vec2 at = { f->hips.x, f->hips.y }, to = vec2_lerp(at, f->wish.dash_to, share);
    const Fighter was = *f;
    f->hips = hips_over(f, terrain, to);
    f->hips_mps = (Vec3){ 0, 0, 0 };
    f->face_radps = 0;
    f->face_rad += share * angle_to(f->face_rad, f->wish.face_rad);
    f->wants = f->wish.poses ? move_between(&f->wants, &f->wish.pose, share) : f->wants;
    f->chest_rad = f->wants.chest_rad;
    f->chest_radps = 0;
    f->lean = f->lean_ps = (Vec2){ 0, 0 };
    fight_feet_begin(f->foot, &f->make.build, terrain, to, f->face_rad);
    if (f->wish.flies > 0) {
        fly(f, &was, share);
    }
}

/* nothing under her: the feet go with the hips, and she leans as her pose says */
static void fly(Fighter *f, const Fighter *was, float share) {
    const float goes = share * f->wish.flies;
    const Vec2 fwd = { cosf(f->face_rad), sinf(f->face_rad) };
    f->hips.z = lerpf(was->hips.z, f->hips.z + f->wish.up_m, goes);
    f->lean = vec2_lerp(was->lean, vec2_scale(fwd, f->wants.ahead), goes);
    f->chest_rad = lerpf(was->chest_rad, f->wants.chest_rad, goes);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 off = f->wish.feet[side];
        f->foot[side].to = f->foot[side].from =
            (Vec3){ f->hips.x + off.x * fwd.x - off.y * fwd.y,
                    f->hips.y + off.x * fwd.y + off.y * fwd.x, f->hips.z + off.z };
    }
}

/* ---- the pose he goes to ---- */

static float phase_share(const Fighter *f) {
    return f->phase_long_s > 0 ? f->phase_s / f->phase_long_s : 0;
}

static void wants_go_on(Fighter *f, float dt_s) {
    const FighterWish *wish = &f->wish;
    const float share = phase_share(f);
    const MovePose calm = move_posture(wish->posture),
                   posture = fight_look_posture(&f->look, &calm);
    const MovePose wanted = f->wants;
    f->rests = move_between(&f->rests, &posture, fminf(POSTURE_PER_S * dt_s, 1));
    if (!wish->poses && f->phase == PHASE_REELS) {
        const MovePose slack = move_posture(POSTURE_LOW);
        f->wants = move_between(&f->from, &slack, clampf(SLACKENS * share, 0, 1));
    } else if (!wish->poses) {
        f->wants = move_pose(f->move, f->phase, share, &f->from, &f->rests);
    }
    if (f->sword.where == SWORD_TAKEN) {
        bends_to_sword(f);
    }
    if (f->eases_s > 0) { /* he was held: no leap to where he would be by now */
        f->wants = move_between(&wanted, &f->wants, fminf(dt_s / f->eases_s, 1));
        f->eases_s -= dt_s;
    }
    if (wish->poses) {
        f->wants = move_between(&f->wants, &wish->pose, next_share(f));
    }
}

/* and comes up with it */
static void bends_to_sword(Fighter *f) {
    const float t = f->sword.since_s;
    const float bends =
        shape_smooth(0, BENDS_S, t) - COMES_UP * shape_smooth(REACHES_S, REACHES_S + DRAWS_S, t);
    f->wants.ahead += BENDS_AHEAD * f->bends_m * bends;
    f->wants.down_m += BENDS_DOWN * f->bends_m * bends;
}

/* ---- the step in ---- */

static Aim aim_of(const Fight *fight, int32_t which) {
    const Fighter *f = &fight->all[which];
    const FighterWish *wish = &f->wish;
    Aim aim = { .way = { cosf(f->face_rad), sinf(f->face_rad) },
                .far_m = fighter_reach_m(f),
                .face_rad = wish->face_rad,
                .share = phase_share(f),
                .strikes = f->move != MOVE_NONE && f->move != MOVE_PARRY,
                .may_wait = wish->holds && f->phase == PHASE_WIND_UP }; /* he steps as he cuts */
    if (wish->aims || (wish->at >= 0 && wish->at < fight->count)) {
        const Vec3 there =
            wish->aims ? (Vec3){ wish->aim.x, wish->aim.y, 0 } : fight->all[wish->at].hips;
        const Vec3 off = vec3_sub(there, f->hips);
        aim.way = vec2_norm((Vec2){ off.x, off.y });
        aim.far_m = hypotf(off.x, off.y);
        aim.face_rad = atan2f(off.y, off.x);
    }
    aim.runs_mps = goes_mps(f, aim.way);
    aim.runs = aim.runs_mps > RUNS_FROM_MPS;
    return aim;
}

/* The front foot carries the cut to a place that holds from now on; one who comes running goes
 * over into the cut with a long last stride. */
static void foot_sets_out(Fighter *f, const Aim *aim) {
    if (aim->may_wait || !(f->phase == PHASE_WIND_UP || is_cutting(f))) {
        f->foot_goes = false;
        return;
    }
    const float front_m = FRONT_FOOT_M * size_of(f),
                needs_m = aim->far_m - fighter_reach_m(f) + front_m;
    const float runs_in_m = RUN_IN_M + RUN_IN_S * aim->runs_mps; /* so far off it can come down */
    const bool is_time =
        aim->runs ? needs_m < runs_in_m : f->phase == PHASE_CUT || aim->share > FOOT_GOES_FROM;
    if (aim->strikes && !f->foot_goes && is_time) {
        const float goes_m =
            clampf(needs_m, front_m, aim->runs ? runs_in_m : front_m + STEP_IN_MOST_M);
        f->foot_goes = true;
        f->cut_to = vec2_add((Vec2){ f->hips.x, f->hips.y }, vec2_scale(aim->way, goes_m));
    }
}

static FeetWish feet_wish(const Fighter *f, const Aim *aim) {
    const bool reels = f->phase == PHASE_REELS;
    /* the weight sets out before the foot */
    const bool sets_out = aim->strikes && !aim->runs && !aim->may_wait &&
                          f->phase == PHASE_WIND_UP && aim->share > SETS_OUT_FROM;
    const float lacks_m = aim->far_m - fighter_reach_m(f);
    const Vec2 wanted_mps =
        reels      ? (Vec2){ 0, 0 }
        : sets_out ? vec2_scale(aim->way, clampf(lacks_m * STEP_IN_PER_S, 0, STEP_IN_MPS))
                   : goes_where(f);
    return (FeetWish){ .hips = f->hips,
                       .hips_mps = { f->hips_mps.x, f->hips_mps.y },
                       .wanted_mps = wanted_mps,
                       .face_rad = f->face_rad,
                       .cuts = aim->strikes && f->foot_goes,
                       .cut_to = f->cut_to,
                       .hurry = reels ? 1 : f->wish.hurry };
}

static Vec2 goes_where(const Fighter *f) {
    if (f->sword.where == SWORD_TAKEN) { /* nearer he would draw it into his leg */
        const Vec2 to = { f->flight_ends.guard.x - f->hips.x, f->flight_ends.guard.y - f->hips.y };
        const float far_m = fmaxf(vec2_len(to), 1e-3f);
        const float mps =
            clampf(TAKES_PER_S * (far_m - TAKES_FROM_M), -TAKES_BACK_MPS, TAKES_ON_MPS);
        return vec2_scale(to, mps / far_m);
    }
    if (f->look.fear <= 0 || vec2_len(f->wish.go_mps) > 0) {
        return f->wish.go_mps;
    }
    const Vec2 off = vec2_sub(f->look.back_to, (Vec2){ f->hips.x, f->hips.y });
    const float far_m = vec2_len(off);
    return far_m < FEAR_NEAR_M ? (Vec2){ 0, 0 }
                               : vec2_scale(off, clampf(FEAR_PER_S * far_m, 0, FEAR_MPS) / far_m);
}

/* ---- the hips: a weight that only the feet can push, and what hits him ---- */

/* His arms are folded against what stands: all of him stands there. */
static void leans_on_hers(Fighter *f, Vec2 way, float dt_s) {
    const float stays = fmaxf(goes_mps(f, way), 0) * fminf(PRESSED_PER_S * dt_s, 1);
    f->hips_mps.x -= way.x * stays;
    f->hips_mps.y -= way.y * stays;
}

/* how the feet push them, m/s2 */
static Vec2 hips_go(Fighter *f, const FeetWish *feet, const Terrain *terrain, float dt_s) {
    const BodyBuild *build = &f->make.build;
    const Vec2 press = fight_feet_press_for(f->foot, feet, build);
    const Vec2 push_mps2 = fight_feet_push(f->hips, press, build);
    f->hips_mps.x += push_mps2.x * dt_s;
    f->hips_mps.y += push_mps2.y * dt_s;
    f->loses_feet = fight_feet_are_lost(f->foot, feet, build);
    fight_feet_step(f->foot, feet, build, terrain, dt_s);
    const Vec2 to = { f->hips.x + f->hips_mps.x * dt_s, f->hips.y + f->hips_mps.y * dt_s };
    const Vec2 held = fight_feet_hold(f->foot, to, f->hips.z, f->face_rad, build);
    if (held.x != to.x || held.y != to.y) { /* a leg at its end stops him, it does not pull */
        const Vec2 out = vec2_norm(vec2_sub(to, held));
        const float goes = fmaxf(goes_mps(f, out), 0);
        f->hips_mps.x -= goes * out.x;
        f->hips_mps.y -= goes * out.y;
    }
    const float held_m = vec2_len(vec2_sub(held, to)), most_step_m = HIPS_FOLLOW_MPS * dt_s;
    const Vec2 is_at = vec2_lerp(to, held, fminf(1, most_step_m / fmaxf(held_m, 1e-9f)));
    f->hips.x = is_at.x;
    f->hips.y = is_at.y;
    return push_mps2;
}

static void hips_rise(Fighter *f, float dt_s) {
    const float ground_m = 0.5f * (f->foot[0].to.z + f->foot[1].to.z);
    const float high_m =
        fminf(ground_m + HIPS_HIGH * f->make.build.hip_m - f->wants.down_m, feet_let_m(f));
    const float run_was_m = f->run.up_m;
    fight_run_step(&f->run, f->foot, hypotf(f->hips_mps.x, f->hips_mps.y),
                   f->make.strength * HER_SWORD_KG / f->make.sword_kg, dt_s);
    f->hips.z -= run_was_m; /* the springs know nothing of it */
    f->hips_mps.z += spring(high_m - f->hips.z, f->hips_mps.z, HIPS_RADPS, 1) * dt_s;
    f->hips.z += f->hips_mps.z * dt_s + f->run.up_m;
    const float most_m = standing_lets_m(f);
    if (f->hips.z > most_m) {
        f->hips.z = most_m;
        f->hips_mps.z = fminf(f->hips_mps.z, 0);
    }
}

/* So high the hips can be over the feet: the farther apart these are, the lower. A foot in the air
 * counts where it will stand, so he sinks into a long step before he lands. */
static float feet_let_m(const Fighter *f) {
    return fminf(foot_lets_m(f, SIDE_LEFT), foot_lets_m(f, SIDE_RIGHT));
}

/* over those alone that stand */
static float standing_lets_m(const Fighter *f) {
    float least_m = INFINITY;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        if (fight_foot_stands(&f->foot[side])) {
            least_m = fminf(least_m, foot_lets_m(f, side));
        }
    }
    return least_m;
}

static float foot_lets_m(const Fighter *f, int32_t side) {
    const BodyBuild *b = &f->make.build;
    const FighterFoot *foot = &f->foot[side];
    const float hips_rad = f->face_rad + f->wants.hips_rad, on_s = fmaxf(foot->left_s, 0);
    const Vec2 out = vec2_rot((Vec2){ 0, side_sign(side) * b->half_hips_m }, hips_rad);
    const Vec2 off = { foot->to.x - f->hips.x - out.x - f->hips_mps.x * on_s,
                       foot->to.y - f->hips.y - out.y - f->hips_mps.y * on_s };
    const Vec2 fwd = { cosf(foot->to_rad), sinf(foot->to_rad) };
    return foot->to.z + fight_foot_lets_m(off, fwd, b);
}

/* ---- the trunk ---- */

/* the trunk after the hips */
static void turns(Fight *fight, int32_t which, float to_face_rad, float dt_s) {
    Fighter *f = &fight->all[which];
    fight_look_step(fight, which, to_face_rad, dt_s);
    f->steps_off_s = fmaxf(f->steps_off_s - dt_s, 0);
    const float turn = angle_to(f->face_rad, f->look.faces_rad);
    f->face_radps +=
        spring(clampf(turn, -FACE_PULLS_RAD, FACE_PULLS_RAD), f->face_radps, FACE_RADPS, 1) * dt_s;
    f->face_radps = clampf(f->face_radps, -FACE_MOST_RADPS, FACE_MOST_RADPS);
    f->face_rad = remainderf(f->face_rad + f->face_radps * dt_s, TAU_F);
    const float looks = (f->phase == PHASE_GUARD ? f->look.chest_rad : 0) + f->run.chest_rad;
    f->chest_radps += spring(f->wants.chest_rad + looks - f->chest_rad, f->chest_radps, CHEST_RADPS,
                             CHEST_DAMPED) *
                      dt_s;
    f->chest_rad += f->chest_radps * dt_s;
    if (fabsf(f->chest_rad) > CHEST_MOST_RAD) {
        f->chest_rad = clampf(f->chest_rad, -CHEST_MOST_RAD, CHEST_MOST_RAD);
        f->chest_radps = 0;
    }
}

/* He leans into what speeds him up. */
static void leans(Fighter *f, Vec2 push_mps2, float dt_s) {
    const Vec2 ahead = { cosf(f->face_rad), sinf(f->face_rad) };
    const Vec2 to = vec2_add(vec2_scale(ahead, f->wants.ahead + run_leans(f)),
                             vec2_scale(push_mps2, LEANS_INTO_PUSH / GRAVITY_MPS2));
    f->lean_ps.x += spring(to.x - f->lean.x, f->lean_ps.x, LEAN_RADPS, LEAN_DAMPED) * dt_s;
    f->lean_ps.y += spring(to.y - f->lean.y, f->lean_ps.y, LEAN_RADPS, LEAN_DAMPED) * dt_s;
    f->lean = vec2_add(f->lean, vec2_scale(f->lean_ps, dt_s));
    const float leaning = vec2_len(f->lean);
    if (leaning > LEAN_MOST) {
        f->lean = vec2_scale(f->lean, LEAN_MOST / leaning);
        f->lean_ps = (Vec2){ 0, 0 };
    }
}

static float run_leans(const Fighter *f) {
    const float wants_mps = vec2_len(f->wish.go_mps);
    const float ahead_mps = goes_mps(f, (Vec2){ cosf(f->face_rad), sinf(f->face_rad) });
    const float lacks_mps = clampf(wants_mps - ahead_mps, 0, SPEEDS_UP_MOST_MPS);
    return wants_mps < RUNS_FROM_MPS
               ? 0
               : RUN_LEANS * clampf(ahead_mps, 0, RUN_LEANS_MOST_MPS) + SPEEDS_UP_LEANS * lacks_mps;
}

static float spring(float off, float speed, float radps, float damped) {
    return radps * radps * off - 2 * damped * radps * speed;
}

/* ---- two of them ---- */

void fighters_apart(Fight *fight) {
    for (int32_t a = 0; a < fight->count; a++) {
        for (int32_t b = a + 1; b < fight->count; b++) {
            Fighter *p = &fight->all[a], *q = &fight->all[b];
            if (p->phase != PHASE_FALLS && q->phase != PHASE_FALLS && !p->wish.dashes &&
                !q->wish.dashes) {
                push_apart(p, q);
            }
        }
    }
}

static void push_apart(Fighter *p, Fighter *q) {
    const Vec2 way = { p->hips.x - q->hips.x, p->hips.y - q->hips.y };
    const float far_m = vec2_len(way), lacks_m = BODIES_APART_M - far_m;
    if (lacks_m <= 0) {
        return;
    }
    const Vec2 n = vec2_scale(way, 1 / fmaxf(far_m, 1e-4f));
    const float nears =
        (p->hips_mps.x - q->hips_mps.x) * n.x + (p->hips_mps.y - q->hips_mps.y) * n.y;
    const float share = p->make.legend   ? 0
                        : q->make.legend ? 1
                                         : q->make.body_kg / (p->make.body_kg + q->make.body_kg);
    const float part = APART_SHARE * lacks_m;
    const float stops = nears < 0 ? -nears : 0;
    p->hips.x += n.x * part * share;
    p->hips.y += n.y * part * share;
    q->hips.x -= n.x * part * (1 - share);
    q->hips.y -= n.y * part * (1 - share);
    p->hips_mps.x += n.x * stops * share;
    p->hips_mps.y += n.y * stops * share;
    q->hips_mps.x -= n.x * stops * (1 - share);
    q->hips_mps.y -= n.y * stops * (1 - share);
}

/* ---- the joints ---- */

void fighter_pose_body(Fighter *f) {
    Stance *stance = &f->stance;
    stance->hips = f->hips;
    stance->pelvis_rad = f->face_rad + f->wants.hips_rad;
    stance->chest_rad = f->face_rad + f->chest_rad;
    stance->lean = f->lean;
    stance->head_rad = f->face_rad + f->look.head_rad;
    stance->bow = BOW;
    const bool one_hand = f->wish.one_hand;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        stance->foot[side] = fight_foot_now(&f->foot[side], side);
        stance->grip[side] = side == SIDE_LEFT && one_hand ? 0 : f->grip[side];
        stance->hand[side] =
            side == SIDE_LEFT && f->wish.left_goes > 0 ? left_hand(f) : hangs(f, side);
    }
    stance->sword[SIDE_RIGHT] = f->sword.pose;
    stance->both = !one_hand;
    stance->left_back = f->wish.left_goes;
    stance_pose(stance, &f->make.build, &f->body);
}

/* a hand that holds nothing hangs at his side, at ease */
static StanceHand hangs(const Fighter *f, int32_t side) {
    const float rad = f->face_rad + f->chest_rad, c = cosf(rad), sn = sinf(rad);
    const float out = 0.24f * side_sign(side);
    const Vec3 at = { 0.05f * c - out * sn, 0.05f * sn + out * c, -0.02f };
    return (StanceHand){
        vec3_add(f->hips, vec3_scale(at, size_of(f))),
        { { 0.25f * c, 0.25f * sn, -0.968f }, { 0.968f * c, 0.968f * sn, 0.25f }, { sn, -c, 0 } }
    };
}

/* on its way to left_at, the palm there and the fingers ahead and across her */
static StanceHand left_hand(const Fighter *f) {
    const StanceHand rests = hangs(f, SIDE_LEFT);
    const Vec3 way = vec3_scale(vec3_sub(f->body.chest.fwd, f->body.chest.left), sqrtf(0.5f));
    const Vec3 wrist = vec3_sub(f->wish.left_at, vec3_scale(way, 0.5f * f->make.build.hand_m));
    const BodyAxes there = body_axes_from(vec3_cross(f->body.chest.up, way), f->body.chest.up);
    const float share = f->wish.left_goes;
    const Vec3 turn = vec3_scale(rotation_between(&rests.axes, &there), share);
    return (StanceHand){ vec3_lerp(rests.wrist, wrist, share),
                         body_axes_from(rotation_apply(turn, rests.axes.left),
                                        rotation_apply(turn, rests.axes.up)) };
}
