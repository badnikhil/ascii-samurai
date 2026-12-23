/* rgbf: a colour of light, linear in intensity (not a display value), any size. Colours that
 * only say a hue are scaled to luminance 1, so that lux times colour keeps the lux. */
#ifndef RGBF_H
#define RGBF_H

typedef struct {
    float r, g, b;
} Rgbf;

static inline Rgbf rgbf_scaled(Rgbf c, float k) {
    return (Rgbf){ c.r * k, c.g * k, c.b * k };
}

static inline Rgbf rgbf_add(Rgbf a, Rgbf b) {
    return (Rgbf){ a.r + b.r, a.g + b.g, a.b + b.b };
}

static inline Rgbf rgbf_mixed(Rgbf a, Rgbf b, float share_of_b) {
    return rgbf_add(rgbf_scaled(a, 1 - share_of_b), rgbf_scaled(b, share_of_b));
}

/* what the eye calls brightness, by day: the luminance weights of the sRGB primaries */
static inline float rgbf_luminance(Rgbf c) {
    return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b;
}

/* the same hue at luminance 1; c must not be black */
static inline Rgbf rgbf_hue(Rgbf c) {
    return rgbf_scaled(c, 1.0f / rgbf_luminance(c));
}
#endif
