#include "lantern_swing.h"

#include <math.h>

#include "clock.h"
#include "physics_constants.h"

/* As lane_house.c draws it: 0.32 m broad, 0.54 m tall. Drag coefficient of a short upright cylinder
 * 0.7 (Hoerner, Fluid-Dynamic Drag, 1965: 0.6 to 0.8 for a height of 1 to 2 breadths). */
#define BROAD_M 0.32f
#define TALL_M 0.54f
#define DRAG_AREA_M2 (0.7f * BROAD_M * TALL_M)
/* An estimate, no source: hoops and paper 0.35 kg, two wooden rings 0.40, an iron dish 0.30, oil
 * 0.15, hook and chain 0.20, and the air inside that swings along 0.05. */
#define MASS_KG 1.45f
/* its own turning about its middle, a hollow drum: r^2 / 2 + h^2 / 12 */
#define TURNS_M2 (BROAD_M * BROAD_M / 8 + TALL_M * TALL_M / 12)
#define CORD_RUBS_HZ 0.55f /* by eye: in still air a swing has died after some 7 of them */

/* Here the rim of its upper ring meets the eaves, 0.10 m below the hook: the rim is 0.09 m from the
 * middle line and 0.20 m below the hook. It bumps and comes back; how much of its speed is left is
 * by eye. */
#define EAVES_RAD 0.67f
#define BOUNCES 0.6f

static void stop_at_eaves(LanternSwing *swing) {
    const float lean = vec2_len(swing->lean);
    if (lean <= EAVES_RAD) {
        return;
    }
    const Vec2 out = vec2_scale(swing->lean, 1 / lean);
    const float against = fmaxf(vec2_dot(swing->speed, out), 0);
    swing->lean = vec2_scale(out, EAVES_RAD);
    swing->speed = vec2_sub(swing->speed, vec2_scale(out, (1 + BOUNCES) * against));
}

static float drag_n_per_mps(Vec2 air_mps) {
    return 0.5f * AIR_DENSITY_KGM3 * DRAG_AREA_M2 * vec2_len(air_mps);
}

LanternSwing lantern_swing_held(Vec2 air_mps) {
    const float mps = vec2_len(air_mps);
    if (mps < 1e-3f) {
        return (LanternSwing){ 0 };
    }
    const float pushed = drag_n_per_mps(air_mps) * mps / (MASS_KG * GRAVITY_MPS2);
    const float lean = fminf(atanf(pushed), EAVES_RAD);
    return (LanternSwing){ .lean = vec2_scale(air_mps, lean / mps) };
}

void lantern_swing_step(LanternSwing *swing, Vec2 air_mps, float cord_m) {
    const float lean = vec2_len(swing->lean);
    const float inertia = MASS_KG * (cord_m * cord_m + TURNS_M2);
    /* the air as the moving lantern meets it: so it slows a swing as well */
    const Vec2 meets = vec2_sub(air_mps, vec2_scale(swing->speed, cord_m));
    const float pushed = drag_n_per_mps(meets) * cord_m * cosf(lean) / inertia;
    const float falls_back = MASS_KG * GRAVITY_MPS2 * cord_m / inertia;
    const float bent = lean > 1e-4f ? sinf(lean) / lean : 1;
    const Vec2 faster = vec2_sub(vec2_scale(meets, pushed),
                                 vec2_add(vec2_scale(swing->lean, falls_back * bent),
                                          vec2_scale(swing->speed, CORD_RUBS_HZ)));
    swing->speed = vec2_add(swing->speed, vec2_scale(faster, SIM_DT_S));
    swing->lean = vec2_add(swing->lean, vec2_scale(swing->speed, SIM_DT_S));
    stop_at_eaves(swing);
}

/* as swing_way in lamps.glsl */
Vec3 lantern_swing_turned(Vec2 lean, Vec3 from) {
    const float far = vec2_len(lean);
    if (far < 1e-5f) {
        return from;
    }
    const Vec2 to = vec2_scale(lean, 1 / far);
    const float along = from.x * to.x + from.y * to.y, s = sinf(far), c = cosf(far);
    const float shift = along * (c - 1) - from.z * s;
    return (Vec3){ from.x + to.x * shift, from.y + to.y * shift, from.z * c + along * s };
}
