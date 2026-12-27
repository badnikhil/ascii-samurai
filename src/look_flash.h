/* look_flash: her flash step as the 3D picture shows it: she hangs along her way as she was there,
 * drawn in letters of the light of her eyes, streaks of light run through her, and a ring opens on
 * the ground where she left and where she landed. All of it are letters of look_blow. */
#ifndef LOOK_FLASH_H
#define LOOK_FLASH_H
#include "flash_step.h"
#include "look_blow.h"
#include "mat4.h"
#include "solid_mesh.h"

#define FLASH_LETTERS 5000

struct LookScene;
struct Sim;

typedef struct {
    SolidMesh body; /* owned: room to put one image of her together */
    uint32_t made;  /* FlashStep.count of the letters */
    int32_t images_made, letter_count;
    BlowLetter letters[FLASH_LETTERS]; /* of the images, places in the world */
    uint8_t image[FLASH_LETTERS];      /* and which one each belongs to */
    Vec4 from, to;                     /* for the shaders: see flash_from in common.glsl */
} LookFlash;

/* In look_scene_collect. */
void look_flash_light(struct LookScene *look, const struct Sim *sim);
/* From look_blow_collect. */
void look_flash_add(struct LookScene *look, const struct Sim *sim);
#endif
