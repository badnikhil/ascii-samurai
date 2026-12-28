/* glide: one axis of a hand, a foot or an angle on its way of least jerk, the way limbs move by
 * nature (Flash and Hogan 1985). */
#ifndef GLIDE_H
#define GLIDE_H

typedef struct {
    float at, vel, acc;
} Glide;

/* the polynomial of the fifth degree that meets position, speed and acceleration (0 at the end) at
 * times 0 and 1, at time s; speeds are per whole way, not per second */
static inline Glide glide_axis(Glide from, float to, float to_vel, float s) {
    const float way = to - from.at - from.vel - 0.5f * from.acc;
    const float gain = to_vel - from.vel - from.acc;
    const float c3 = 10 * way - 4 * gain - 0.5f * from.acc;
    const float c4 = -15 * way + 7 * gain + from.acc;
    const float c5 = 6 * way - 3 * gain - 0.5f * from.acc;
    return (Glide){
        from.at + s * (from.vel + s * (0.5f * from.acc + s * (c3 + s * (c4 + s * c5)))),
        from.vel + s * (from.acc + s * (3 * c3 + s * (4 * c4 + s * 5 * c5))),
        from.acc + s * (6 * c3 + s * (12 * c4 + s * 20 * c5)),
    };
}

/* One step of dt_s on the way to rest at `to`, in_s from now; asked anew in every step. Here speeds
 * are per second. */
static inline void glide_on(Glide *axis, float to, float in_s, float dt_s) {
    if (in_s <= dt_s) {
        *axis = (Glide){ to, 0, 0 };
        return;
    }
    const Glide from = { axis->at, axis->vel * in_s, axis->acc * in_s * in_s };
    const Glide next = glide_axis(from, to, 0, dt_s / in_s);
    *axis = (Glide){ next.at, next.vel / in_s, next.acc / (in_s * in_s) };
}
#endif
