#include "quality.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include "vec.h"

#define BUSY 0.97f /* of the budget, by a slow picture: from here on it saves */
#define ROOM 0.86f /* below this it spends again; between the two nothing changes */
#define SPREADS 2.0f /* so far over the mean lies about one picture in fifty */
#define MEAN_S 0.06f
#define SPREAD_S 0.50f
#define SPIKE 1.5f         /* budgets: a single picture counts for no more */
#define SAVES_PER_S 100.0f /* groups, for each budget that the work is over */
#define SAVES_MOST 8.0f    /* groups a second: one fades in an eighth of a second */
#define SAVES_LEAST 0.5f   /* and when it is hardly over: slow pictures would go on for seconds */
#define SPENDS_PER_S 0.25f /* so slowly that nobody sees it */
#define CALM_S 1.5f        /* and only after so long with room, */
#define CALM_MOST_S 24.0f  /* twice as long each time that it was too much: nothing may flicker */
#define SPENT_WELL 0.5f    /* groups that came back and could stay */
#define STARTS_S 0.5f
#define GROUP_SAVES_MS 1.0f /* about */
#define LONGEST_S 0.1f /* a halt of the program is no reason for a leap */

/* what goes down first: the soft half of QUALITY_BLUR (quality_first_half), then its other half */
static const struct {
    int32_t group;
    float share;
} ORDER[] = { { QUALITY_BLUR, 0.5f },
              { QUALITY_TRACED, 1 },
              { QUALITY_BLUR, 0.5f },
              { QUALITY_FAR, 1 },
              { QUALITY_SMALL, 1 } };

static void set_all(Quality *q, float level);
static void note_work(Quality *q, float work_ms, float dt);
static void save(Quality *q, float over, float dt);
static void spend(Quality *q, float dt);
static void share_out(Quality *q);

void quality_init(Quality *q) {
    quality_hold(q, 1);
}

void quality_hold(Quality *q, float level) {
    *q = (Quality){ .saved = (1 - level) * QUALITY_GROUPS, .patience_s = CALM_S };
    set_all(q, level);
}

static void set_all(Quality *q, float level) {
    for (int i = 0; i < QUALITY_GROUPS; i++) {
        q->of[i] = level;
    }
}

void quality_expect(Quality *q, float more_ms, float budget_ms) {
    const float over_ms = q->work_ms + more_ms - BUSY * budget_ms;
    if (over_ms > 0) {
        q->saved = fminf(q->saved + over_ms / GROUP_SAVES_MS, QUALITY_GROUPS);
        share_out(q);
    }
}

void quality_watch(Quality *q, float work_ms, float budget_ms, float elapsed_s) {
    const float dt = fminf(elapsed_s, LONGEST_S);
    if (q->since_s < STARTS_S) { /* the drivers still set up */
        q->since_s += dt;
        return;
    }
    note_work(q, fminf(work_ms, SPIKE * budget_ms), dt);
    const float used = q->work_ms / budget_ms;
    q->calm_s = used < ROOM ? q->calm_s + dt : 0;
    if (used > BUSY) {
        save(q, used - BUSY, dt);
    } else if (q->calm_s > q->patience_s) {
        spend(q, dt);
    }
    share_out(q);
}

static void note_work(Quality *q, float work_ms, float dt) {
    if (q->mean_ms <= 0) {
        q->mean_ms = q->last_ms = work_ms;
    }
    q->mean_ms = lerpf(work_ms, q->mean_ms, expf(-dt / MEAN_S));
    /* from one to the next: when all of them get slower that is no spread */
    q->spread_ms = lerpf(fabsf(work_ms - q->last_ms), q->spread_ms, expf(-dt / SPREAD_S));
    q->last_ms = work_ms;
    q->work_ms = q->mean_ms + SPREADS * q->spread_ms;
}

static void save(Quality *q, float over, float dt) {
    if (q->spent > 0) {
        q->patience_s = fminf(2 * q->patience_s, CALM_MOST_S);
        q->spent = 0;
    }
    q->saved += clampf(SAVES_PER_S * over, SAVES_LEAST, SAVES_MOST) * dt;
    q->saved = fminf(q->saved, QUALITY_GROUPS);
}

static void spend(Quality *q, float dt) {
    const float back = fminf(SPENDS_PER_S * dt, q->saved);
    q->saved -= back;
    q->spent += back;
    if (q->spent > SPENT_WELL) {
        q->patience_s = CALM_S;
    }
}

static void share_out(Quality *q) {
    float left = q->saved;
    set_all(q, 1);
    for (size_t i = 0; i < sizeof ORDER / sizeof ORDER[0]; i++) {
        const float taken = clampf(left, 0, ORDER[i].share);
        q->of[ORDER[i].group] -= taken;
        left -= taken;
    }
}
