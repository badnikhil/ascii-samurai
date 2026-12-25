/* hero_katana: her sword as it is seen: a slim curved blade with a ridge, the guard, the hilt with
 * its wrapping, and the lacquered sheath with its cord. */
#ifndef HERO_KATANA_H
#define HERO_KATANA_H
#include "hero_body.h"
#include "hero_form.h"
#include "hero_sword.h"
#include "thrown_katana.h"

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
/* sheathed, `laid` where one put it down */
KatanaPlace hero_katana_laid(const KatanaPose *laid);
/* How far `at` has to go along `out` (unit) to lie that much beyond the sheath and what sticks in
 * it; 0 for what is there already and what is not near. */
float hero_katana_clear_m(const KatanaPlace *katana, Vec3 at, Vec3 out, float room_m);
/* the same for many points at once */
void hero_katana_clear_all(const KatanaPlace *katana, const Vec3 *at, int32_t count, Vec3 out,
                           float room_m, float *out_way_m);
/* Cloth does not go through the sword she wears: it is moved along `out` to that side of it. A
 * tenth of the way is left, so that what lay deeper still does. */
void hero_katana_lay_by(const KatanaPlace *katana, Vec3 out, Vec2 room, Vec3 *points,
                        int32_t count);
/* The sheath lies on her hakama and on the ends of the sash: down and in towards her. */
Vec3 hero_katana_under(const BodyAxes *hips);
void hero_katana_put(FormFitting *fit, const KatanaPlace *katana);
/* another one, without a sheath, cut and put on after hers; NULL or nowhere: out of sight at
 * `hidden` */
void hero_katana_cut_thrown(void);
void hero_katana_put_thrown(FormFitting *fit, const ThrownKatana *thrown, Vec3 hidden, float alpha);
#endif
