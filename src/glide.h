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
#endif
