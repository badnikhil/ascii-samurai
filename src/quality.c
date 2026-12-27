#include "quality.h"

#include <math.h>

#include "vec.h"

/* of the budget: from here on it saves; single pictures take a tenth longer than the mean */
#define BUSY 0.88f
#define ROOM 0.74f /* below this it spends again; between the two nothing changes */
#define SMOOTH_S 0.25f
#define SPIKE 2.0f         /* budgets: a single picture counts for no more */
#define SAVES_PER_S 1.5f   /* groups, when the work is over by FAR_OVER */
#define FAR_OVER 0.25f     /* of the budget */
#define SAVES_LEAST 0.35f  /* of that when it is hardly over: slow pictures would go on for many seconds */
#define SPENDS_PER_S 0.25f /* so slowly that nobody sees it */
#define CALM_S 1.5f        /* and only after so long with room */
#define STARTS_S 0.5f
#define LONGEST_S 0.1f /* a halt of the program is no reason for a leap */

static void share_out(Quality *q);

void quality_init(Quality *q) {
    quality_hold(q, 1);
}

void quality_hold(Quality *q, float level) {
    *q = (Quality){ .saved = (1 - level) * QUALITY_GROUPS };
    for (int i = 0; i < QUALITY_GROUPS; i++) {
        q->of[i] = level;
    }
}

void quality_watch(Quality *q, float work_ms, float budget_ms, float elapsed_s) {
    const float dt = fminf(elapsed_s, LONGEST_S);
    const float work = fminf(work_ms, SPIKE * budget_ms);
    if (q->since_s < STARTS_S) { /* the drivers still set up */
        q->since_s += dt;
        return;
    }
    q->work_ms = q->work_ms > 0 ? lerpf(work, q->work_ms, expf(-dt / SMOOTH_S)) : work;
    const float used = q->work_ms / budget_ms;
    q->calm_s = used < ROOM ? q->calm_s + dt : 0;
    if (used > BUSY) {
        q->saved += SAVES_PER_S * dt * clampf((used - BUSY) / FAR_OVER, SAVES_LEAST, 1);
    } else if (q->calm_s > CALM_S) {
        q->saved -= SPENDS_PER_S * dt;
    }
    q->saved = clampf(q->saved, 0, QUALITY_GROUPS);
    share_out(q);
}

static void share_out(Quality *q) {
    for (int i = 0; i < QUALITY_GROUPS; i++) {
        q->of[i] = 1 - clampf(q->saved - (float)i, 0, 1);
    }
}
