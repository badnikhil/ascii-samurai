// Deer, and with HORSE the horse: signs that lie in their coat, on a dark body. A sign belongs to its place in the coat and takes
// its light and its colour from there; its size goes by how far away the camera is from her, like hers.
#ifdef VERTEX
// a point of a pipe: see add_net in pipes.c
layout(location = 0) in vec3 aOn;      // cosine and sine round the ring; how far along
layout(location = 1) in vec3 aHalf;    // half the breadth and the depth there; by which part they grow for a radian round the ring
layout(location = 2) in vec2 aSwells;  // how fast these change
layout(location = 3) in uint aStuff;
layout(location = 4) in vec3 aWeave;
layout(location = 5) in uint aPipe;
layout(location = 6) in float aYoung;
const int POINTS = 5, SLOTS = 6; // of PipeWay
#ifdef HORSE
const int PIPES = 91, HERD = 1; // HORSE_PIPES
#else
const int PIPES = 18, HERD = 8; // DEER_PIPES and DEER_MAX
#endif
layout(std140) uniform Pipes { vec4 pipes[HERD * PIPES * SLOTS]; };
uniform int uPass; // 0 the picture, 1 + n shadow map n, 3 the outline
uniform int uFirst; // of its kind
flat out float vYoung;
out vec3 vPos, vNormal, vWeave;
out vec2 vPlace;
flat out int vCoat, vPart;
#ifdef HORSE
flat out float vFlares; // how wide open its nostrils are
out float vSkin;        // 1: here one part of the body goes over into another
const int TRUNK_ = 0, NECK_ = 1, HEAD_ = 2, LEG_ = 3, SHOULDER_ = 5; // HorseStuff
#endif
vec3 way(int pipe, int count, float t) { // shape_way in hero_shape.c
    float at = clamp(t, 0.0, 1.0) * float(count - 1);
    int i = min(int(at), count - 2);
    vec3 a = pipes[pipe + i].xyz, b = pipes[pipe + i + 1].xyz;
    vec3 before = i > 0 ? pipes[pipe + i - 1].xyz : 2.0 * a - b, after = i + 2 < count ? pipes[pipe + i + 2].xyz : 2.0 * b - a;
    float s = at - float(i), s2 = s * s, s3 = s2 * s;
    return 0.5 * (before * (2.0 * s2 - s3 - s) + a * (3.0 * s3 - 5.0 * s2 + 2.0) + b * (4.0 * s2 - 3.0 * s3 + s) + after * (s3 - s2));
}
void main() {
    int pipe = ((uFirst + gl_InstanceID) * PIPES + int(aPipe)) * SLOTS;
    vec4 side = pipes[pipe + POINTS];
    int count = int(pipes[pipe].w);
    float t = aOn.z, from = max(t - 0.02, 0.0), to = min(t + 0.02, 1.0);
    vec3 along = (way(pipe, count, to) - way(pipe, count, from)) / (to - from), ahead = normalize(along);
    vec3 broad = normalize(side.xyz - ahead * dot(side.xyz, ahead)), deep = cross(broad, ahead);
    float full = pipes[pipe + 2].w * sin(3.14159265 * t);
#ifdef HORSE
    vFlares = pipes[pipe + 2].w;
    vSkin = int(aStuff) == LEG_ ? smoothstep(0.30, 0.10, t) : int(aStuff) == SHOULDER_ ? 1.0 : int(aStuff) == NECK_ ? smoothstep(0.55, 0.25, t) : int(aStuff) == TRUNK_ ? 1.0 : 0.0;
    float goes_over = int(aStuff) == TRUNK_ ? 0.0 : vSkin;
    if (int(aStuff) == HEAD_) full = 0.0;
#endif
    vec2 half_ = aHalf.xy * vec2(1.0 + full, 1.0 + 0.4 * full);
    vPos = way(pipe, count, t) + broad * (aOn.x * half_.x) + deep * (aOn.y * half_.y);
    if (uPass == 1 || uPass == 2) { gl_Position = to_shadow[uPass - 1] * vec4(vPos, 1.0); return; }
    vec3 down = along + broad * (aOn.x * aSwells.x) + deep * (aOn.y * aSwells.y);
    vec3 out_ = broad * (aOn.x * half_.x) + deep * (aOn.y * half_.y);
    vNormal = normalize(cross(down, deep * (aOn.x * half_.y) - broad * (aOn.y * half_.x) + out_ * aHalf.z));
#ifdef HORSE
    // the skin goes on from trunk to leg: there it looks the way the trunk does (its pipe is the first one)
    vec3 from_axis = vPos - pipes[2].xyz, axis = normalize(pipes[3].xyz - pipes[1].xyz);
    vNormal = normalize(mix(vNormal, normalize(from_axis - axis * dot(from_axis, axis)), 0.65 * goes_over));
#endif
    vWeave = aWeave; vCoat = int(aStuff); vYoung = aYoung;
    vPlace = vec2(0.5 + 0.5 * pipes[pipe + 1].w * aOn.y, t);
    vPart = 1 + int(aPipe) + int(side.w) * PIPES; // each its own signs and spots
    float grow = uPass == 3 ? 1.6 / screen.z * length(vPos - eye.xyz) : 0.0;
#ifdef HORSE
    grow *= 1.0 - 3.0 * goes_over; // no line between them
#endif
    gl_Position = mirrored_on_screen(vPos + vNormal * grow);
}
#elif defined DEPTH_ONLY
void main() {} // its depth is all: for the shadow maps
#elif defined STILL
out vec4 outWay; // as in her_speed.glsl: it draws no streak, however fast it goes
void main() { outWay = vec4(0.0, 0.0, gl_FragCoord.w, 0.0); }
#else
in vec3 vPos, vNormal, vWeave;
in vec2 vPlace;
flat in int vCoat, vPart;
flat in float vYoung;
#ifdef HORSE
flat in float vFlares;
in float vSkin;
#endif
uniform int uPass;
out vec4 outColour;
const int TRUNK = 0, NECK = 1, HEAD = 2, LEG = 3, EAR = 4; // DeerStuff in deer_mesh.h and HorseStuff in horse_mesh.h
const float GAIN = 0.55, FINER = 1.5; // as in her.glsl

#ifdef HORSE
const int SOCK = 4; // vPart of its left hind leg
const int SHOULDER = 5, MANE = 6, SADDLE_CLOTH = 7, LACQUER = 8, STRAP = 9;
float band(float at, float from, float to) { return smoothstep(from - 0.006, from + 0.006, at) * smoothstep(to + 0.006, to - 0.006, at); }
// how far a place of its head is from the middle of its eye; the eye ends at EYE_ENDS
const float EYE_ENDS = 0.082, LIDS_END = 0.125;
float off_eye(vec2 place) { return length(vec2((place.y - 0.335) * 2.3, (place.x - 0.745) * 0.95 + 0.35 * (place.y - 0.335))); }
const float HAIR_WIDE = 0.46, HAIR_TALL = 1.15; // a hair: its cell over its height; its height over that of her letters
const vec3 SHINES = vec3(0.10, 0.08, 0.065); // the gleam of the coat, as a part of the light on it; by eye
// near the whorl the hair is turned by so much, radians, and less and less around it
vec2 turned_about(vec2 on, vec2 whorl, float wide_m, float turn) {
    vec2 off = on - whorl;
    float by = turn * exp(-dot(off, off) / (wide_m * wide_m)), c = cos(by), s = sin(by);
    return whorl + vec2(c * off.x - s * off.y, s * off.x + c * off.y);
}
// Where a place is among the hairs, metres: x across them, y the way they lie. They part along the upper side and lie alike
// on both sides: on the trunk backwards and down, on the neck down from the crest, on face and legs straight down; and they
// turn about a whorl at the flank and one on the breast.
vec2 among_hairs(vec3 weave) {
    if (vCoat == MANE) return vec2(weave.x * weave.z, weave.y);
    vec2 on = vec2(abs(fract(weave.x - 0.25) - 0.5) * weave.z, weave.y); // from the upper side; along the pipe
    vec2 lie = vec2(0.10, 1.0);
    if (vCoat == SHOULDER) lie = vec2(-0.25, 1.0);
    if (vCoat == TRUNK) {
        on = turned_about(turned_about(on, vec2(0.30, 0.47), 0.12, 1.5), vec2(0.42, 1.24), 0.09, -1.3);
        lie = vec2(0.42, -1.0);
    } else if (vCoat == NECK) lie = vec2(0.62, -1.0);
    lie = normalize(lie);
    return vec2(on.x * lie.y - on.y * lie.x, dot(on, lie));
}
// The gleam of short smooth hair: across the way it lies, so it runs along the muscles in bands
float gleam(vec3 normal, vec3 lies, vec3 to_eye) {
    vec3 between = normalize(to_light.xyz + to_eye);
    float along = dot(lies, between);
    return pow(max(1.0 - along * along, 0.0), 6.0) * pow(max(dot(normal, between), 0.0), 4.0);
}
bool is_hair() { return vCoat <= MANE && !(vCoat == HEAD && off_eye(vPlace) < EYE_ENDS); }
// rgb: its colour; a: how much its signs stand out. A dark bay with black legs, mane and tail, a blaze and one white sock
vec4 coat(vec2 place, vec3 weave, float wide_m) {
    vec3 bay = linear(vec3(100, 62, 43)), pale = linear(vec3(132, 96, 68)), dark = linear(vec3(48, 31, 24));
    vec3 black = linear(vec3(32, 28, 28)), rope = linear(vec3(196, 52, 34)), white = linear(vec3(152, 144, 132));
    float up = place.x, along = place.y;
    if (vCoat == SHOULDER) return vec4(mix(bay, black, 0.25 * smoothstep(0.86, 1.0, along)), 1.0);
    if (vCoat == TRUNK) {
        vec3 colour = mix(mix(bay, pale, smoothstep(0.34, 0.08, up)), dark, 0.55 * smoothstep(0.86, 1.0, up));
        return vec4(mix(colour, rope, band(along, 0.655, 0.685)), 1.0); // the girth
    }
    if (vCoat == NECK) return vec4(mix(bay, dark, 0.55 * smoothstep(0.80, 1.0, up)), 1.0);
    if (vCoat == HEAD) {
        vec3 colour = mix(mix(bay, dark, smoothstep(0.42, 0.75, along) * 0.8), black, smoothstep(0.72, 0.92, along));
        float blaze = mix(0.950, 0.988, smoothstep(0.30, 0.62, along)); // a star that runs out in a stripe
        colour = mix(colour, white, smoothstep(blaze - 0.010, blaze + 0.006, up) * smoothstep(0.17, 0.23, along) * smoothstep(0.86, 0.78, along));
        float open_ = mix(0.055, 0.085, vFlares); // a comma, wide open when it runs
        float nostril = length(vec2((along - 0.930) * 2.0 + 0.5 * (up - 0.68), (up - 0.68) * 0.75));
        colour = mix(colour, black * 1.8, smoothstep(open_ + 0.05, open_ + 0.02, nostril));
        colour = mix(colour, vec3(0.002), smoothstep(open_ + 0.01, open_ - 0.015, nostril));
        colour = mix(colour, vec3(0.003), band(up - 0.10 * (0.98 - along), 0.335, 0.352) * smoothstep(0.77, 0.80, along)); // its mouth
        float eye_ = off_eye(place);
        if (eye_ > EYE_ENDS) return vec4(mix(colour, black * 0.6, smoothstep(LIDS_END, EYE_ENDS + 0.012, eye_)), 1.0); // its lids
        if (wide_m <= 0.0) return vec4(vec3(0.003), 1.0); // black between its signs: a dark lid, a brown ring, the pupil, a glint
        if (length(vec2((along - 0.322) * 2.6, up - 0.772)) < 0.022) return vec4(vec3(1.2), 1.0);
        return vec4(eye_ > 0.070 ? vec3(0.0004) : vec3(0.0015, 0.0010, 0.0007), 1.0);
    }
    if (vCoat == LEG) {
        vec3 colour = mix(bay, black, smoothstep(0.30, 0.47, along));
        if (vPart == SOCK) colour = mix(colour, white, smoothstep(0.68, 0.72, along));
        return vec4(mix(colour, linear(vec3(74, 64, 56)), smoothstep(0.895, 0.910, along)), 1.0); // the hoof
    }
    if (vCoat == EAR) return vec4(mix(bay, dark, smoothstep(0.5, 1.0, along)), 1.0);
    if (vCoat == MANE) return vec4(black * mix(1.0, 1.4, smoothstep(0.3, 1.0, along)), 1.0);
    if (vCoat == SADDLE_CLOTH) {
        float edge = max(smoothstep(0.42, 0.36, up), max(smoothstep(0.10, 0.06, along), smoothstep(0.90, 0.94, along)));
        return vec4(mix(linear(vec3(34, 62, 128)), linear(vec3(222, 178, 92)), edge), 1.0);
    }
    if (vCoat == LACQUER) return vec4(mix(linear(vec3(150, 30, 24)), linear(vec3(226, 176, 78)), max(smoothstep(0.08, 0.04, along), smoothstep(0.92, 0.96, along))), 1.0);
    return vec4(rope, 1.0);
}
#else
const int FLAG = 5; // and an antler
uniform float uSummer; // 1 the red coat with its white spots, 0 the grey one of winter
// rows of white spots, metres on the coat; wide_m: of the sign that asks
float spot_at(vec3 weave, float wide_m) {
    const float CELL_M = 0.085;
    vec2 at = vec2(weave.y, (weave.x - 0.5) * weave.z) / CELL_M;
    at.x += 0.5 * mod(floor(at.y), 2.0);
    ivec2 cell = ivec2(floor(at));
    uint own = hash_at(cell, 0x5b07u + uint(vPart));
    vec2 middle = vec2(0.5) + 0.22 * (vec2(unit(own), unit(hash_u(own))) - 0.5) * 2.0;
    float radius_m = max(mix(0.015, 0.023, vYoung), 0.45 * wide_m);
    return smoothstep(radius_m * 1.25, radius_m * 0.85, length(fract(at) - middle) * CELL_M);
}
// rgb: its colour; a: how much its signs stand out
vec4 coat(vec2 place, vec3 weave, float wide_m) {
    vec3 red = linear(vec3(166, 98, 56)), grey = linear(vec3(122, 100, 84));
    vec3 fur = mix(grey, red, uSummer), dark = fur * 0.22, white = linear(vec3(236, 222, 198));
    vec3 pale = mix(fur, white, 0.45), black = vec3(0.004);
    float up = place.x, along = place.y;
    if (vCoat == TRUNK) {
        vec3 colour = mix(fur, pale, smoothstep(0.24, 0.06, up));
        colour = mix(colour, dark, smoothstep(0.965, 0.995, up));
        float is_flank = smoothstep(0.36, 0.44, up) * smoothstep(0.975, 0.955, up) * smoothstep(0.12, 0.17, along) * smoothstep(0.96, 0.90, along);
        float spot = spot_at(weave, wide_m) * is_flank * smoothstep(0.35, 0.65, uSummer);
        colour = mix(colour, white, spot);
        colour = mix(colour, dark, smoothstep(0.085, 0.065, along)); // the dark edge of the white behind
        return vec4(mix(colour, white, smoothstep(0.060, 0.045, along)), 1.0);
    }
    if (vCoat == NECK) return vec4(mix(mix(fur * 0.92, pale, smoothstep(0.30, 0.05, up)), dark, smoothstep(0.96, 0.995, up)), 1.0);
    if (vCoat == HEAD) {
        vec3 colour = mix(fur * 0.85, pale, smoothstep(0.42, 0.12, up)); // chin and throat
        colour = mix(colour, dark, smoothstep(0.90, 1.0, up) * smoothstep(0.7, 0.4, along));
        colour = mix(colour, pale, smoothstep(0.80, 0.86, along));
        float eye_ = length(vec2((along - 0.44) * 1.9, up - 0.70) * vec2(1.0, 0.55));
        colour = mix(colour, pale, smoothstep(0.135, 0.105, eye_));
        colour = mix(colour, black, smoothstep(0.085, 0.065, eye_));
        return vec4(mix(colour, black, smoothstep(0.935, 0.955, along) * smoothstep(0.25, 0.4, up)), 1.0);
    }
    if (vCoat == LEG) {
        vec3 colour = mix(fur, mix(fur, pale, 0.80), smoothstep(0.35, 0.62, along));
        return vec4(mix(colour, black, smoothstep(0.962, 0.970, along)), 1.0);
    }
    if (vCoat == EAR) return vec4(mix(mix(pale, white, 0.4), fur * 0.7, smoothstep(0.42, 0.58, up)), 1.0);
    if (vCoat == FLAG) return vec4(mix(white * 1.15, mix(fur, dark, 0.5), smoothstep(0.80, 0.95, up)), 1.0);
    return vec4(mix(linear(vec3(188, 156, 116)), linear(vec3(244, 230, 202)), smoothstep(0.45, 1.0, along)), 1.0);
}
#endif
// Short strokes that lie as hair does, dense ones on the back; none of them spells anything with its neighbours.
#ifdef HORSE
uniform float uOnBack; // 0..1: snow
#endif
float fur_glyph(vec2 cell, bool is_light, vec2 place) {
    uint seed = hash_at(ivec2(cell) + ivec2(0, vPart * 512), 401u);
#ifdef HORSE
    const uint ROUND = FOUR(16, 32, 47, 79); // 0 @ O o
    if (vCoat == HEAD && off_eye(place) < EYE_ENDS) return one_of(ROUND, seed);
    const uint HAIRS = FOUR(92, 8, 9, 1), BENT = FOUR(15, 60, 27, 12), WOVEN = FOUR(3, 11, 88, 5); // | ( ) ! and / \ ; , and # + x %
    return one_of(!is_hair() ? WOVEN : (seed >> 8u) % 5u < 3u ? HAIRS : BENT, seed);
#endif
    const uint STROKES = FOUR(15, 60, 8, 9), CURLS = FOUR(91, 93, 5, 88); // / \ ( ) and { } % x
    const uint LIGHT = FOUR(16, 32, 10, 6); // 0 @ * &
    return one_of(is_light ? LIGHT : (seed & 4u) == 0u ? STROKES : CURLS, seed);
}
// the light of the ground, and a breath of its own at night, or it would be a hole in the dark
vec3 light_of(vec3 pos, vec3 normal) {
    vec3 breath = mix(vec3(0.30, 0.33, 0.42), vec3(0.30, 0.31, 0.34), lit_rgb.w) * (0.35 + 0.65 * max(normal.z, 0.0));
    // like her it is never only a shape against the light: a part of the sky is over the left shoulder of whoever looks
    float key = max(dot(normal, normalize(up.xyz * 0.9 - right.xyz * 0.6 - fwd.xyz * 0.7)), 0.0);
#ifdef HORSE
    return stage_of(pos + normal * 0.05, normal) * (1.35 + 0.55 * key) + breath * (0.7 + 1.7 * key) + 0.38 * luminance(shade_rgb.rgb) * vec3(1.05, 0.95, 0.85); // its own warm coat lights its shade
#else
    return stage_of(pos + normal * 0.02, normal) * (1.05 + 1.15 * key) + breath * (0.7 + 1.7 * key);
#endif
}
struct Sheet { vec3 colour; float ink; };
// lies: this place where the signs are counted; lies_x, lies_y: how it changes from pixel to pixel; here: the light on it
Sheet signs(float tall_m, vec2 lies, vec2 lies_x, vec2 lies_y, vec3 normal, vec3 here, vec3 shine) {
    vec2 per = vec2(cols_of(vWeave, tall_m), 1.0 / tall_m);
#ifdef HORSE
    if (is_hair()) per.x = 1.0 / (HAIR_WIDE * tall_m);
#endif
    vec2 q = lies * per, dx = lies_x * per, dy = lies_y * per;
    q.y += unit(hash_u(uint(int(floor(q.x)) + 4096) + uint(vPart) * 977u)); // each column starts somewhere else
    vec2 cell = floor(q), to_middle = cell + 0.5 - q;
    float turn = dx.x * dy.y - dx.y * dy.x;
    vec2 off = abs(turn) > 1e-6 ? vec2(dy.y * to_middle.x - dy.x * to_middle.y, dx.x * to_middle.y - dx.y * to_middle.x) / turn : vec2(0.0);
    off *= min(1.0, 14.0 / max(length(off), 1e-3));
    vec3 pos = vPos + dFdx(vPos) * off.x + dFdy(vPos) * off.y;
    vec3 way = normalize(normal + dFdx(normal) * off.x + dFdy(normal) * off.y);
    vec3 weave = vWeave + vec3(to_middle / per, 0.0);
    vec2 place = clamp(vPlace + dFdx(vPlace) * off.x + dFdy(vPlace) * off.y, 0.0, 1.0);
#ifdef HORSE
    vec3 light = is_hair() ? here : light_of(pos, way); // the edge of a shadow goes through the hairs, or it would be ragged
#else
    vec3 light = light_of(pos, way);
#endif
    vec4 fur = coat(place, weave, vWeave.z / per.x);
    float bright = clamp(luminance(light) * 0.9, 0.0, 1.0);
    vec2 at = (q - cell - 0.5) / vec2(1.0, 1.08) + 0.5;
#ifdef HORSE
    if (is_hair()) { // no two hairs are alike: longer and shorter, each a little aslant, and some catch the light
        uint hair = hash_at(ivec2(cell), uint(vPart) + 11u);
        float own = unit(hair), slant = 0.7 * (unit(hash_u(hair)) - 0.5), long_ = mix(0.62, 1.05, unit(hash_u(hair ^ 7u)));
        at = vec2(at.x - 0.5 + slant * (at.y - 0.5) / HAIR_WIDE, (at.y - 0.5) / long_) + 0.5;
        fur.rgb = fur.rgb * mix(0.72, 1.18, own) + shine * mix(0.4, 1.6, own * own);
    }
#endif
    return Sheet(fur.rgb * light, glyph_ink(fur_glyph(cell, luminance(fur.rgb) > 0.42, place), at, dx, dy, 0.50 + 0.50 * bright));
}
void main() {
    if (uMirror <= 0.0 && is_under_water(vPos)) discard;
#ifdef HORSE
    if (vCoat == MANE && vPlace.y > 0.70 + 0.30 * unit(hash_at(ivec2(vWeave.x * 14.0, vPart), 23u))) discard; // hair ends one by one
#endif
    if (uPass == 3) { outColour = vec4(0.0, 0.0, 0.0, 1.0); return; }
    if (uMirror > 0.0 && pond.z <= 0.0 && (vPos.z < water_z() || length(water_at(vPos.xy).yz) > STILL_MPS)) discard; // as in mesh.glsl
    if (is_torn(0.0)) discard;
#ifdef HORSE
    if (vCoat == SADDLE_CLOTH && vPlace.x < 0.34) discard; // it hangs down at its sides and does not go round
#endif
    vec3 normal = normalize(vNormal), to_eye = normalize(seen_from() - vPos);
    vec2 lies = vWeave.xy;
    vec3 shine = vec3(0.0);
#ifdef HORSE
    if (is_hair()) lies = among_hairs(vWeave);
#endif
    vec2 lies_x = dFdx(lies), lies_y = dFdy(lies);
#ifdef HORSE
    // the way the hair lies in the world: where one gets to when only lies.y grows
    vec3 hair = normalize((dFdy(vPos) * lies_x.x - dFdx(vPos) * lies_y.x) * sign(lies_x.x * lies_y.y - lies_x.y * lies_y.x) + 1e-9);
    if (is_hair()) shine = SHINES * (vCoat == MANE ? 0.35 : 1.0) * gleam(normal, hair, to_eye) * to_light.w;
#endif
    float level = GAIN * log(USUAL_M / eye.w) / log(FINER), whole = floor(level);
    float next = smoothstep(0.40, 0.60, level - whole), tall_m = LETTER_M * pow(FINER, -whole);
#ifdef HORSE
    if (vCoat == HEAD && off_eye(vPlace) < EYE_ENDS) tall_m *= 0.4; // small ones, or three would fill it
    else if (is_hair()) tall_m *= HAIR_TALL;
#endif
    vec3 light = light_of(vPos, normal);
    Sheet sheet = signs(next < 1.0 ? tall_m : tall_m / FINER, lies, lies_x, lies_y, normal, light, shine);
    if (next > 0.0 && next < 1.0) { // both only while one size gives way to the other
        Sheet finer = signs(tall_m / FINER, lies, lies_x, lies_y, normal, light, shine);
        sheet = Sheet(mix(sheet.colour, finer.colour, next), mix(sheet.ink, finer.ink, next));
    }
    vec3 own = coat(vPlace, vWeave, 0.0).rgb;
    float facing = clamp(dot(normal, to_eye), 0.0, 1.0);
    float between = mix(0.24, 0.52, smoothstep(0.30, 0.60, luminance(own))), sign_ = 1.75;
#ifdef HORSE
    if (is_hair()) { between = 0.74; sign_ = 1.42; } // close and dull: by eye, darker paper made scratches of the hairs
    own += 0.3 * shine;
#endif
    vec3 seen = has(FILL) ? own * light * between : vec3(0.0);
    if (has(LETTERS)) seen = mix(seen, sheet.colour * sign_, sheet.ink);
#ifdef HORSE
    facing = mix(facing, 1.0, vSkin);
#endif
    seen *= mix(0.58, 1.0, smoothstep(0.05, 0.45, facing)); // round, and dark towards its edge
    // the edge towards the light behind the left shoulder of whoever looks, like hers
    vec3 side = normalize(up.xyz - right.xyz * 0.6);
    float rim = 1.1;
#ifdef HORSE
    if (is_hair()) rim = 0.35; // hair is dull
#endif
    if (has(RIM)) seen += own * light * rim * smoothstep(0.55, 0.15, facing) * smoothstep(0.35, 0.8, dot(normal, side));
#ifdef HORSE
    if (uOnBack > 0.0 && (vCoat == TRUNK || vCoat == NECK || vCoat == MANE || vCoat == SADDLE_CLOTH)) { // it lies along its back
        const vec2 STEP_M = vec2(0.034, 0.052);
        vec2 on = vec2(vWeave.x * vWeave.z, vWeave.y) / STEP_M;
        uint flake = hash_at(ivec2(floor(on)), 61u);
        if (normal.z > mix(1.02, 0.52, uOnBack) + 0.22 * (unit(flake) - 0.5))
            seen = snow_seen(snow_light(stage_of(vPos + normal * 0.05, normal), 1.0, normal), vec2(ink_at(snow_sign(flake), vec2(fract(on.x), 1.0 - fract(on.y))), chance(flake, 8u)));
    }
#endif
    outColour = vec4(seen * in_water() * world_left(), 1.0);
}
#endif
