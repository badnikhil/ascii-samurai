/* quality: watches how long a picture takes and says how much work each group of effects may do, so
 * that there is a new picture every time the screen shows one. 1 is all of it. When time gets short
 * the groups go down one after the other, what is missed least first (ORDER in quality.c), the
 * faster the longer pictures take. Then they come back slowly in the opposite order. It goes by the
 * slow pictures, not by the mean, and is told beforehand of what the game itself begins
 * (quality_expect). For the picture only: the simulation must never read it.
 *
 * An effect reads its group each picture: look->quality.of[QUALITY_BLUR] in C,
 * quality[QUALITY_BLUR] in a shader. At 0 it does the least that still looks right: it is never
 * gone, and between 0 and 1 it changes bit by bit. So a pass draws into a part of its texture
 * (glViewport) rather than making a new one, and what is left out one by one shrinks before it
 * goes. */
#ifndef QUALITY_H
#define QUALITY_H

/* #defines, for the shaders get them too */
#define QUALITY_BLUR 0   /* how fine the soft passes are: glow, haze, light in the air, blur */
#define QUALITY_TRACED 1 /* steps and size of what follows rays: reflections, contact shadows */
#define QUALITY_FAR 2    /* what is far off: grass, trees, their letters */
#define QUALITY_SMALL 3  /* how many of the small things that fly: sparks, seeds, dust, drops */
#define QUALITY_GROUPS 4 /* as many as a vec4 has */

typedef struct {
    float of[QUALITY_GROUPS]; /* 0..1: what the effects read */
    float saved;              /* 0: nothing, QUALITY_GROUPS: all groups are at 0 */
    float work_ms;            /* what one of the slow pictures takes: mean_ms and some spread_ms */
    float mean_ms, spread_ms; /* smoothed; the second: how far each lies from the one before */
    float last_ms;
    float calm_s;             /* so long there has been room */
    float patience_s;         /* and so long there must be before a group comes back */
    float spent;              /* groups, since it saved last */
    float since_s;            /* it began to watch */
} Quality;

/* QUALITY_BLUR goes down in two halves, each from 1 to 0: first what is hardly missed (steps of the
 * mist, the soft shade in corners and along shadows), then what she is seen through (depth of
 * field, motion blur). */
static inline float quality_first_half(float level) {
    return level > 0.5f ? 2 * level - 1 : 0;
}

static inline float quality_second_half(float level) {
    return level < 0.5f ? 2 * level : 1;
}

void quality_init(Quality *q);              /* everything at 1 */
void quality_hold(Quality *q, float level); /* all groups at it: to look at, and for measuring */
/* After each picture: how long the slower of card and processor worked on it, and the time since
 * the last one. budget_ms: as long as the screen shows a picture. */
void quality_watch(Quality *q, float work_ms, float budget_ms, float elapsed_s);
/* Before a picture that takes about so much longer than the last: what does not fit is saved at
 * once, not after some slow pictures. */
void quality_expect(Quality *q, float more_ms, float budget_ms);
#endif
