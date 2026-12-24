/* hero_katana: her sword as it is seen: a slim curved blade with a ridge, the guard, the hilt with
 * its wrapping, and the lacquered sheath with its cord. */
#ifndef HERO_KATANA_H
#define HERO_KATANA_H
#include "hero_body.h"
#include "hero_form.h"
#include "hero_sword.h"

void hero_katana_cut(void);

/* Where the sword is drawn. In its sheath and with her hands off it, it is worn a little higher and
 * nearer to her than the simulation has it, through the sash; it goes back as a hand comes. */
typedef struct {
    FormFrame held, worn; /* the sword, the sheath: ahead along the blade, up out of the edge */
    bool is_in;
} KatanaPlace;
KatanaPlace hero_katana_at(const HeroSword *sword, const BodyPose *pose, float alpha);
/* at rest, in the frame of the standing figure's pelvis */
KatanaPlace hero_katana_rest(void);
/* How far `at` has to go along `out` (unit) to lie that much beyond the sheath and what sticks in
 * it; 0 for what is there already and what is not near. */
float hero_katana_clear_m(const KatanaPlace *katana, Vec3 at, Vec3 out, float room_m);
void hero_katana_put(FormFitting *fit, const KatanaPlace *katana);
#endif
