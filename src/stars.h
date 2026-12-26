/* stars: every star the naked eye can see, the glow of the Milky Way as a dust of specks, and now
 * and then a meteor. The sky is invented from the seed but has the counts, the colours and the
 * crowding towards the Milky Way of the real one. It never changes after stars_init: the clock
 * turns it about the pole with the sun and the moon, and the light of the sky decides which stars
 * show. */
#ifndef STARS_H
#define STARS_H
#include <stdint.h>

#include "clock.h"
#include "grid.h"
#include "sky_light.h"
#include "view.h"

#define STARS_NAKED_EYE 8768 /* to magnitude 6.5, over the whole sphere */
#define STARS_SPECKS 3000    /* the Milky Way */
#define STARS_TOTAL (STARS_NAKED_EYE + STARS_SPECKS)

/* The naked-eye stars, brightest first, then the specks, brightest first. x points to the March
 * equinox, y to right ascension 6 h, z to the north pole of the sky. */
typedef struct {
    float x[STARS_TOTAL], y[STARS_TOTAL], z[STARS_TOTAL]; /* unit vectors */
    float magnitude[STARS_TOTAL];
    Cell look[STARS_TOTAL]; /* glyph, and colour at full brightness */
    uint32_t seed;          /* of the twinkling and the meteors */
} Stars;

typedef struct { /* rows of the turn from the axes of Stars to x east, y north, z up */
    float east[3], north[3], up[3];
} SkyTurn;
#define METEOR_TAIL 0.4f /* of its path, behind the head */
typedef struct {
    Vec3 from, to; /* where its path begins and ends */
    float head; /* how far along the path it is: 0 to 1; its tail follows until 1 + METEOR_TAIL */
} Meteor;

typedef struct { /* what an instant means for the stars */
    double sidereal_angle_rad;
    double real_s; /* real seconds: air and meteors do not run with the calendar */
    float limiting_magnitude;
} StarTime;

void stars_init(Stars *stars, uint32_t seed);
StarTime star_time_at(const SimClock *clock, const SkyLight *light);
/* the magnitude of the faintest star to be seen overhead: 6.3 without a moon, 4.0 under a full one
 */
float stars_limiting_magnitude(float sky_lux);
SkyTurn stars_turn_at(double sidereal_angle_rad);
/* the one of this span of real seconds; mostly it is not on its way: see `head` */
Meteor stars_meteor_at(const Stars *stars, double real_s);
void stars_draw_side(const Stars *stars, StarTime time, const ViewFrame *frame, ViewOut *out);
#endif
