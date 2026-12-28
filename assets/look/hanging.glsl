// Cloth that hangs: door curtains, banners, washing, the papers of a shrine; and what holds it. A letter belongs to
// its place on the cloth and bends with it. look_hanging.c makes the mesh.
const int INDIGO = 0, MADDER = 1, WASHED = 2, TOWEL = 3, FOLDED = 4, ROD = 5, ROPE = 6, POLE = 7, SAIL = 8, DROP = 9, SCRAP = 10; // as HungStuff
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aPlace;
layout(location = 3) in vec2 aEdge;
layout(location = 4) in vec2 aSize;
layout(location = 5) in uvec4 aKind; // stuff, wet, a number of its own, metres from the eye
layout(location = 6) in vec2 aBurnt; // metres to the edge that fire has left; how much fire: 1 it burns, 0 there was none
layout(location = 7) in vec4 aHoles; // two that arrows have made, as aPlace
uniform int uPass;                   // 0 the picture, 1 + n shadow map n
out vec3 vPos, vNormal;
out vec2 vPlace, vEdge, vBurnt;
flat out vec2 vSize;
flat out float vWet;
flat out int vStuff;
flat out uint vOwn;
flat out float vFar;
flat out vec4 vHoles;
void main() {
    vPos = aPos;
    vNormal = aNormal;
    vPlace = aPlace;
    vEdge = aEdge;
    vBurnt = aBurnt;
    vSize = aSize;
    vStuff = int(aKind.x);
    vWet = float(aKind.y) / 255.0;
    vOwn = aKind.z;
    vFar = float(aKind.w);
    vHoles = aHoles;
    gl_Position = (uPass == 0 ? to_screen : to_shadow[max(uPass, 1) - 1]) * vec4(aPos, 1.0);
}
#else
in vec3 vPos, vNormal;
in vec2 vPlace, vEdge, vBurnt;
flat in vec2 vSize;
flat in float vWet;
flat in int vStuff;
flat in uint vOwn;
flat in float vFar;
flat in vec4 vHoles;
uniform int uPass;
out vec4 outColour;
const uvec2 FALLS = uvec2(FOUR(15, 60, 92, 8), FOUR(9, 92, 1, 15));   // / \ | ( ) | ! /
const uvec2 DENSE = uvec2(FOUR(24, 6, 32, 3), FOUR(24, 6, 3, 32));    // 8 & @ #
const float HOLES_AHEAD_M = 0.75;
const float HOLE_M = 0.035; // of an arrow: larger than true, or it would be less than a sign
const vec3 PALE = vec3(0.88, 0.84, 0.74);

// how far a place is inside a stroke of the brush, metres; it gets thinner to its end
float stroke(vec2 p, vec2 a, vec2 b, float half_m) {
    vec2 way = b - a;
    float t = clamp(dot(p - a, way) / dot(way, way), 0.0, 1.0);
    return half_m * mix(1.15, 0.75, t) - length(p - a - way * t);
}
// Our own mark, of no family: two mountains, one before the other, in a ring
float mountains_in_ring(vec2 p, float radius) {
    p /= radius;
    float ring = 0.11 - abs(length(p) - 0.86);
    float far_ = 0.10 - abs(p.y + 0.42 - 0.95 * abs(p.x)), near_ = 0.10 - abs(p.y - 0.02 - 0.95 * abs(p.x));
    return max(ring, min(max(far_, near_), 0.80 - length(p))) * radius;
}
// what is written on a banner: strokes that look like writing and are none
float written(vec2 p, int which) {
    if (which == 0) return max(max(stroke(p, vec2(-0.20, -0.20), vec2(0.10, -0.23), 0.026), stroke(p, vec2(0.10, -0.23), vec2(-0.16, 0.05), 0.030)),
                               max(stroke(p, vec2(-0.16, 0.05), vec2(0.20, 0.02), 0.028), stroke(p, vec2(0.16, -0.12), vec2(0.21, 0.22), 0.030)));
    if (which == 1) return max(max(stroke(p, vec2(0.02, -0.25), vec2(-0.20, -0.02), 0.030), stroke(p, vec2(-0.20, -0.02), vec2(0.02, 0.24), 0.028)),
                               max(stroke(p, vec2(0.08, -0.12), vec2(0.21, -0.02), 0.030), stroke(p, vec2(0.05, 0.10), vec2(0.19, 0.20), 0.026)));
    return max(max(stroke(p, vec2(-0.21, -0.16), vec2(0.20, -0.22), 0.028), stroke(p, vec2(-0.10, -0.08), vec2(-0.19, 0.23), 0.030)),
               max(stroke(p, vec2(0.02, -0.06), vec2(0.21, 0.05), 0.026), stroke(p, vec2(0.21, 0.05), vec2(-0.04, 0.24), 0.030)));
}
// over 0 where the dye has left the cloth white; place: on the whole cloth, edge: from the corner of its breadth
float left_white(vec2 place, vec2 edge) {
    if (vStuff == INDIGO) return max(mountains_in_ring(place - vec2(0.0, 0.50), 0.35), 0.022 - abs(edge.y - vSize.y + 0.10));
    if (vStuff == MADDER) {
        float y = place.y, marks = mountains_in_ring(place - vec2(0.31, 0.38), 0.21);
        int which = int(clamp((y - 0.72) / 0.60, 0.0, 2.0));
        marks = max(marks, written(place - vec2(0.31, 1.03 + 0.60 * float(which)), which));
        return max(marks, 0.05 - abs(y - 2.72));
    }
    if (vStuff == TOWEL) return -0.018 + abs(fract(edge.y / 0.17) - 0.5) * 0.17;
    if (vStuff == SAIL) return min(abs(fract(edge.x / 0.59) - 0.5) * 0.59 - 0.147, -mountains_in_ring(place - vec2(0.0, 0.62), 0.30));
    return -1.0;
}

void main() {
    if (uPass != 0) { if (vStuff == DROP || vStuff == SCRAP) discard; outColour = vec4(1.0); return; }
    vec2 dx_m = dFdx(vPlace), dy_m = dFdy(vPlace);
    vec3 way = eye.xyz - vPos, normal = normalize(vNormal);
    if (vStuff == DROP) { // one sign, and nothing round it
        float drop = glyph_ink(1.0, vPlace / vSize, dx_m / vSize, dy_m / vSize, 0.35);
        if (drop < 0.3) discard;
        outColour = vec4(vec3(0.75, 0.85, 1.0) * (stage_of(vPos, normal) + 0.6 * lit_rgb.rgb) * world_left(), 1.0);
        return;
    }
    if (vStuff == SCRAP) { // one sign, black, its edge alight while it is new
        float scrap = glyph_ink(one_of(DENSE.x, vOwn), vPlace, dx_m, dy_m, 0.5);
        if (scrap < 0.3) discard;
        outColour = vec4((vec3(0.030) * stage_of(vPos, normal) + GLOWING * vWet * vWet) * world_left(), 1.0);
        return;
    }
    if (dot(normal, way) < 0.0) normal = -normal;
    float size = exp2(clamp(0.5 * ceil(2.0 * log2(min(eye.w, vFar) * screen.y / screen.z / 9.0)), -1.5, 5.0));
    bool is_cloth_ = vStuff <= FOLDED || vStuff == SAIL;
    if (is_cloth_) size = min(size, 1.0); // larger signs could not write the marks
    vec2 step_m = vStuff == FOLDED ? vec2(0.060, 0.090) * size : vec2(0.034, 0.055) * size;
    if (!is_cloth_) step_m = vSize / max(floor(vSize / (vec2(0.050, 0.095) * size) + 0.5), vec2(3.0, 1.0));
    vec2 q = vPlace / step_m;
    if (is_cloth_) q.y += 0.5 * floor(q.x); // as the thread runs, and no level rows
    vec2 cell = floor(q), to_middle = (vec2(cell.x + 0.5, cell.y + 0.5 - 0.5 * float(is_cloth_) * cell.x) - vPlace / step_m) * step_m;
    uint seed = hash_at(ivec2(cell), vOwn * 31u + uint(vStuff));
    float uneven = mix(0.72, 1.20, unit(hash_u(seed)));
    if (is_cloth_) { // whole signs are missing where an arrow went through
        vec2 at = vPlace + to_middle;
        if (min(length(at - vHoles.xy), length(at - vHoles.zw)) < HOLE_M + 0.015 * unit(seed)) discard;
    }

    // fire eats the cloth away in whole signs; beside its edge it is black, and at the edge it glows
    float black = 0.0, glows = 0.0;
    if (is_cloth_ && vBurnt.y > 0.25) {
        float weak = rough_at(vPlace + to_middle + float(vOwn), 1.1); // where it burns through first: holes open ahead of the edge and join it
        float to_edge = vBurnt.x - to_middle.y - 0.06 * unit(hash_u(seed ^ 3u)) - HOLES_AHEAD_M * smoothstep(0.45, 0.80, weak);
        if (to_edge < 0.0) discard;
        black = 1.0 - smoothstep(0.05, 0.22, to_edge);
        glows = smoothstep(0.55, 0.95, vBurnt.y) * (1.0 - smoothstep(0.0, 0.11, to_edge)) * (0.7 + 0.3 * sin(screen.w * 9.0 + 6.3 * unit(seed)));
    } else if (!is_cloth_) {
        vec2 soot = burnt_at(vPos.xy);
        black = max(1.2 * vBurnt.y, soot.x * (1.0 - smoothstep(0.5, 1.6, vPos.z - height_at(vPos.xy))));
        black = min(black, 0.95);
    }

    vec3 dyed = vStuff == INDIGO ? vec3(0.070, 0.115, 0.380) : vStuff == MADDER ? vec3(0.56, 0.060, 0.045) : vStuff == WASHED ? vec3(0.30, 0.42, 0.56) : vStuff == SAIL ? vec3(0.060, 0.075, 0.130)
        : vStuff == TOWEL ? vec3(0.16, 0.24, 0.50) : vStuff == FOLDED ? vec3(0.95, 0.95, 0.92) : vStuff == ROPE ? vec3(0.70, 0.54, 0.26)
        : vStuff == POLE ? vec3(0.42, 0.29, 0.18) : vec3(0.48, 0.50, 0.20);
    float white = step(0.0, left_white(vPlace + to_middle, vEdge + to_middle)); // each sign is of one colour: the marks are made of signs
    float hem = is_cloth_ && min(min(vEdge.x, vSize.x - vEdge.x), vSize.y - vEdge.y) < 0.016 ? 1.0 : 0.0;
    float glyph = vStuff == ROPE ? ((seed & 3u) == 0u ? 60.0 : 15.0) : !is_cloth_ ? ((seed & 3u) == 0u ? 29.0 : 92.0)
        : white > 0.5 || vStuff == FOLDED ? one_of((seed & 4u) == 0u ? DENSE.x : DENSE.y, seed) : one_of((seed & 4u) == 0u ? FALLS.x : FALLS.y, seed);
    vec3 colour = mix(dyed, PALE, white);

    // light from this side, and through thin cloth from the other
    vec3 stage = stage_of(vPos + normal * 0.03, normal);
    float thin = vStuff == INDIGO ? 0.06 : is_cloth_ ? 0.30 : 0.0;
    if (is_cloth_) thin = mix(thin, 0.80, by_bolt()); // before a bolt even heavy cotton is a lit window
    if (thin > 0.1) stage = max(stage, mix(stage, stage_of(vPos - normal * 0.03, -normal), thin));
    float faces = abs(dot(normal, fwd.xyz)), folds = 0.55 + 0.45 * dot(normal, normalize(vec3(-0.55, -0.25, 0.80)));
    stage = (stage + mix(vec3(0.10, 0.12, 0.16), vec3(0.62, 0.60, 0.57), lit_rgb.w) * (0.35 + 0.65 * faces)) * mix(0.45, 1.15, folds);

    stage *= 1.0 + 1.4 * by_bolt(); // the eye has no time to get used to it
    float ink = glyph_ink(glyph, q - cell, dx_m / step_m, dy_m / step_m, 0.35);
    vec3 wetted = wet_colour(colour, vWet, 0.30);
    vec3 sign = wetted * uneven * stage * mix(1.30, 0.75, lit_rgb.w) * mix(1.0, 0.62, white);
    vec3 body = wetted * stage * mix(0.16, 0.20, white) * mix(1.0, 0.8, lit_rgb.w);
    sign += wetted * stage * hem * 0.9;
    body += wetted * stage * hem * 0.25;
    if (is_cloth_) sign += running(vPlace, vWet) * stage * 0.22;
    sign = mix(sign, sign * 0.10, black) + GLOWING * glows;
    body = mix(body, body * 0.06, black) + GLOWING * 0.25 * glows;
    outColour = vec4(mix(max(body, vec3(0.0009, 0.0010, 0.0018)), sign, ink) * world_left(), 1.0);
}
#endif
