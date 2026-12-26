#include "fight_steel.h"

#include <float.h>
#include <stddef.h>

#include "physics_constants.h"
#include "rotation.h"

#define ROWS_MAX 160
#define BLADES_MAX 8
#define ROUNDS 14
#define MENDS 5
#define NEAR_M 0.012f  /* what is nearer is looked at, whatever the speed */
#define LETS_M 0.0010f /* so deep nothing is done about it */
#define BOUNCES 0.30f  /* steel on steel gives back this share of the speed */
#define BOUNCES_FROM_MPS 0.6f
#define SLIPS_STEEL 0.12f /* friction */
#define BITES_HERS 3.0f   /* edge in edge: it stays where it struck */
#define SLIPS_BODY 0.30f
#define SLIPS_STRAW 0.25f
#define FASTEST_MENDS_MPS 1.5f
#define JUMP_NEAR_M 0.12f
#define HELD_RADPS 36.0f
#define FARTHEST 1.2f /* times its length, from the guard to where anything meets a blade */

typedef struct {
    int32_t a, b;    /* whose sword; whose other sword, or -1 */
    Vec3 ra, rb, n;  /* from the guards to the place; from b to a */
    Vec3 other_mps;  /* of what is no sword */
    float least_mps; /* along n they part at least so fast */
    float inverse_kg, slips;
    float impulse;
    FightEvent event; /* with: what it is */
    bool is_reach;    /* an arm, nothing that meets */
    int32_t side;
} Row;

typedef struct {
    Row row[ROWS_MAX];
    int32_t count;
    float looks_m; /* what is farther off is left out, whatever its speed */
} Rows;

static Vec3 turned_by(const SteelFighter *f, Vec3 torque) { /* the inverse of its inertia */
    const Vec3 along = vec3_scale(f->pose.axes.fwd, vec3_dot(f->pose.axes.fwd, torque));
    return vec3_add(vec3_scale(vec3_sub(torque, along), 1 / f->turn_kgm2),
                    vec3_scale(along, 1 / f->roll_kgm2));
}

static Vec3 speed_at(const SteelFighter *f, Vec3 r) {
    return vec3_add(f->vel_mps, vec3_cross(f->spin_radps, r));
}

static float inverse_at(const SteelFighter *f, Vec3 r, Vec3 n) {
    return 1 / f->kg + vec3_dot(n, vec3_cross(turned_by(f, vec3_cross(r, n)), r));
}

static void push(SteelFighter *f, Vec3 r, Vec3 impulse) {
    f->vel_mps = vec3_add(f->vel_mps, vec3_scale(impulse, 1 / f->kg));
    f->spin_radps = vec3_add(f->spin_radps, turned_by(f, vec3_cross(r, impulse)));
}

static Vec3 row_speed(const SteelFighter all[], const Row *row) {
    const Vec3 a = speed_at(&all[row->a], row->ra);
    return vec3_sub(a, row->b < 0 ? row->other_mps : speed_at(&all[row->b], row->rb));
}

static void row_push(SteelFighter all[], const Row *row, Vec3 impulse) {
    push(&all[row->a], row->ra, impulse);
    if (row->b >= 0) {
        push(&all[row->b], row->rb, vec3_scale(impulse, -1));
    }
}

static Row *new_row(Rows *rows, const SteelFighter all[], const Row *row) {
    if (rows->count == ROWS_MAX) {
        return NULL;
    }
    Row *made = &rows->row[rows->count++];
    *made = *row;
    made->inverse_kg = inverse_at(&all[row->a], row->ra, row->n);
    if (row->b >= 0) {
        made->inverse_kg += inverse_at(&all[row->b], row->rb, row->n);
    }
    return made;
}

/* They may near each other by what is between them, no more; what is too deep comes out. */
static float least_speed(float gap_m, float dt_s) {
    if (gap_m > 0) {
        return -gap_m / dt_s;
    }
    return fminf(fmaxf(-gap_m - LETS_M, 0) * 0.25f / dt_s, FASTEST_MENDS_MPS);
}

static void meet(Rows *rows, const SteelFighter all[], int32_t a, int32_t b, bool is_blade,
                 const BladeGap *gap, FightMeets with, BodySolid part, float dt_s) {
    const Vec3 ra = vec3_sub(gap->at, all[a].pose.guard), rb = vec3_sub(gap->at, all[b].pose.guard);
    const Vec3 other_mps = is_blade ? speed_at(&all[b], rb) : gap->other_mps;
    const float nears_mps = -vec3_dot(vec3_sub(speed_at(&all[a], ra), other_mps), gap->normal);
    if (gap->gap_m > fminf(NEAR_M + fmaxf(nears_mps, 0) * dt_s, rows->looks_m)) {
        return;
    }
    Row row = { .a = a,
                .b = is_blade ? b : -1,
                .n = gap->normal,
                .ra = ra,
                .rb = rb,
                .other_mps = gap->other_mps,
                .least_mps = least_speed(gap->gap_m, dt_s),
                .slips = with == MEETS_STEEL && (all[a].is_hers || all[b].is_hers) ? BITES_HERS
                         : with == MEETS_STEEL                                     ? SLIPS_STEEL
                         : with == MEETS_BODY                                      ? SLIPS_BODY
                                                                                   : SLIPS_STRAW,
                .event = { .with = with,
                           .who = a,
                           .whom = b,
                           .at = gap->at,
                           .normal = gap->normal,
                           .along = { gap->along, gap->over },
                           .part = part } };
    if (is_blade && !all[a].is_hers && !all[b].is_hers && nears_mps > BOUNCES_FROM_MPS &&
        gap->gap_m < nears_mps * dt_s) {
        row.least_mps = fmaxf(row.least_mps, BOUNCES * nears_mps);
    }
    new_row(rows, all, &row);
}

static bool is_own_solid(int32_t part) {
    return part < SOLID_ARM || part >= SOLID_THIGH;
}

/* no point of his blade is faster, against what lies still */
static float fastest_mps(const SteelFighter *f) {
    return vec3_len(f->vel_mps) + FARTHEST * f->long_m * vec3_len(f->spin_radps);
}

/* From farther away it cannot meet in this part of a step (meet). */
static float nears_m(const Rows *rows, float blade_mps, float other_mps, float dt_s) {
    return fminf(NEAR_M + (blade_mps + other_mps) * dt_s, rows->looks_m);
}

static float gap_of_blades(const BladeShape *a, const BladeShape *b);
static float gap_to_part(const BladeShape *blade, const Rounded *part);
static void meet_blade(Rows *rows, const SteelFighter all[], const BladeShape blade[], int32_t i,
                       int32_t k, float dt_s);
static void meet_body(Rows *rows, const SteelFighter all[], const BladeShape *blade, int32_t i,
                      int32_t k, float dt_s);
static void meet_ground(Rows *rows, const SteelFighter all[], const BladeShape *blade, int32_t i,
                        float dt_s);

static void find_meetings(Rows *rows, const SteelFighter all[], int32_t count, float dt_s) {
    BladeShape blade[BLADES_MAX];
    for (int32_t i = 0; i < count; i++) {
        blade[i] = blade_shape(&all[i].pose, all[i].long_m);
    }
    for (int32_t i = 0; i < count; i++) {
        if (all[i].is_loose) {
            continue;
        }
        for (int32_t k = i + 1; k < count; k++) {
            const float near_m = nears_m(rows, fastest_mps(&all[i]), fastest_mps(&all[k]), dt_s);
            if (!all[k].is_loose && !blade_misses_blade(&blade[i], &blade[k], near_m)) {
                meet_blade(rows, all, blade, i, k, dt_s);
            }
        }
        if (all[i].is_hers) {
            continue; /* bodies give way to it (fight_touch.c) */
        }
        for (int32_t k = 0; k < count; k++) {
            meet_body(rows, all, &blade[i], i, k, dt_s);
        }
        meet_ground(rows, all, &blade[i], i, dt_s);
    }
}

static void meet_blade(Rows *rows, const SteelFighter all[], const BladeShape blade[], int32_t i,
                       int32_t k, float dt_s) {
    for (int32_t p = 0; p < BLADE_PIECES * BLADE_PIECES; p++) {
        const BladeGap gap =
            blade_to_blade(&blade[i], p / BLADE_PIECES, &blade[k], p % BLADE_PIECES);
        meet(rows, all, i, k, true, &gap, MEETS_STEEL, 0, dt_s);
    }
}

static void meet_body(Rows *rows, const SteelFighter all[], const BladeShape *blade, int32_t i,
                      int32_t k, float dt_s) {
    const BodyShape *body = &all[k].body;
    const float blade_mps = fastest_mps(&all[i]);
    if (blade_misses_body(blade, body, nears_m(rows, blade_mps, body->fastest_mps, dt_s))) {
        return;
    }
    for (int32_t part = 0; part < SOLID_COUNT; part++) {
        const Rounded *solid = &body->part[part];
        const float part_mps = fmaxf(vec3_len(solid->a_mps), vec3_len(solid->b_mps));
        if ((i == k && !is_own_solid(part)) ||
            blade_misses(blade, solid->a, solid->b, solid->radius_m,
                         nears_m(rows, blade_mps, part_mps, dt_s))) {
            continue; /* his own hands hold it */
        }
        for (int32_t p = 0; p < BLADE_PIECES; p++) {
            const BladeGap gap = blade_to_part(blade, p, solid);
            meet(rows, all, i, k, false, &gap, MEETS_BODY, (BodySolid)part, dt_s);
        }
    }
    if (!blade_misses_hat(blade, body, nears_m(rows, blade_mps, vec3_len(body->hat_mps), dt_s))) {
        const BladeGap gap = blade_to_hat(blade, body);
        meet(rows, all, i, k, false, &gap, MEETS_WOOD, SOLID_HEAD, dt_s);
    }
}

/* with its guard and with its tip */
static void meet_ground(Rows *rows, const SteelFighter all[], const BladeShape *blade, int32_t i,
                        float dt_s) {
    for (int32_t p = 0; p <= BLADE_PIECES; p += BLADE_PIECES) {
        const Vec3 at = blade->at[p];
        const BladeGap gap = { .gap_m = at.z - all[i].ground_m - BLADE_HALF_HIGH_M,
                               .at = at,
                               .normal = { 0, 0, 1 },
                               .along = p ? all[i].long_m : 0 };
        meet(rows, all, i, i, false, &gap, MEETS_GROUND, 0, dt_s);
    }
}

static Vec3 fist_of(const SteelFighter *f, int32_t side) {
    return vec3_sub(f->pose.guard, vec3_scale(f->pose.axes.fwd, f->grip_m[side]));
}

/* A fist is never farther from its shoulder than the arm is long, nor nearer than it folds. */
static void find_reaches(Rows *rows, const SteelFighter all[], int32_t count, float dt_s) {
    for (int32_t i = 0; i < count; i++) {
        const SteelFighter *f = &all[i];
        for (int32_t side = 0; f->is_held && side < SIDE_COUNT; side++) {
            if (f->grip_m[side] < 0) {
                continue;
            }
            const Vec3 fist = fist_of(f, side), way = vec3_sub(fist, f->shoulder[side]);
            const float far_m = vec3_len(way);
            const Vec3 out = far_m > 1e-4f ? vec3_scale(way, 1 / far_m) : (Vec3){ 1, 0, 0 };
            Row row = { .a = i,
                        .b = -1,
                        .ra = vec3_sub(fist, f->pose.guard),
                        .other_mps = f->shoulder_mps[side],
                        .is_reach = true,
                        .side = side };
            const float spare_m = f->arm_most_m - far_m, folds_m = far_m - f->arm_least_m;
            if (spare_m < 0.06f) {
                row.n = vec3_scale(out, -1);
                row.least_mps = least_speed(spare_m, dt_s);
                new_row(rows, all, &row);
            }
            if (folds_m < 0.06f) {
                row.n = out;
                row.least_mps = least_speed(folds_m, dt_s);
                new_row(rows, all, &row);
            }
        }
    }
}

static void rub(SteelFighter all[], const Row *row);

static void solve(SteelFighter all[], Rows *rows) {
    bool goes_on = true; /* PERF: a round that changed nothing would be followed by its like */
    for (int32_t round = 0; goes_on && round < ROUNDS; round++) {
        goes_on = false;
        for (int32_t i = 0; i < rows->count; i++) {
            Row *row = &rows->row[i];
            const float lacks = row->least_mps - vec3_dot(row_speed(all, row), row->n);
            const float whole = fmaxf(row->impulse + lacks / row->inverse_kg, 0);
            if (whole != row->impulse) {
                row_push(all, row, vec3_scale(row->n, whole - row->impulse));
                row->impulse = whole;
                goes_on = true;
            }
            if (!row->is_reach && whole > 0 && row->slips > 0) {
                rub(all, row);
                goes_on = true;
            }
        }
    }
}

/* a share of it in each round: together about the friction of the whole blow */
static void rub(SteelFighter all[], const Row *row) {
    const Vec3 now = row_speed(all, row);
    const Vec3 aside = vec3_sub(now, vec3_scale(row->n, vec3_dot(now, row->n)));
    const float slides = vec3_len(aside);
    if (slides > 1e-4f) {
        const float stops = fminf(slides / row->inverse_kg, row->slips * row->impulse / ROUNDS);
        row_push(all, row, vec3_scale(aside, -stops / slides));
    }
}

static bool is_well(Rows *rows, const SteelFighter still[], int32_t count, float looks_m);

static void turn_pose(KatanaPose *pose, Vec3 rotation) {
    const Vec3 left = rotation_apply(rotation, pose->axes.left),
               up = rotation_apply(rotation, pose->axes.up);
    pose->axes = body_axes_from(left, up);
}

/* What is still too deep, or out of reach, is put right in place, without speed. */
static void mend(SteelFighter all[], int32_t count) {
    for (int32_t round = 0; round < MENDS; round++) {
        SteelFighter still[BLADES_MAX];
        for (int32_t i = 0; i < count; i++) {
            still[i] = all[i];
            still[i].vel_mps = still[i].spin_radps = (Vec3){ 0, 0, 0 };
            still[i].shoulder_mps[0] = still[i].shoulder_mps[1] = (Vec3){ 0, 0, 0 };
        }
        /* PERF: 19 of 20 times all is well. What is near is enough to know it, a thirtieth of what
         * the bodies' speeds bring in: in a second they go metres. */
        Rows rows;
        if (is_well(&rows, still, count, NEAR_M) || is_well(&rows, still, count, FLT_MAX)) {
            return;
        }
        solve(still, &rows);
        for (int32_t i = 0; i < count; i++) {
            all[i].pose.guard = vec3_add(all[i].pose.guard, still[i].vel_mps);
            turn_pose(&all[i].pose, still[i].spin_radps);
        }
    }
}

/* Leaves in `rows` what is to be mended: a `speed` for one second, metres. */
static bool is_well(Rows *rows, const SteelFighter still[], int32_t count, float looks_m) {
    rows->count = 0;
    rows->looks_m = looks_m;
    find_reaches(rows, still, count, 1);
    find_meetings(rows, still, count, 1);
    bool well = true;
    for (int32_t i = 0; i < rows->count; i++) {
        Row *row = &rows->row[i];
        row->other_mps = (Vec3){ 0, 0, 0 };
        row->least_mps = row->least_mps > 0 ? row->least_mps * 4 : row->least_mps;
        well = well && row->least_mps <= 0;
        row->slips = 0;
    }
    return well;
}

/* what the arms and the blows give to the bodies */
static void push_bodies(SteelFighter all[], const Rows *rows) {
    for (int32_t i = 0; i < rows->count; i++) {
        const Row *row = &rows->row[i];
        if (row->impulse <= 0 || row->b >= 0 || row->event.with == MEETS_GROUND) {
            continue;
        }
        SteelFighter *body = &all[row->is_reach ? row->a : row->event.whom];
        const Vec3 impulse = vec3_scale(row->n, -row->impulse);
        const Vec3 at = row->is_reach ? body->shoulder[row->side] : row->event.at;
        const Vec3 middle = body->body.part[SOLID_BREAST].a;
        const float all_ns = vec3_len(body->push_ns);
        body->push_height_m = (body->push_height_m * all_ns + at.z * row->impulse) /
                              fmaxf(all_ns + row->impulse, 1e-9f);
        body->push_ns = vec3_add(body->push_ns, impulse);
        body->turn_ns_m += vec3_cross(vec3_sub(at, middle), impulse).z;
    }
}

int32_t fight_event_same(const FightEvent events[], int32_t count, const FightEvent *event) {
    int32_t same = 0;
    while (same < count && !(events[same].with == event->with && events[same].who == event->who &&
                             events[same].whom == event->whom)) {
        same++;
    }
    return same;
}

/* one for each pair and step: the hardest place, all of the impulse */
static int32_t tell(const SteelFighter all[], const Rows *rows, FightEvent events[], int32_t count,
                    int32_t most) {
    for (int32_t i = 0; i < rows->count; i++) {
        const Row *row = &rows->row[i];
        if (row->is_reach || row->impulse <= 0) {
            continue;
        }
        const Vec3 speed = row_speed(all, row);
        FightEvent event = row->event;
        event.impulse_ns = row->impulse;
        event.slide_mps = vec3_len(vec3_sub(speed, vec3_scale(row->n, vec3_dot(speed, row->n))));
        const int32_t same = fight_event_same(events, count, &event);
        if (same == most) {
            continue;
        }
        if (same < count) {
            const float sum = events[same].impulse_ns + event.impulse_ns;
            if (event.impulse_ns > 0.5f * events[same].impulse_ns) {
                events[same] = event;
            }
            events[same].impulse_ns = sum;
        } else {
            events[count++] = event;
        }
    }
    return count;
}

int32_t fight_steel_part(SteelFighter all[], int32_t count, FightEvent events[],
                         int32_t event_count, int32_t events_max, float dt_s) {
    Rows rows;
    rows.count = 0;
    rows.looks_m = FLT_MAX;
    find_reaches(&rows, all, count, dt_s);
    find_meetings(&rows, all, count, dt_s);
    solve(all, &rows);
    for (int32_t i = 0; i < count; i++) { /* two fists on a hilt: it is not whirled about */
        const float fast = vec3_len(all[i].spin_radps);
        if (all[i].is_held && fast > HELD_RADPS) {
            all[i].spin_radps = vec3_scale(all[i].spin_radps, HELD_RADPS / fast);
        }
    }
    push_bodies(all, &rows);
    event_count = tell(all, &rows, events, event_count, events_max);
    for (int32_t i = 0; i < count; i++) {
        all[i].pose.guard = vec3_add(all[i].pose.guard, vec3_scale(all[i].vel_mps, dt_s));
        turn_pose(&all[i].pose, vec3_scale(all[i].spin_radps, dt_s));
    }
    mend(all, count);
    return event_count;
}

float fight_steel_depth(const SteelFighter all[], int32_t count, int32_t *who, int32_t *whom) {
    BladeShape blade[BLADES_MAX];
    for (int32_t i = 0; i < count; i++) {
        blade[i] = blade_shape(&all[i].pose, all[i].long_m);
    }
    float least_m = 0;
    *who = *whom = 0;
    for (int32_t i = 0; i < count; i++) {
        for (int32_t k = 0; !all[i].is_loose && k < count; k++) {
            float gap_m = 0;
            if (k > i && !all[k].is_loose) {
                gap_m = fminf(gap_m, gap_of_blades(&blade[i], &blade[k]));
            }
            /* hers against herself is up to whoever poses her */
            const bool is_near = !blade_misses_body(&blade[i], &all[k].body, 0);
            for (int32_t part = 0; is_near && part < SOLID_COUNT; part++) {
                if (i != k || (is_own_solid(part) && !all[i].is_hers)) {
                    gap_m = fminf(gap_m, gap_to_part(&blade[i], &all[k].body.part[part]));
                }
            }
            if (is_near && !blade_misses_hat(&blade[i], &all[k].body, 0)) {
                gap_m = fminf(gap_m, blade_to_hat(&blade[i], &all[k].body).gap_m);
            }
            if (gap_m < least_m) {
                least_m = gap_m;
                *who = i;
                *whom = k;
            }
        }
    }
    return -least_m;
}

/* below 0 so deep in each other; no other number means anything */
static float gap_of_blades(const BladeShape *a, const BladeShape *b) {
    float gap_m = 0;
    const bool is_near = !blade_misses_blade(a, b, 0);
    for (int32_t p = 0; is_near && p < BLADE_PIECES * BLADE_PIECES; p++) {
        gap_m = fminf(gap_m, blade_to_blade(a, p / BLADE_PIECES, b, p % BLADE_PIECES).gap_m);
    }
    return gap_m;
}

static float gap_to_part(const BladeShape *blade, const Rounded *part) {
    float gap_m = 0;
    const bool is_near = !blade_misses(blade, part->a, part->b, part->radius_m, 0);
    for (int32_t p = 0; is_near && p < BLADE_PIECES; p++) {
        gap_m = fminf(gap_m, blade_to_part(blade, p, part).gap_m);
    }
    return gap_m;
}

bool fight_steel_jumped(const SteelFighter was[], const SteelFighter now[], int32_t a, int32_t b) {
    const BladeShape a1 = blade_shape(&now[a].pose, now[a].long_m),
                     b1 = blade_shape(&now[b].pose, now[b].long_m);
    if (now[a].is_loose || now[b].is_loose || blade_misses_blade(&a1, &b1, JUMP_NEAR_M)) {
        return false;
    }
    const BladeShape a0 = blade_shape(&was[a].pose, was[a].long_m),
                     b0 = blade_shape(&was[b].pose, was[b].long_m);
    for (int32_t p = 0; p < BLADE_PIECES * BLADE_PIECES; p++) {
        const BladeGap before = blade_to_blade(&a0, p / BLADE_PIECES, &b0, p % BLADE_PIECES),
                       after = blade_to_blade(&a1, p / BLADE_PIECES, &b1, p % BLADE_PIECES);
        if (before.is_inside && after.is_inside && before.apart_m < JUMP_NEAR_M &&
            after.apart_m < JUMP_NEAR_M && vec3_dot(before.normal, after.normal) < 0) {
            return true;
        }
    }
    return false;
}
