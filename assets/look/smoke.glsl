// Smoke from a hearth: letters that seep out along a ridge, rise, spread and go with the wind.
#ifdef VERTEX
uniform vec4 uSmoke; // where it comes out, from the origin; w: a number of its own
out vec2 vAt;
flat out float vGlyph, vInk;
flat out vec3 vColour;
const float LIFE_S = 9.0;
const int PUFFS = 260; // as in glr_village.c
void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    const float MARKS[8] = float[](8.0, 9.0, 94.0, 67.0, 26.0, 94.0, 9.0, 94.0); // ( ) ~ c : ~ ) ~
    vec2 corner = CORNER[gl_VertexID % 6];
    int puff = gl_VertexID / 6;
    // each letter comes again and again; every time from another place and on another way
    float turns = screen.w / LIFE_S + (float(puff) + 0.6 * uSmoke.w) / float(PUFFS), age = fract(turns);
    uint seed = hash_at(ivec2(puff, int(turns)), uint(uSmoke.w * 65535.0));
    float any = unit(seed), other = unit(hash_u(seed)), third = unit(hash_u(seed ^ 9u));
    float s = age * LIFE_S, wide = 0.12 + 0.17 * s;
    // It is slow at first, in the lee of the roof. By the mean wind: that changes over minutes, a puff lives seconds.
    vec2 blown = wind.zw * 0.42 * s * s / (s + 2.5);
    vec2 billow = 0.10 * s * vec2(sin(1.1 * s + 5.0 * uSmoke.w), cos(0.9 * s + 9.0 * uSmoke.w));
    vec3 pos = uSmoke.xyz + vec3(blown + billow, 0.62 * s - 0.018 * s * s);
    pos += vec3(any - 0.5, other - 0.5, 0.7 * (third - 0.5)) * wide * 2.0;
    float tall = 0.075 + 0.012 * s;
    pos += (right.xyz * corner.x * 0.5 + up.xyz * corner.y) * tall;
    float thin = smoothstep(0.0, 0.08, age) * pow(1.0 - age, 1.4);
    vInk = 0.62 * thin * mix(1.0, 0.35, lamps_left()); // at night the fire is banked
    vColour = mix(vec3(0.30, 0.32, 0.38), vec3(0.50, 0.50, 0.50), other) * mix(0.30, 1.0, lit_rgb.w) * luminance(lit_rgb.rgb) * vec3(0.92, 0.98, 1.10); // grey also in warm light, or it is lost over straw
    vGlyph = MARKS[seed & 7u];
    vAt = vec2(corner.x, -corner.y) * 0.5 + 0.5;
    gl_Position = to_screen * vec4(pos, 1.0);
}
#else
in vec2 vAt;
flat in float vGlyph, vInk;
flat in vec3 vColour;
out vec4 outColour;
void main() {
    float ink = ink_at(vGlyph, vAt) * vInk;
    if (ink < 0.01) discard;
    outColour = vec4(vColour, ink);
}
#endif
