// Deer: signs that lie in their coat, on a dark body. A sign belongs to its place in the coat and takes
// its light and its colour from there; its size goes by how far away the camera is from her, like hers.
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aPlace;
layout(location = 3) in uint aStuff;
layout(location = 4) in vec3 aWeave;
layout(location = 5) in uint aPart;
out vec3 vPos, vNormal, vWeave;
out vec2 vPlace;
flat out int vCoat, vPart;
void main() {
    vPos = aPos; vNormal = aNormal; vWeave = aWeave; vPlace = aPlace; vCoat = int(aStuff); vPart = int(aPart);
    gl_Position = to_screen * vec4(aPos, 1.0);
}
#else
uniform float uSummer; // 1 the red coat with its white spots, 0 the grey one of winter
in vec3 vPos, vNormal, vWeave;
in vec2 vPlace;
flat in int vCoat, vPart;
out vec4 outColour;
const int TRUNK = 0, NECK = 1, HEAD = 2, LEG = 3, EAR = 4, FLAG = 5, ANTLER = 6; // DeerStuff in deer_mesh.h
const float GAIN = 0.55, FINER = 1.5; // as in her.glsl

// rows of white spots, metres on the coat; wide_m: of the sign that asks
float spot_at(vec3 weave, float wide_m) {
    const float CELL_M = 0.085;
    vec2 at = vec2(weave.y, (weave.x - 0.5) * weave.z) / CELL_M;
    at.x += 0.5 * mod(floor(at.y), 2.0);
    ivec2 cell = ivec2(floor(at));
    uint own = hash_at(cell, 0x5b07u + uint(vPart > 0));
    vec2 middle = vec2(0.5) + 0.22 * (vec2(unit(own), unit(hash_u(own))) - 0.5) * 2.0;
    float radius_m = max(0.015, 0.45 * wide_m);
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
        vec3 colour = mix(fur, mix(fur, pale, 0.55), smoothstep(0.35, 0.62, along));
        return vec4(mix(colour, black, smoothstep(0.962, 0.970, along)), 1.0);
    }
    if (vCoat == EAR) return vec4(mix(mix(pale, white, 0.4), fur * 0.7, smoothstep(0.42, 0.58, up)), 1.0);
    if (vCoat == FLAG) return vec4(mix(white * 1.15, mix(fur, dark, 0.5), smoothstep(0.80, 0.95, up)), 1.0);
    return vec4(mix(linear(vec3(150, 118, 84)), linear(vec3(226, 208, 176)), smoothstep(0.45, 1.0, along)), 1.0);
}
// Short strokes that lie as hair does, dense ones on the back; none of them spells anything with its neighbours.
float fur_glyph(vec2 cell, bool is_light) {
    uint seed = hash_at(ivec2(cell) + ivec2(0, vPart * 512), 401u);
    const float FUR[8] = float[](15.0, 60.0, 8.0, 9.0, 91.0, 93.0, 5.0, 88.0); // / \ ( ) { } % x
    const float LIGHT[4] = float[](16.0, 32.0, 10.0, 6.0); // 0 @ * &
    return is_light ? LIGHT[seed & 3u] : FUR[seed & 7u];
}
struct Sheet { vec3 colour; float ink; };
Sheet signs(float tall_m, vec2 dWx, vec2 dWy, vec3 normal) {
    float cols = cols_of(vWeave, tall_m);
    vec2 q = letters_at(vWeave, vPart, cols, tall_m), cell = floor(q), to_middle = cell + 0.5 - q;
    vec2 dx = vec2(dWx.x * cols, dWx.y / tall_m), dy = vec2(dWy.x * cols, dWy.y / tall_m);
    float turn = dx.x * dy.y - dx.y * dy.x;
    vec2 off = abs(turn) > 1e-6 ? vec2(dy.y * to_middle.x - dy.x * to_middle.y, dx.x * to_middle.y - dx.y * to_middle.x) / turn : vec2(0.0);
    off *= min(1.0, 14.0 / max(length(off), 1e-3));
    vec3 pos = vPos + dFdx(vPos) * off.x + dFdy(vPos) * off.y;
    vec3 way = normalize(normal + dFdx(normal) * off.x + dFdy(normal) * off.y);
    vec3 weave = vWeave + vec3(to_middle.x / cols, to_middle.y * tall_m, 0.0);
    vec2 place = clamp(vPlace + dFdx(vPlace) * off.x + dFdy(vPlace) * off.y, 0.0, 1.0);
    vec3 light = stage_of(pos + way * 0.02, way);
    vec4 fur = coat(place, weave, vWeave.z / cols);
    float bright = clamp(luminance(light) * 0.9, 0.0, 1.0);
    vec2 at = (q - cell - 0.5) / vec2(1.0, 1.08) + 0.5;
    return Sheet(fur.rgb * light, glyph_ink(fur_glyph(cell, luminance(fur.rgb) > 0.42), at, dx, dy, 0.35 + 0.65 * bright));
}
void main() {
    vec3 normal = normalize(vNormal), to_eye = normalize(eye.xyz - vPos);
    vec2 dWx = vec2(dFdx(vWeave.x), dFdx(vWeave.y)), dWy = vec2(dFdy(vWeave.x), dFdy(vWeave.y));
    float level = GAIN * log(USUAL_M / length(eye.xyz - her.xyz)) / log(FINER), whole = floor(level);
    float next = smoothstep(0.40, 0.60, level - whole), tall_m = LETTER_M * pow(FINER, -whole);
    Sheet sheet = signs(tall_m, dWx, dWy, normal), finer = signs(tall_m / FINER, dWx, dWy, normal);
    sheet = Sheet(mix(sheet.colour, finer.colour, next), mix(sheet.ink, finer.ink, next));
    vec3 own = coat(vPlace, vWeave, 0.0).rgb, light = stage_of(vPos + normal * 0.02, normal);
    float facing = clamp(dot(normal, to_eye), 0.0, 1.0);
    vec3 seen = has(FILL) ? own * light * mix(0.26, 0.62, smoothstep(0.30, 0.60, luminance(own))) : vec3(0.0);
    if (has(LETTERS)) seen = mix(seen, sheet.colour * 1.55, sheet.ink);
    seen *= mix(0.45, 1.0, smoothstep(0.05, 0.45, facing)); // round, and dark towards its edge
    outColour = vec4(seen, 1.0);
}
#endif
