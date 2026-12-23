// what she and things are made of; the numbers are hero_body.h's BodyStuff, then the face, wood, stone
const int SKIN = 0, SHIRT = 1, SLEEVE = 2, LEGGINGS = 3, SHOE = 4, HAIR = 5, TAIL = 6, SASH = 7;
const int SHEATH = 8, HILT = 9, COLLAR = 10, HAKAMA = 11, GUARD = 12, BLADE = 13, FACE = 14;
const int WOOD = 15, STONE = 16;
const vec3 STUFF[17] = vec3[](
    vec3(228, 160, 122), vec3(240, 232, 214), vec3(236, 226, 206), vec3(32, 36, 86),
    vec3(128, 92, 72), vec3(50, 38, 50), vec3(50, 38, 50), vec3(236, 40, 44), vec3(120, 24, 34),
    vec3(92, 96, 128), vec3(236, 40, 44), vec3(74, 86, 176), vec3(224, 176, 84),
    vec3(226, 240, 255), vec3(228, 160, 122), vec3(150, 112, 74), vec3(142, 142, 150));
vec3 linear(vec3 srgb) { return pow(srgb / 255.0, vec3(2.2)); }

// The face on the oval of the head: x to her left, y up, both 0 between the eyes, in halves of the
// head's breadth. Returns the colour, a = 1 where something is painted.
vec4 face_paint(vec2 place) {
    float turn = (place.x - 0.25) * 6.2831853;   // 0 straight ahead, to her left
    vec2 at = vec2(turn, (0.52 - place.y) * 3.1415927);
    if (abs(turn) > 1.2) return vec4(0.0);
    vec2 side = vec2(abs(at.x), at.y);
    vec2 to_eye = (side - vec2(0.40, 0.0)) / vec2(0.19, 0.105);
    if (dot(to_eye, to_eye) < 1.0) {
        vec2 pupil = (side - vec2(0.40, -0.005)) / vec2(0.10, 0.10);
        if (at.y > 0.045) return vec4(0.01, 0.008, 0.012, 1.0);
        return dot(pupil, pupil) < 1.0 ? vec4(0.03, 0.015, 0.02, 1.0) : vec4(0.95, 0.95, 0.98, 1.0);
    }
    if (abs(side.y - 0.20 + 0.10 * abs(side.x - 0.40)) < 0.028 && abs(side.x - 0.42) < 0.22)
        return vec4(0.02, 0.012, 0.018, 1.0);
    vec2 lips = (at - vec2(0.0, -0.52)) / vec2(0.17, 0.062);
    if (dot(lips, lips) < 1.0) return vec4(0.62, 0.05, 0.07, 1.0);
    vec2 cheek = (side - vec2(0.52, -0.26)) / vec2(0.20, 0.13);
    if (dot(cheek, cheek) < 1.0) return vec4(0.85, 0.27, 0.20, 0.45 * (1.0 - dot(cheek, cheek)));
    return vec4(0.0);
}
// Her hands lie so close to the cloth that it swallows them: they count as nearer by this much.
float nearer_m(int stuff) { return stuff == SKIN ? 0.045 : 0.0; }
const float NEAR_M = 0.15; // orbit.h

// how open a place on the hakama is: dark in the depth of its pleats
float fold_open(int stuff, vec2 place) {
    if (stuff != HAKAMA) return 1.0;
    float turn = fract(place.x * 18.0);
    float up_ = turn < 0.72 ? turn / 0.72 : (1.0 - turn) / 0.28;
    return mix(1.0, 0.30 + 0.95 * up_, smoothstep(0.02, 0.35, place.y));
}
vec3 stuff_colour(int stuff, vec2 place) {
    vec3 colour = linear(STUFF[stuff]);
    if (stuff == FACE) {
        vec4 paint = face_paint(place);
        colour = mix(colour, paint.rgb, paint.a);
    }
    if (stuff == SHEATH) colour *= 1.4;
    if (stuff == HAKAMA && place.y > 0.93) colour = linear(vec3(196, 164, 92)); // a border
    if (stuff == SLEEVE && place.y > 0.90) colour = linear(vec3(236, 40, 44));
    return colour;
}
