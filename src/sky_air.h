/* sky_air: what the renderer draws behind and among the stars, all of it as linear light.
 *
 * light: the colours of the air, a coarse net that is blended in between, so that they change from
 * place to place and from minute to minute without a step. Its corners lie on the picture's left
 * and right edge, on its top and on the horizon.
 *
 * patches: small pictures that stand anywhere in the sky, to the pixel, and cover what is behind
 * them there, the stars and the later patches: the sun, the moon. Their cells are half as wide and
 * high as the sky grid's, one light each, 1 as bright as the screen goes. The light of the air in
 * front is added: by day the dark part of the moon is as blue as the sky. The horizon cuts them
 * off. Another thing that has to cover takes the next number. */
#ifndef SKY_AIR_H
#define SKY_AIR_H
#include <stdbool.h>
#include <stdint.h>

#include "rgbf.h"
#include "vec.h"

#define SKY_AIR_COLS 81 /* a net of 24 x 24 pixels at 1920 x 1080 */
#define SKY_AIR_ROWS 33

#define SKY_PATCHES 2 /* patch 0 is the nearest; side by side they have to fit into the net */
#define SKY_PATCH_SUN 0
#define SKY_PATCH_MOON 1
#define SKY_PATCH_COLS 20
#define SKY_PATCH_ROWS 10
#define SKY_PATCH_SCALE 2 /* cells to one of the sky grid, each way */

typedef struct {
    /* these three are one texture */
    Rgbf light[SKY_AIR_ROWS][SKY_AIR_COLS]; /* times GlrGrade.air; the top row first */
    /* patch i has the columns from i * SKY_PATCH_COLS on */
    Rgbf patches[SKY_PATCH_ROWS][SKY_AIR_COLS];
    /* Land on the horizon, from the left to the right edge: r and g are how far down the picture,
     * 0..1, it begins and ends. It hides what is behind it; r = g: none there. */
    Rgbf far_land[SKY_AIR_COLS];
    Vec2 patch_at[SKY_PATCHES]; /* top left corners, in their own cells from the picture's */
    float horizon;              /* how far down the picture, 0..1; 0: this view shows no sky */
    float grain; /* how much brighter than the air around them the sky's own glyphs are */
    bool sea;    /* below the horizon lies the sea; if not, the horizon's colour goes on */
} SkyAir;

#define SKY_PATCH_EMPTY ((Rgbf){ -1, -1, -1 }) /* a cell that covers nothing */
#endif
