// The reeds along still water, whole characters: a stalk of upright signs, leaves that rise and hang over, a
// plume. All of a stem follows one curve, so it bends as one thing. Where they stand: look_reeds.c.
#ifdef VERTEX
layout(location = 0) in vec4 aFoot; // w: how high
uniform vec2 uSeason; // how dry they are; how many carry a plume
out vec2 vAt;
flat out vec3 vColour;
flat out float vGlyph;
const int STALK = 12, LEAVES = 4, PLUME = 4, SIGNS = STALK + 2 * LEAVES + PLUME; // of a stem, as in glr_reeds.c
const float MOST_NIGHT = 0.70, MOST_DAY = 0.42; // as in tree_signs.glsl

void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    int which = gl_VertexID / 6, stem = which / SIGNS, part = which % SIGNS;
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vAt = corner * vec2(0.5, -0.5) + 0.5; vColour = vec3(0.0); vGlyph = 0.0;
    uint own = hash_at(ivec2(floor((aFoot.xy + origin.xy) * 16.0)), uint(stem)), sign_ = hash_u(own ^ uint(part * 977));
    float turn = 6.2832 * chance(own, 0u), high = aFoot.w * mix(0.72, 1.05, chance(own, 8u));
    vec3 foot = aFoot.xyz + vec3(cos(turn), sin(turn), 0.0) * 0.48 * sqrt(chance(own, 16u));
    foot.z = height_at(foot.xy);
    bool has_plume = chance(own, 24u) < uSeason.y;
    if (part >= STALK + 2 * LEAVES && !has_plume) return;
    // a rod of two metres: the wind bends it and it swings about that, some once a second
    vec2 blow = wind_at(foot.xy);
    float mps = length(blow), press = mps * mps / 60.0, any = chance(sign_, 0u);
    float swing = sin(screen.w * mix(5.0, 6.8, chance(own, 5u)) + 6.28 * chance(own, 11u));
    vec2 aside = vec2(cos(turn), sin(turn)) * 0.10 * high + blow / max(mps, 0.01) * high * 0.42 * press / (1.0 + press) * (1.0 + 0.35 * swing);
    vec2 off = foot.xy - her.xy; // she parts them
    aside += off / max(length(off), 0.05) * 0.55 * smoothstep(0.95, 0.15, length(off)) * her.w * step(abs(foot.z - her.z), 1.5);
    float s = part < STALK ? (float(part) + 0.5) / float(STALK) : part < STALK + 2 * LEAVES ? 0.25 + 0.15 * float((part - STALK) / 2) : 1.0;
    float tall = high / float(STALK) * 0.95; // a little apart, or the stalk is one smooth line
    vec3 pos = foot + vec3(aside * s * s, high * s * (1.0 - 0.35 * dot(aside, aside) / (high * high) * s));
    vec3 along = normalize(vec3(2.0 * s * aside, high));
    vec2 way = vec2(dot(along, right.xyz), dot(along, up.xyz));
    float glyph = one_of(FOUR(92, 1, 92, 92), sign_ >> 20u), lean = atan(way.x, max(way.y, 0.05)); // | !
    vec3 green = mix(vec3(0.24, 0.52, 0.17), vec3(0.46, 0.66, 0.24), s), straw = mix(vec3(0.50, 0.36, 0.18), vec3(0.86, 0.66, 0.36), s);
    vec3 colour = mix(green, straw, clamp(uSeason.x * 1.4 - 0.4 * chance(own, 13u), 0.0, 1.0)) * mix(0.6, 1.2, any) * mix(0.30, 1.15, chance(own, 7u) * chance(own, 7u));
    if (part >= STALK + 2 * LEAVES) { // the plume nods to where the wind goes
        float k = float(part - STALK - 2 * LEAVES);
        pos += vec3(normalize(aside + 1e-3) * 0.05 * k * k * 0.4, 0.07 * k);
        glyph = float(int[](5, 10, 6, 5)[int(sign_ >> 9u & 3u)]); // % * & %
        colour = mix(vec3(0.46, 0.30, 0.34), vec3(0.92, 0.80, 0.62), uSeason.x) * mix(0.7, 1.15, any);
        tall = 0.15;
    } else if (part >= STALK) {
        int leaf = (part - STALK) / 2; bool is_tip = (part - STALK) % 2 == 1;
        float side = (leaf + stem) % 2 == 0 ? 1.0 : -1.0, flutter = 0.10 * sqrt(min(press, 1.0)) * sin(screen.w * mix(8.0, 12.0, any) + 6.28 * chance(sign_, 8u));
        tall = (is_tip ? 0.22 : 0.27) * mix(0.60, 1.0, chance(own, uint(leaf) * 5u));
        pos += right.xyz * side * tall * (is_tip ? 0.88 : 0.25) + up.xyz * tall * (is_tip ? 0.55 : 0.40);
        glyph = (side > 0.0) != is_tip ? 15.0 : 60.0; // it goes up / and hangs over with a backslash
        lean = 0.5 * lean + side * (is_tip ? -0.45 : 0.15) + flutter;
    }
    vec3 normal = normalize(vec3(-fwd.xy, 0.55));
    vec3 seen = colour * stage_there(pos, normal, mix(0.35, 1.0, s)) * 1.5 * mix(1.0, 0.62, lit_rgb.w) * mix(0.30, 1.1, s);
    vColour = seen * min(1.0, mix(MOST_NIGHT, MOST_DAY, lit_rgb.w) / max(luminance(seen), 1e-4));
    vColour *= mix(0.16, 1.0, smoothstep(0.50, 0.85, length(eye.xyz - pos) / length(eye.xyz - her.xyz))); // as the trees: a dark frame
    vGlyph = glyph;
    vec2 flat_ = corner * vec2(0.25, 0.5) * tall;
    float c = cos(lean), n = sin(lean);
    pos += right.xyz * (flat_.x * c + flat_.y * n) + up.xyz * (flat_.y * c - flat_.x * n);
    gl_Position = to_screen * vec4(pos, 1.0);
}
#else
in vec2 vAt;
flat in vec3 vColour;
flat in float vGlyph;
out vec4 outColour;
void main() {
    float ink = ink_at(vGlyph, vAt);
    if (ink < 0.1) discard;
    outColour = vec4(vColour * world_left(), ink);
}
#endif
