/* thrown_katana: a katana on its way through the air, thrown at somebody: a stiff body with its own
 * weight that falls and turns as it flies. Who catches it moves it from then on (hero_sit.h). */
#ifndef THROWN_KATANA_H
#define THROWN_KATANA_H
#include <stdbool.h>
#include <stdint.h>

#include "skeleton.h"
#include "vec.h"

typedef enum {
    KATANA_NOWHERE,
    KATANA_FLIES,
    KATANA_HELD,   /* by whatever holds it */
    KATANA_GRIPPED /* by its hilt, in her right hand */
} KatanaState;

typedef struct { /* axes.fwd from the guard to the tip, axes.up out of the edge */
    Vec3 guard;
    BodyAxes axes;
} KatanaPose;

typedef struct {
    KatanaState state;
    KatanaPose pose, prev; /* prev: a step ago */
    Vec3 balance;          /* its centre of mass */
    Vec3 vel_mps;          /* of that */
    Vec3 spin_radps;       /* rotation.h, the same all the way: air does nothing to steel */
} ThrownKatana;

typedef struct {
    KatanaPose hits; /* its pose as it arrives */
    float speed_mps; /* and how fast it goes then, along its own blade */
    float flight_s;  /* it leaves the hand so long before */
    Vec3 spin_radps;
} KatanaThrow;

void katana_throw(ThrownKatana *katana, const KatanaThrow *how);
void katana_step(ThrownKatana *katana, float dt_s);
/* somebody holds it there */
void katana_hold(ThrownKatana *katana, const KatanaPose *pose);
KatanaPose katana_at(const ThrownKatana *katana, float alpha);
Vec3 katana_tip(const KatanaPose *pose);
/* its middle line over the straight one from guard to tip, `along_m` from the guard */
float katana_curve_m(float along_m);
uint32_t katana_hash(const ThrownKatana *katana);
#endif
