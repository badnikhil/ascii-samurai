/* flash_step: her flash step: from a dip of three steps of the simulation she is some three metres
 * further on in the next one. The way between is not left out: she runs all of it within that one
 * step (sim_flash.c), so walls hold her and stairs lift her as ever. What she was on that way is
 * kept here for the picture. */
#ifndef FLASH_STEP_H
#define FLASH_STEP_H
#include "fight_tale.h"
#include "hero_cloth.h"
#include "hero_gait.h"
#include "hero_sword.h"

#define FLASH_IMAGES 3
#define FLASH_GATHERS 3    /* steps from the key until she goes */
#define FLASH_FELT_S 1.8f  /* so long the air she tore stays restless */

typedef struct { /* she, somewhere on her way */
    HeroGait gait;
    HeroCloth outfit;
    HeroSword sword;
} FlashImage;

typedef struct {
    FlashPace pace;
    int32_t gathers; /* steps left until she goes; 0: she does not gather */
    uint32_t count;  /* so many flashes so far */
    float age_s;     /* since the last one, 0 in the step in which it happens */
    Vec3 from, to;   /* on the ground */
    TaleSign sign;   /* of this step, for the grass, the leaves and the dust */
    FlashImage image[FLASH_IMAGES]; /* the first where she set out */
    int32_t image_count;
} FlashStep;

static inline bool flash_is_felt(const FlashStep *flash) {
    return flash->count > 0 && flash->age_s < FLASH_FELT_S;
}
static inline bool flash_is_now(const FlashStep *flash) {
    return flash->count > 0 && flash->age_s == 0;
}
/* 0..1: how far she is bent for it: down before it, up again after it */
static inline float flash_crouch(const FlashStep *flash) {
    const float up_s = 0.22f;
    return flash->gathers > 0 ? (float)(FLASH_GATHERS + 1 - flash->gathers) / FLASH_GATHERS
           : flash->count > 0 ? fmaxf(1 - flash->age_s / up_s, 0)
                              : 0;
}
#endif
