/* banner_fire: which banners of the village burn, for whoever minds fire (flames.h). The burning
 * cloth itself is the picture's alone (hanging_burn.h); here the flames below a banner set it on
 * fire by the same rule, and it burns for about as long. */
#ifndef BANNER_FIRE_H
#define BANNER_FIRE_H
#include "flames.h"
#include "village.h"

typedef struct BannerFires {
    float heat_s[VILLAGE_HANGINGS_MAX]; /* so long flames have been at its lower end */
    float left_s[VILLAGE_HANGINGS_MAX]; /* until it is burnt; 0: it does not burn */
    bool is_burnt[VILLAGE_HANGINGS_MAX];
    Vec2 at_m[VILLAGE_HANGINGS_MAX]; /* where the burning ones stand */
    int32_t burning;
} BannerFires;

typedef struct { /* borrowed */
    const Village *village;
    const Terrain *terrain;
    Flames flames;
} BannerFireAround;

/* an arrow that burns flies by that way: the cloth it goes through catches */
void banner_fires_shot(BannerFires *fires, const BannerFireAround *around, Vec3 from, Vec3 to);
void banner_fires_step(BannerFires *fires, const BannerFireAround *around, float dt_s);
#endif
