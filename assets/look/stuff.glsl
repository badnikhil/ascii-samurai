// what she and things are made of; the numbers are hero_body.h's BodyStuff, then the face, wood, stone
const int SKIN = 0, SHIRT = 1, SLEEVE = 2, LEGGINGS = 3, SHOE = 4, HAIR = 5, TAIL = 6, SASH = 7;
const int SHEATH = 8, HILT = 9, COLLAR = 10, HAKAMA = 11, GUARD = 12, BLADE = 13, FACE = 14;
const int WOOD = 15, STONE = 16;
const vec3 STUFF[17] = vec3[](
    vec3(240, 188, 156), vec3(222, 214, 199), vec3(222, 214, 199), vec3(32, 36, 86),
    vec3(128, 92, 72), vec3(50, 38, 50), vec3(50, 38, 50), vec3(236, 40, 44), vec3(120, 24, 34),
    vec3(92, 96, 128), vec3(236, 40, 44), vec3(74, 86, 176), vec3(224, 176, 84),
    vec3(226, 240, 255), vec3(240, 188, 156), vec3(150, 112, 74), vec3(142, 142, 150));
vec3 linear(vec3 srgb) { return pow(srgb / 255.0, vec3(2.2)); }

// Her face, painted in metres from the middle of the skull: x to her left, y up. hero_head.h spreads
// a square of this side over it. Returns the colour, a = how much of it lies on the skin.
const float FACE_SQUARE_M = 0.24;
vec4 over(vec4 under, vec3 colour, float cover) {
    float a = cover + under.a * (1.0 - cover);
    return vec4((colour * cover + under.rgb * under.a * (1.0 - cover)) / max(a, 1e-4), a);
}
vec4 face_paint(vec2 place) {
    vec2 at = vec2(place.x - 0.5, 0.5 - place.y) * FACE_SQUARE_M;
    float soft = clamp(fwidth(at.x), 0.0004, 0.0016);
    if (abs(at.x) > 0.066 || at.y > 0.040 || at.y < -0.090) return vec4(0.0);
    const vec3 LASH = vec3(0.012, 0.008, 0.012), CREASE = vec3(0.36, 0.13, 0.08);
    vec2 side = vec2(abs(at.x), at.y);
    vec4 paint = vec4(0.0);
    // a warm shade on the cheeks, beside the nose and round the eyes
    vec2 cheek = (side - vec2(0.039, -0.031)) / vec2(0.017, 0.013);
    paint = over(paint, vec3(0.86, 0.27, 0.20), 0.34 * exp(-dot(cheek, cheek)));
    vec2 lid = (side - vec2(0.032, 0.007)) / vec2(0.019, 0.008);
    paint = over(paint, vec3(0.52, 0.20, 0.14), 0.32 * exp(-dot(lid, lid)));
    vec2 flank = (side - vec2(0.0095, -0.032)) / vec2(0.0035, 0.012);
    paint = over(paint, vec3(0.50, 0.21, 0.13), 0.12 * exp(-dot(flank, flank)));
    // the eyes: almonds, the outer corner a little higher
    vec2 eye_at = side - vec2(0.0310, -0.0020);
    float u = eye_at.x / 0.0180, arch = max(1.0 - u * u, 0.0);
    float y = eye_at.y - 0.0022 * u;
    float top = 0.0092 * pow(arch, 0.62), foot = -0.0054 * pow(arch, 0.8);
    float open = smoothstep(-soft, soft, top - y) * smoothstep(-soft, soft, y - foot) * step(abs(u), 1.0);
    paint = over(paint, vec3(0.86, 0.87, 0.90) * mix(1.0, 0.55, smoothstep(top - 0.005, top, y)), open);
    float from_iris = length(eye_at - vec2(-0.0004, 0.0012));
    vec3 iris = mix(vec3(0.17, 0.065, 0.03), vec3(0.03, 0.014, 0.012), smoothstep(0.0068, 0.0030, from_iris));
    iris = mix(iris, LASH, smoothstep(0.0058, 0.0072, from_iris));
    paint = over(paint, iris, open * smoothstep(0.0076 + soft, 0.0076 - soft, from_iris));
    vec2 spark = at - vec2(at.x < 0.0 ? -0.0310 : 0.0310, 0.0) - vec2(0.0024, 0.0026);
    paint = over(paint, vec3(1.0), open * smoothstep(0.0019 + soft, 0.0019 - soft, length(spark)));
    // lashes: thicker outwards, drawn out past the corner
    float reach = clamp((u + 1.0) / 2.22, 0.0, 1.0);
    float line = 0.0012 + 0.0022 * reach * smoothstep(1.24, 0.95, u);
    float lash_at = u > 0.86 ? 0.0092 * pow(0.26, 0.62) - (u - 0.86) * 0.0022 : top;
    float lash = smoothstep(line + soft, line - soft, abs(y - lash_at - line * 0.4)) * step(-1.03, u) * smoothstep(1.24, 1.16, u);
    paint = over(paint, LASH, lash);
    paint = over(paint, CREASE, 0.55 * smoothstep(0.0007 + soft, 0.0, abs(y - foot)) * step(abs(u), 0.95));
    paint = over(paint, CREASE, 0.50 * smoothstep(0.0006 + soft, 0.0, abs(y - top - 0.0052)) * step(abs(u - 0.05), 0.88));
    // brows: they rise outwards and fall at the end
    float w = (side.x - 0.0125) / 0.0375;
    float brow_y = 0.0182 + 0.0062 * sin(clamp(w, 0.0, 1.0) * 2.2) - 0.0030 * w * w;
    float brow = 0.0021 * smoothstep(-0.04, 0.16, w) * mix(1.0, 0.30, smoothstep(0.45, 1.0, w));
    paint = over(paint, vec3(0.045, 0.026, 0.026), 0.90 * smoothstep(brow + soft, brow - soft, abs(side.y - brow_y)) * step(0.0, w) * step(w, 1.0));
    // nostrils and the shade under the nose
    vec2 nostril = (side - vec2(0.0054, -0.0440)) / vec2(0.0030, 0.0013);
    paint = over(paint, vec3(0.23, 0.06, 0.04), 0.75 * smoothstep(1.3, 0.5, length(nostril)));
    // the mouth: a bow above, fuller below
    float m = side.x / 0.0205, corner = max(1.0 - m * m, 0.0);
    float between = -0.0617 + 0.0021 * m * m - 0.0007 * exp(-pow(side.x / 0.004, 2.0));
    float upper = between + 0.0066 * pow(corner, 0.75) - 0.0014 * exp(-pow(side.x / 0.0036, 2.0));
    float lower = between - 0.0082 * pow(corner, 0.62);
    float lips = smoothstep(-soft, soft, upper - at.y) * smoothstep(-soft, soft, at.y - lower) * step(m, 1.0);
    vec3 red = at.y > between ? vec3(0.50, 0.055, 0.065) : vec3(0.68, 0.105, 0.110);
    red += 0.20 * exp(-pow(length((at - vec2(0.0, -0.0667)) / vec2(0.0075, 0.0014)), 2.0));
    paint = over(paint, red, 0.92 * lips);
    paint = over(paint, vec3(0.16, 0.015, 0.02), 0.85 * smoothstep(0.0006 + soft, 0.0, abs(at.y - between)) * smoothstep(1.04, 0.96, m));
    return paint;
}
// for things that lie so close to the cloth that it would swallow them
float nearer_m(int stuff) { return 0.0; }
const float NEAR_M = 0.15; // orbit.h

// How open a place on the hakama is: dark in the depth of its pleats. The same pleats as PLEATS in
// hero_drape.c: five in front, two behind.
float pleat_open(float turn_deg) {
    const float STEEP = 0.13;
    float from_front = turn_deg > 180.0 ? turn_deg - 360.0 : turn_deg;
    float out_ = abs(from_front), t = -1.0;
    if (out_ < 12.0) return 1.0 - smoothstep(0.62, 1.0, out_ / 12.0);
    if (out_ < 60.0) t = fract((out_ - 12.0) / 24.0);
    if (out_ > 150.0) t = (180.0 - out_) / 30.0;
    if (t < 0.0) return 0.62;
    return t < 1.0 - STEEP ? t / (1.0 - STEEP) : (1.0 - t) / STEEP;
}
float fold_open(int stuff, vec2 place) {
    if (stuff == SLEEVE && place.y > 1.0) return 0.45; // the lining
    if (stuff != HAKAMA) return 1.0;
    if (place.y > 1.0) return 0.25;
    return mix(1.0, 0.30 + 0.95 * pleat_open(place.x * 360.0), smoothstep(0.02, 0.35, place.y));
}
// The wrapping of the hilt: bands that cross, and between them diamonds of white ray skin.
vec3 hilt_colour(vec2 place) {
    vec2 at = vec2(place.x * 4.0, place.y * 11.0);
    float cross_ = min(abs(fract(at.x + at.y) - 0.5), abs(fract(at.x - at.y) - 0.5));
    return linear(mix(vec3(214, 206, 190), STUFF[HILT], smoothstep(0.30, 0.20, cross_)));
}
vec3 stuff_colour(int stuff, vec2 place) {
    vec3 colour = linear(STUFF[stuff]);
    if (stuff == FACE) {
        vec4 paint = face_paint(place);
        colour = mix(colour, paint.rgb, paint.a);
    }
    if (stuff == HILT) colour = hilt_colour(place);
    if (stuff == SHEATH) colour *= 1.4;
    if (stuff == HAKAMA && place.y > 0.955) colour = linear(vec3(196, 164, 92)); // a border
    if (stuff == SLEEVE && place.y > 0.945) colour = linear(vec3(236, 40, 44));
    // the inner collar is red, the outer one of the cloth of the robe, with a seam along its edge
    if (stuff == COLLAR && place.x > 1.0)
        colour = linear(STUFF[SHIRT]) * (place.x > 1.85 ? 0.30 : 0.82);
    return colour;
}
