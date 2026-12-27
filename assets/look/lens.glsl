// Depth of field, over the finished picture. A thin lens spreads a point that is out of focus over a disc, whose radius goes
// by the difference between 1 / its distance and 1 / the distance in focus. Three steps: MEASURE finds the radius of every
// pixel, NEAREST how far discs reach over what is behind them, SPREAD makes the discs; the last lays them over the picture.
// not dimmed: it works on the finished picture
#ifdef VERTEX
out vec2 vUv;
void main() {
    vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
    vUv = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
#else
in vec2 vUv;
uniform sampler2D uSharp, uMeasured, uNearest, uFar, uNear;
uniform sampler2DMS uDepth;
uniform vec4 uLens; // what is sharp begins and ends there, 1 / m; pixels of radius for each 1 / m beyond; the largest radius
const float LEAST_PX = 0.5; // a smaller radius is sharp
const vec2 LETTERS_FROM = vec2(3.0, 4.5); // pixels of radius in a picture 1080 high: with less the letters of the things can still be read
// PERF: whether such a disc changes the picture at all; at the game's own distance hardly one does
bool is_seen(float radius) { return radius * 1080.0 > LETTERS_FROM.x * screen.y; }

// The radius of the disc in pixels: above 0 behind the focus, below 0 before it.
float radius_px(ivec2 at, int samp) {
    float per_m = nearness(uDepth, at, samp);
    return clamp((max(uLens.y - per_m, 0.0) - max(per_m - uLens.x, 0.0)) * uLens.z, -uLens.w, uLens.w);
}
// The curve at the end of develop.glsl, which presses bright light together, and its inverse: lamps must be bright again
// before they are spread, or their discs come out dull.
vec3 developed(vec3 light) { return light * (1.0 + light / 9.0) / (1.0 + light * 0.85); }
vec3 undeveloped(vec3 shown) {
    vec3 b = 1.0 - 0.85 * shown;
    return 4.5 * (sqrt(b * b + shown * 4.0 / 9.0) - b);
}
// So many places of a disc are looked at. PERF: small discs, which is all the game's own camera has, need few.
float taps_for(float radius) { return min(8.0 + floor(radius * radius), 256.0); }

#if defined MEASURE
out vec4 outMeasured; // light, radius
void main() {
    ivec2 at = ivec2(gl_FragCoord.xy);
    outMeasured = vec4(undeveloped(texelFetch(uSharp, at, 0).rgb), radius_px(at, 0));
}

#elif defined NEAREST
out float outRadius; // the largest radius before the focus of all whose disc could reach into this tile
void main() {
    int reach = int(ceil(uLens.w));
    ivec2 first = ivec2(gl_FragCoord.xy) * TILE_PX, last = ivec2(screen.xy) - 1;
    float nearest = 0.0;
    // PERF: one pixel of 32, each row begins elsewhere: a thin thing is met by one of them
    for (int y = 0; y < TILE_PX + 2 * reach; y += 8)
        for (int x = y / 8 % 4; x < TILE_PX + 2 * reach; x += 4)
            nearest = min(nearest, texelFetch(uMeasured, clamp(first + ivec2(x, y) - reach, ivec2(0), last), 0).a);
    outRadius = -nearest;
}

#elif defined SPREAD // PERF: into textures of half the size, from the whole picture: a quarter of the discs, no less round
layout(location = 0) out vec4 outFar;  // what lies behind the focus
layout(location = 1) out vec4 outNear; // what lies before it, times a: how much of what is behind it hides
vec4 tap_at(vec2 off) { return texelFetch(uMeasured, clamp(ivec2(gl_FragCoord.xy * 2.0 + off), ivec2(0), ivec2(screen.xy) - 1), 0); }
vec2 on_disc(float i, float taps) { // spread evenly, each a golden angle on
    return sqrt((i + 0.5) / taps) * vec2(cos(2.3999632 * i), sin(2.3999632 * i));
}
// The light that a disc of that radius brings to a place so far from its middle: the larger the disc the thinner, and
// brighter at its rim, as old lenses draw it. The mean over the disc is that of an even one.
float share_of(float radius, float off) {
    float out_ = min(off / radius, 1.0);
    return clamp(radius - off + 0.5, 0.0, 1.0) * (0.65 + 0.7 * out_ * out_) / (radius * radius);
}
vec4 far_discs(float radius) {
    vec4 sum = vec4(0.0);
    float taps = taps_for(radius);
    for (float i = 0.0; i < taps; i++) {
        vec2 off = on_disc(i, taps) * radius;
        vec4 tap = tap_at(off);
        if (tap.a > LEAST_PX) sum += vec4(tap.rgb, 1.0) * share_of(tap.a, length(off)); // nothing sharp gets into a disc
    }
    return sum.a > 0.0 ? vec4(sum.rgb / sum.a, 1.0) : vec4(0.0);
}
vec4 near_discs(float reach, bool is_near_itself) {
    vec4 sum = vec4(0.0), behind = vec4(0.0);
    float taps = taps_for(reach);
    for (float i = 0.0; i < taps; i++) {
        vec2 off = on_disc(i, taps) * reach;
        vec4 tap = tap_at(off);
        if (tap.a < -LEAST_PX) sum += vec4(tap.rgb, 1.0) * share_of(-tap.a, length(off));
        else behind += vec4(tap.rgb, 1.0);
    }
    if (sum.a <= 0.0) return vec4(0.0);
    vec3 light = sum.rgb / sum.a;
    float hides = min(sum.a * reach * reach / taps, 1.0);
    if (!is_near_itself) return vec4(light, 1.0) * hides;
    // The picture does not know what is behind a near thing: what is seen beside it stands in.
    return vec4(mix(behind.a > 0.0 ? behind.rgb / behind.a : light, light, hides), 1.0);
}
void main() {
    vec4 four = vec4(tap_at(vec2(-1.0)).a, tap_at(vec2(0.0, -1.0)).a, tap_at(vec2(-1.0, 0.0)).a, tap_at(vec2(0.0)).a);
    float radius = max(max(four.x, four.y), max(four.z, four.w)), nearest = min(min(four.x, four.y), min(four.z, four.w));
    float reach = textureLod(uNearest, vUv, 0.0).r;
    outFar = is_seen(1.2 * radius) ? far_discs(radius) : vec4(0.0); // 1.2: the last one is read between these too
    outNear = is_seen(reach) ? near_discs(reach, nearest < -LEAST_PX) : vec4(0.0);
}

#else
out vec4 outColour;
const float WIDE[3] = float[](6.0, 8.0, 11.0); // of the letters: the larger the discs, the larger they are
// Between the taps of a disc of that radius there are gaps: four looks half a gap away close them.
vec4 closed(sampler2D discs, vec2 px, float radius) {
    vec2 uv = px / screen.xy, off = max(0.5 * radius * sqrt(3.14 / taps_for(radius)), 1.0) / screen.xy;
    return 0.25 * (textureLod(discs, uv + off, 0.0) + textureLod(discs, uv - off, 0.0) +
                   textureLod(discs, uv + off * vec2(1.0, -1.0), 0.0) + textureLod(discs, uv + off * vec2(-1.0, 1.0), 0.0));
}
vec3 light_of(vec4 disc) { return developed(disc.rgb / max(disc.a, 0.01)); }
vec3 discs_in_letters(sampler2D discs, vec3 smooth_, vec2 px, float radius, int size) {
    vec2 cell = letter_cell(WIDE[size]);
    vec4 disc = closed(discs, cell_middle(px, cell), radius);
    return in_letters(disc.a > 0.01 ? light_of(disc) : smooth_, LETTERS_DISC, px, cell); // else the middle of the cell lies on something sharp
}
// sharp: what is little out of focus keeps its own signs. size: of the letters, 0 .. 2
vec3 out_of_focus(sampler2D discs, vec4 disc, vec3 sharp, vec2 px, float radius, float size) {
    float radius_1080 = radius * 1080.0 / screen.y;
    int first = int(size);
    vec3 smooth_ = light_of(disc);
    vec3 letters = mix(discs_in_letters(discs, smooth_, px, radius, first), discs_in_letters(discs, smooth_, px, radius, first + 1),
                       smoothstep(0.35, 0.65, fract(size)));
    return mix(sharp, letters, smoothstep(LETTERS_FROM.x, LETTERS_FROM.y, radius_1080));
}
// The clear sky of the day is the same out of focus and keeps its own signs, but not where the discs of leaves lie over it.
// Only what is behind the focus counts: a sharp thing has no disc, and what is before the focus has its own layer. Either
// one counted here would stand in a rim of large bright letters. 1: half of the disc or more is such things.
float far_things_near(ivec2 at, float radius) {
    float met = 0.0;
    for (int i = 0; i < 12; i++) {
        vec2 off = radius * sqrt((float(i) + 0.5) / 12.0) * vec2(cos(2.4 * float(i)), sin(2.4 * float(i)));
        ivec2 there = clamp(at + ivec2(off), ivec2(0), ivec2(screen.xy) - 1);
        if (nearness(uDepth, there, 0) > 1e-3 && radius_px(there, 0) > LEAST_PX) met++;
    }
    return min(met / 6.0, 1.0);
}
void main() {
    vec2 px = vUv * screen.xy;
    ivec2 at = ivec2(px);
    const int SAMPLES = IS_LIGHT ? 2 : 4; // as in glr_look.c
    vec4 measured = texelFetch(uMeasured, at, 0);
    float reach = textureLod(uNearest, vUv, 0.0).r;
    if (!is_seen(max(abs(measured.a), reach))) {
        outColour = on_screen(developed(measured.rgb), gl_FragCoord.xy);
        return;
    }
    float blurred = 0.0; // the share of the pixel that lies behind the focus: her edge covers only a part of one
    for (int i = 0; i < SAMPLES; i++) blurred += smoothstep(LEAST_PX, 1.5, radius_px(at, i)) / float(SAMPLES);
    vec4 far = closed(uFar, px, abs(measured.a)), near = closed(uNear, px, reach);
    vec3 light = developed(measured.rgb);
    float size = clamp(log2(abs(measured.a) * 270.0 / screen.y), 0.0, 1.99); // the larger the discs, the larger the letters
    if (nearness(uDepth, at, 0) < 1e-3) blurred *= max(far_things_near(at, abs(measured.a)), smoothstep(0.25, 0.10, luminance(light)));
    if (far.a > 0.01 && blurred > 0.0) light = mix(light, out_of_focus(uFar, far, light, px, abs(measured.a), size), blurred);
    if (near.a > 0.01) light = mix(light, out_of_focus(uNear, near, light, px, measured.a < 0.0 ? -measured.a : reach, 1.0), near.a);
    outColour = on_screen(light, gl_FragCoord.xy);
}
#endif
#endif
