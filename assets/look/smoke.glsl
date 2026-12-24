// Smoke from a hearth: letters that seep out along a ridge, rise, spread and go with the wind.
#ifdef VERTEX
uniform vec4 uSmoke; // where it comes out, from the origin; w: a number of its own
out vec2 vAt;
flat out float vGlyph, vInk;
flat out vec3 vColour;
const float LIFE_S = 11.0;
const int PUFFS = 1900; // as in glr_village.c
void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    const float MARKS[8] = float[](94.0, 94.0, 7.0, 94.0, 26.0, 94.0, 94.0, 7.0); // ~ ' :  nothing that can be read; dots are square blocks
    vec2 corner = CORNER[gl_VertexID % 6];
    int puff = gl_VertexID / 6;
    // each letter comes again and again; every time from another place and on another way
    float turns = screen.w / LIFE_S + (float(puff) + 0.6 * uSmoke.w) / float(PUFFS), age = fract(turns);
    uint seed = hash_at(ivec2(puff, int(turns)), uint(uSmoke.w * 65535.0));
    float any = unit(seed), other = unit(hash_u(seed)), third = unit(hash_u(seed ^ 9u));
    float s = age * LIFE_S, wide = 0.10 + 0.085 * s;
    // It is slow at first, in the lee of the roof. By the mean wind: that changes over minutes, a puff lives seconds.
    // Never faster sideways than up: a wind towards the eye would lay the smoke down on the roof.
    vec2 blown = wind.zw * 0.35 / (1.0 + 0.6 * length(wind.zw)) * s * s / (s + 3.0);
    // the whole column bends, and it leaves the roof in billows: thick and thin places go up with it
    float left_at = screen.w - s, own = 6.2832 * uSmoke.w;
    vec2 bend = 0.075 * s * vec2(sin(0.9 * left_at + own), cos(0.7 * left_at + 2.0 * own));
    float billow = 0.5 + 0.5 * sin(2.1 * left_at + own + 1.5 * sin(0.8 * left_at));
    float around = 6.2832 * any, out_ = sqrt(other) * wide * mix(0.7, 1.35, billow);
    vec3 pos = uSmoke.xyz + vec3(blown + bend, 1.05 * s - 0.022 * s * s);
    pos += vec3(cos(around) * out_, sin(around) * out_, 0.5 * (third - 0.5) * wide);
    float tall = max(0.055 + 0.005 * s, 6.0 * length(pos - eye.xyz) / screen.z);
    pos += (right.xyz * corner.x * 0.5 + up.xyz * corner.y) * tall;
    float thin = smoothstep(0.0, 0.03, age) * pow(1.0 - age, 1.6) * mix(0.35, 1.0, billow);
    vInk = 0.36 * thin * mix(1.0, 0.35, lamps_left()); // at night the fire is banked
    vColour = mix(vec3(0.34, 0.36, 0.41), vec3(0.52, 0.52, 0.53), third) * mix(0.30, 1.0, lit_rgb.w) * luminance(lit_rgb.rgb) * vec3(0.92, 0.98, 1.10); // grey also in warm light, or it is lost over straw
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
    outColour = vec4(vColour * world_left(), ink);
}
#endif
