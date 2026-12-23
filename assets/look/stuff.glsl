// what she and things are made of; the numbers are hero_body.h's BodyStuff, then the face, wood, stone
const int SKIN = 0, SHIRT = 1, SLEEVE = 2, LEGGINGS = 3, SHOE = 4, HAIR = 5, TAIL = 6, SASH = 7;
const int SHEATH = 8, HILT = 9, COLLAR = 10, HAKAMA = 11, GUARD = 12, BLADE = 13; // 14 was her bare face
const int WOOD = 15, STONE = 16, MASK = 28, THROAT = 29, HOOD = 30, UNDER = 31; // from 15 to 27 it is a thing
bool is_thing(int stuff) { return stuff >= WOOD && stuff < MASK; }
const vec3 STUFF[17] = vec3[](
    vec3(240, 188, 156), vec3(222, 214, 199), vec3(222, 214, 199), vec3(32, 36, 86),
    vec3(128, 92, 72), vec3(50, 38, 50), vec3(50, 38, 50), vec3(236, 40, 44), vec3(120, 24, 34),
    vec3(92, 96, 128), vec3(236, 40, 44), vec3(74, 86, 176), vec3(224, 176, 84),
    vec3(226, 240, 255), vec3(240, 188, 156), vec3(150, 112, 74), vec3(142, 142, 150));
vec3 linear(vec3 srgb) { return pow(srgb / 255.0, vec3(2.2)); }

// Her mask, painted in metres from the middle of the skull: x to her left, y up; hero_head.c spreads a square of
// this side over it. edge: 0 on its edge, 1 a finger's breadth inside. Two plates of dark lacquer
// with a line of gold along the edge and the seam (MASK_SEAM in hero_head.c), slits for the eyes, and one red
// stroke from each inner corner out and up over the brow. No mouth: a mask that shows nothing.
const float FACE_SQUARE_M = 0.24;
vec4 mask_paint(vec2 place, float edge) { // a: how much it gleams
    vec2 at = vec2(place.x - 0.5, 0.5 - place.y) * FACE_SQUARE_M, side = vec2(abs(at.x), at.y);
    float soft = clamp(fwidth(at.x), 0.0003, 0.0016);
    const vec3 RED = vec3(0.62, 0.018, 0.022);
    vec4 gold = vec4(linear(vec3(232, 178, 84)), 0.7), black = vec4(0.0);
    vec4 paint = vec4(linear(vec3(58, 50, 66)), 1.0);
    float seam = side.y + 0.0470 - 0.55 * max(side.x - 0.014, 0.0);
    if (seam < 0.0) paint.rgb = linear(vec3(44, 38, 50));
    // three cuts to breathe through, on each side of the keel
    float cut = abs(fract((side.x - 0.0105) / 0.0075) - 0.5) * 0.0075;
    float is_cut = step(0.0105, side.x) * step(side.x, 0.033) * smoothstep(0.0115, 0.0100, abs(side.y + 0.0700 - 0.30 * side.x));
    paint = mix(paint, black, smoothstep(0.0011 + soft, 0.0011 - soft, cut) * is_cut);
    float w = (side.x - 0.009) / 0.050, stroke = 0.0036 * smoothstep(0.0, 0.25, w) * smoothstep(1.0, 0.4, w);
    paint = mix(paint, vec4(RED, 0.6), smoothstep(soft, -soft, abs(side.y - 0.0110 - 0.36 * side.x) - stroke));
    float u = (side.x - 0.0330) / 0.0215, slit = 0.0042 * sqrt(max(1.0 - u * u, 0.0));
    float y = side.y + 0.0035 - 0.0065 * u;
    paint = mix(paint, gold, 0.8 * smoothstep(soft, -soft, abs(y) - slit - 0.0022) * step(y, 0.0));
    paint = mix(paint, black, smoothstep(soft, -soft, abs(y) - slit - 0.0009));
    paint = mix(paint, vec4(0.20, 0.26, 0.34, 0.0), 0.6 * smoothstep(0.0020 + soft, 0.0020 - soft, length(vec2(u * 0.0215 + 0.002, y))));
    paint = mix(paint, gold, smoothstep(0.0010 + soft, 0.0010 - soft, abs(seam)));
    return mix(paint, gold, smoothstep(0.55, 0.35, edge));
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
    if (stuff == HILT) colour = hilt_colour(place);
    if (stuff == SHEATH) colour *= 1.4;
    if (stuff == HAKAMA && place.y > 0.955) colour = linear(vec3(196, 164, 92)); // a border
    if (stuff == SLEEVE && place.y > 0.945) colour = linear(vec3(236, 40, 44));
    // the inner collar is red, the outer one of the cloth of the robe, with a seam along its edge
    if (stuff == COLLAR && place.x > 1.0)
        colour = linear(STUFF[SHIRT]) * (place.x > 1.85 ? 0.30 : 0.82);
    return colour;
}
// Her head and its armour: colour, and how much it gleams. weave: see MeshVertex.
vec4 armour_paint(int stuff, vec2 place, vec3 weave) {
    const vec3 RED = vec3(0.62, 0.018, 0.022);
    vec3 gold = linear(vec3(232, 178, 84)), hood = linear(vec3(40, 40, 62));
    if (stuff == MASK) { // from its rim, metres: MASK_TOP_M and MASK_FOOT_M; beside the ears the rim is 13 mm of the net
        float up_m = (0.5 - place.y) * FACE_SQUARE_M;
        return mask_paint(place, min(min(weave.x, 1.0 - weave.x) * weave.z - 0.013, min(0.069 - up_m, up_m + 0.115)) / 0.009);
    }
    if (stuff == THROAT) { // pairs of red cord hold each plate to the one above
        float down = weave.y / 0.0415, pair = abs(abs(fract(weave.x * 5.0) - 0.5) - 0.075);
        vec3 colour = mix(linear(vec3(58, 50, 66)), RED, smoothstep(0.045, 0.025, pair) * step(down, 0.62));
        return vec4(mix(colour, gold, smoothstep(0.76, 0.80, down)), 0.6);
    }
    if (stuff == UNDER) { // NECK in hero_dress.c: from 0.606 m down to 0.330
        float up_m = 0.606 - 0.276 * place.y, left_m = 0.075 * sin(place.x * 6.2831853);
        float soft = clamp(fwidth(up_m), 0.0003, 0.002);
        // two white edges that cross, the left one over the right one
        float over_ = left_m - 0.80 * (up_m - 0.470), under_ = -left_m - 0.80 * (up_m - 0.470);
        float open_ = min(over_, under_); // above both of them the hood shows
        if (cos(place.x * 6.2831853) < 0.0) open_ = 0.505 - up_m;
        vec3 white = linear(vec3(232, 230, 224)) * mix(0.35, 1.0, smoothstep(0.0, 0.003, abs(over_)));
        return vec4(mix(hood, white, smoothstep(-soft, soft, min(max(open_, max(over_, under_) * step(up_m, 0.470)), 0.505 - up_m))), 0.0);
    }
    return vec4(hood, 0.0);
}
