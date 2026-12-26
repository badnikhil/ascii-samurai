// The waves that run over the water round her: a field of heights on the world, one texel 5 cm, that is stepped by the card
// (glr_rings.c). x: how high it stands, y: a step before. Where there is no water it is 0, so a ring comes back from the bank.
#ifdef VERTEX
void main() { gl_Position = vec4(vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1), 0.0, 1.0); }
#else
uniform vec4 uDrops[RINGS_MAX]; // place from the origin, how broad, how hard
uniform int uCount;
uniform vec2 uCorner;  // of the box, texels of the world
uniform vec2 uCornerAt; // the same from the origin
out vec4 outColour;
const float RUNS = 0.032;   // (0.9 m/s x a step / a texel) squared: ripples of some 30 cm
const float KEPT = 0.998;   // of a wave in a step: true ripples die slower still, but run away
bool is_water(vec2 xy) { return pond_at(xy) < 0.98 || puddle_at(xy) > 0.0 || counts.w == 0 && water_at(xy).x > 0.03; }
vec2 field_at(ivec2 texel) { return texelFetch(uWaves, texel & (RINGS_TEXELS - 1), 0).xy; }
void main() {
    ivec2 texel = ivec2(gl_FragCoord.xy), in_box = (texel - ivec2(uCorner)) & (RINGS_TEXELS - 1);
    vec2 xy = uCornerAt + (vec2(in_box) + 0.5) * RINGS_TEXEL_M;
    ivec2 edge = min(in_box, RINGS_TEXELS - 1 - in_box);
    outColour = vec4(0.0);
    if (min(edge.x, edge.y) < 2 || !is_water(xy)) return; // what comes into the box on one side was on the other
    vec2 here = field_at(texel);
    float round_ = field_at(texel + ivec2(1, 0)).x + field_at(texel - ivec2(1, 0)).x + field_at(texel + ivec2(0, 1)).x + field_at(texel - ivec2(0, 1)).x;
    float next = here.x + KEPT * (here.x - here.y) + RUNS * (round_ - 4.0 * here.x);
    for (int i = 0; i < uCount; i++) {
        vec2 off = (xy - uDrops[i].xy) / uDrops[i].z;
        float far2 = dot(off, off);
        if (far2 < 6.0) next -= 0.02 * uDrops[i].w * (1.0 - far2) * exp(-far2); // pushed down in the middle, up round it
    }
    float calm = smoothstep(2.0, 14.0, float(min(edge.x, edge.y))) * 0.04 + 0.96; // it dies out before the edge
    outColour = vec4(clamp(next, -0.2, 0.2) * calm, here.x * calm, 0.0, 1.0);
}
#endif
