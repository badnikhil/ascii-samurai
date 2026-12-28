// The waves on the water round her: a field on the world, RINGS_TEXEL_M a texel, that the card steps (glr_rings.c).
// x: how high the water stands, metres; y: how much that changes in a step; z: 1 water, -1 land, 0 not asked yet.
// DROP: what touches the water is added to it, each as a small square.
// not dimmed: it steps the field of waves, no picture
#ifdef DROP
#ifdef VERTEX
layout(location = 0) in vec4 aDrop; // place from the origin, how broad, how hard
out vec2 vOff;
flat out float vHard;
void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vOff = CORNER[gl_VertexID] * 2.4;
    vHard = aDrop.w;
    // the field comes round again at its edge: each is drawn four times, so that one lies right
    vec2 at = fract(aDrop.xy / RINGS_M + on_rings.xy), other = vec2(gl_InstanceID & 1, gl_InstanceID >> 1 & 1);
    at += other * mix(vec2(-1.0), vec2(1.0), lessThan(at, vec2(0.5)));
    gl_Position = vec4((at + vOff * aDrop.z / RINGS_M) * 2.0 - 1.0, 0.0, 1.0);
}
#else
in vec2 vOff;
flat in float vHard;
out vec4 outColour;
void main() {
    float far2 = dot(vOff, vOff);
    outColour = vec4(vec2(-0.02 * vHard * (1.0 - far2) * exp(-far2)), 0.0, 0.0); // down in the middle, up round it: no water is made
}
#endif
#elif defined VERTEX
void main() { gl_Position = vec4(vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1), 0.0, 1.0); }
#else
uniform vec2 uCorner;   // of the box, texels of the world
uniform vec2 uCornerWas; // a step ago
uniform vec2 uCornerAt; // the same from the origin
uniform float uCarried; // over 0: no step of the waves, the current of a river carries them along for so many seconds
uniform vec4 uRocks[KOI_ROCKS]; // that stand in the pond of a garden: from the origin, radius
out vec4 outColour;
const float RUNS = 0.13;     // (0.9 m/s x a step / a texel) squared: ripples of some 30 cm
const float KEPT = 0.996;   // of the speed of a wave in a step
const float SMOOTHS = 0.012; // short waves die sooner
const float LEVELS = 0.9995; // the wind may push the water up nowhere for long
const float WIND = 0.000035; // what a wind of 1 m/s pushes in a step
const float DAMS = 0.002;    // so steep a current of 1 m/s stands against a stone
bool is_water(vec2 xy) {
    if (pond.z > 0.0) {
        for (int i = 0; i < KOI_ROCKS; i++) if (distance(xy, uRocks[i].xy) < uRocks[i].z) return false;
        return pond_at(xy) < 0.98 || puddle_at(xy) > 0.0;
    }
    if (puddle_at(xy) > 0.0) return true;
    return counts.w == 0 && (height_at(xy) < origin.w || water_at(xy).x > 0.03 && river_stone(to_world(xy)).x < 0.0);
}
vec3 field_at(ivec2 texel) { return texelFetch(uWaves, texel & (RINGS_TEXELS - 1), 0).xyz; }
ivec2 beside_of(int i) { return ivec2(i == 0 ? 1 : i == 1 ? -1 : 0, i == 2 ? 1 : i == 3 ? -1 : 0); }
// what the current has brought to a place, `off` texels up the river. A cubic curve: straight lines between texels would
// wash every ring out in a moment.
vec4 weights(float x) { return vec4(x * (-0.5 + x * (1.0 - 0.5 * x)), 1.0 + x * x * (1.5 * x - 2.5), x * (0.5 + x * (2.0 - 1.5 * x)), x * x * (0.5 * x - 0.5)); }
vec2 brought_to(ivec2 texel, vec2 off) {
    ivec2 whole = ivec2(floor(off));
    vec4 across = weights(off.x - float(whole.x)), along = weights(off.y - float(whole.y));
    vec2 sum = vec2(0.0);
    for (int i = 0; i < 16; i++) sum += across[i & 3] * along[i >> 2] * field_at(texel + whole + ivec2(i & 3, i >> 2) - 1).xy;
    return sum;
}
void main() {
    ivec2 texel = ivec2(gl_FragCoord.xy), in_box = (texel - ivec2(uCorner)) & (RINGS_TEXELS - 1);
    ivec2 edge = min(in_box, RINGS_TEXELS - 1 - in_box);
    outColour = vec4(0.0);
    float inside = float(min(edge.x, edge.y)) - mix(0.2, 0.0, quality[QUALITY_TRACED]) * float(RINGS_TEXELS);
    if (inside < 6.0) return;
    ivec2 was_in = in_box + ivec2(uCorner) - ivec2(uCornerWas);
    bool was_out = any(lessThan(was_in, ivec2(0))) || any(greaterThanEqual(was_in, ivec2(RINGS_TEXELS)));
    vec3 is = was_out ? vec3(0.0) : field_at(texel);
    vec2 xy = uCornerAt + (vec2(in_box) + 0.5) * RINGS_TEXEL_M;
    if (is.z == 0.0 || flood.y > 0.0) is.z = is_water(xy) ? 1.0 : -1.0; // PERF: asked once, but puddles grow
    outColour.z = is.z;
    if (is.z < 0.0) { // the bank next to the water stands as high as that: no false slope at the edge
        float sum = 0.0, wet = 0.0;
        for (int i = 0; i < 4; i++) {
            vec3 beside = field_at(texel + beside_of(i));
            sum += beside.z > 0.0 ? beside.x : 0.0;
            wet += beside.z > 0.0 ? 1.0 : 0.0;
        }
        outColour.x = sum / max(wet, 1.0);
        return;
    }
    vec2 runs = counts.w == 0 ? water_at(xy).yz : vec2(0.0);
    if (uCarried > 0.0) {
        outColour.xy = dot(runs, runs) > 0.0004 ? brought_to(texel, -runs * uCarried / RINGS_TEXEL_M) : is.xy;
        return;
    }
    // the bank throws a wave back: beyond it the water stands as high as before it
    vec2 round_ = vec2(0.0);
    for (int i = 0; i < 4; i++) {
        vec3 beside = field_at(texel + beside_of(i));
        round_ += beside.z > 0.0 ? beside.xy - is.xy : vec2(DAMS * dot(runs, vec2(beside_of(i))), 0.0);
    }
    // The wind presses here and there, and in two ways across each other, or all waves would lie side by side. What presses
    // goes as fast as they do, so they grow under it.
    float mps = clamp(length(wind.zw), 1.0, 8.0) * (dot(runs, runs) > 0.0004 ? 2.5 : 1.0), press = 0.0; // a current is rough by itself
    vec2 blows = normalize(wind.zw + 0.001);
    for (int i = -1; i < 2; i += 2) {
        vec2 at = (to_world(xy) - (0.70 * blows + 0.71 * float(i) * vec2(-blows.y, blows.x)) * 0.9 * screen.w) / 5.0 + 0.5 * float(i);
        press += textureLod(uRough, at, 1.0).r - textureLod(uRough, at + 0.03, 1.0).r;
    }
    float speed = KEPT * is.y + RUNS * round_.x + SMOOTHS * round_.y + WIND * mps * press;
    float calm = 0.96 + 0.04 * smoothstep(6.0, 40.0, inside); // it dies out before the edge
    outColour.xy = clamp(vec2(LEVELS * (is.x + speed), speed), -0.2, 0.2) * calm;
}
#endif
