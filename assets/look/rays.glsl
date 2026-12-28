// What water and wet ground throw back. A ray leaves each of their places as a mirror would send it and is followed
// through the picture itself, by its depth, until it is behind something: that is what is seen there. What the picture
// does not hold (beside it, behind something) has no answer: then the water keeps the sky it was drawn with, and a canal
// shows the trees, her and the bridge as they were drawn upside down in it (draw_mirrored in glr_look.c).
// Two passes, glr_rays.c: TRACE finds WHERE in the picture a place of the water looks, at a third of the size; the other
// fetches that from a copy of the picture, letters and all, and lays it on the water. The moon and the lamps are not
// traced: it is worked out where they would be seen.
#ifndef TRACE
uniform sampler2DMS uPicture;
vec3 picture_at(vec2 uv) { // the mean of its samples
    ivec2 px = clamp(ivec2(uv * screen.xy), ivec2(0), ivec2(screen.xy) - 1);
    const int count = IS_LIGHT ? 2 : 4; // as in glr_look.c
    vec3 sum = vec3(0.0);
    for (int i = 0; i < count; i++) sum += texelFetch(uPicture, px, i).rgb;
    return sum / float(count);
}
#endif
#ifdef VERTEX
out vec2 vUv;
flat out vec2 vShine; // how bright each of her eyes is in the picture, 0 when something covers it
void main() {
    vShine = vec2(0.0);
#ifndef TRACE
    for (int i = 0; i < 2 && her.w > 0.0; i++) {
        vec3 at = eye_on_screen(i), most = vec3(0.0);
        for (int tap = 0; tap < 9; tap++) most = max(most, picture_at((at.xy + vec2(tap % 3, tap / 3) - 1.0) / screen.xy));
        vShine[i] = smoothstep(0.05, 0.60, most.b - most.r) * eyes[i].w;
    }
#endif
    vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
    vUv = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
#else
in vec2 vUv;
flat in vec2 vShine;
uniform sampler2DMS uDepth;
uniform sampler2D uHerForm;
out vec4 outColour;
const int NONE = 0, POND = 1, PUDDLE = 2, STILL = 3, RIVER = 4, WET = 5, GLAZE = 6; // GLAZE: a level wet stone or plank
struct Mirror { int kind; vec3 at; vec2 flow; float strong, bare; }; // bare: of wet ground, without grass

// how far off the picture is there, along the way the camera looks
float far_at(vec2 uv) {
    float z = texelFetch(uDepth, clamp(ivec2(uv * screen.xy), ivec2(0), ivec2(screen.xy) - 1), 0).r * 2.0 - 1.0;
    return 2.0 * ORBIT_FAR_M * ORBIT_NEAR_M / (ORBIT_FAR_M + ORBIT_NEAR_M - z * (ORBIT_FAR_M - ORBIT_NEAR_M));
}
vec3 place_at(vec2 uv) {
    vec2 off = (uv - 0.5) * screen.xy / screen.z;
    return eye.xyz + (fwd.xyz + right.xyz * off.x + up.xyz * off.y) * far_at(uv);
}
// Is the thing there level and flat for a hand's breadth? Grass and leaves are not
bool is_level(vec2 uv, vec3 at, float far) {
    vec2 by = max(0.022 * screen.z / far, 3.0) / screen.xy;
    vec3 l = place_at(uv - vec2(by.x, 0.0)), r = place_at(uv + vec2(by.x, 0.0)), d = place_at(uv - vec2(0.0, by.y)), u = place_at(uv + vec2(0.0, by.y));
    if (length(l + r - 2.0 * at) > 0.016 || length(u + d - 2.0 * at) > 0.016) return false;
    return normalize(cross(r - l, u - d)).z > 0.93;
}
// what mirrors at that place of the picture
Mirror mirror_at(vec2 uv) {
    vec2 off = (uv - 0.5) * screen.xy / screen.z;
    vec3 way = fwd.xyz + right.xyz * off.x + up.xyz * off.y;
    float far = far_at(uv);
    vec3 at = eye.xyz + way * far;
    Mirror none = Mirror(NONE, at, vec2(0.0), 0.0, 0.0);
    if (way.z > -0.02) return none;
    if (pond.z > 0.0) { // it is a hole in the land: what is seen there lies behind it, or it hides it
        float to = (water_z() - eye.z) / way.z;
        if (far > to - 0.01 && pond_at(eye.xy + way.xy * to) < 1.0) return Mirror(POND, eye.xyz + way * to, vec2(0.0), 1.0, 1.0);
    }
    if (flood.y > 0.0) { // so is a puddle, but it lies as high as the land round it
        vec3 top = on_puddle(way);
        if (far > dot(top - eye.xyz, fwd.xyz) + 0.05 && puddle_at(top.xy) > 0.0) return Mirror(PUDDLE, top, vec2(0.0), 1.0, 1.0);
    }
    if (counts.w == 0) {
        vec4 water = water_at(at.xy);
        if (water.x < -0.11 && flood.z <= 0.0) return none; // PERF: most of the picture; no bank is more ragged
        float bed = height_at(at.xy), level = bed + water.x;
        water.x = frayed(to_world(at.xy), water.x);
        if (water.x > 0.0 && at.z < level + 0.03 && level > origin.w + 0.05) {
            bool is_still = length(water.yz) < STILL_MPS;
            vec3 top = at + way * ((level - at.z) / way.z);
            return Mirror(is_still ? STILL : RIVER, top, water.yz, smoothstep(0.0, 0.15, water.x) * (is_still ? 1.0 : 0.6), 1.0);
        }
    }
    if (flood.z > 0.0 && abs(at.z - height_at(at.xy)) < 0.05) {
        float bare = 1.0 - smoothstep(0.05, 0.4, tuft_at(at.xy, vec2(0.0)).r);
        float wet = smoothstep(0.1, 0.8, rain_on(at.xy).x);
        if (wet > 0.0) return Mirror(WET, at, vec2(0.0), wet, bare);
    }
    if (wetness.w > 0.0 && !is_somebody(uHerForm, uDepth, uv * screen.xy)) {
        float wet = wet_thing(false, at, vec3(0.0, 0.0, 1.0));
        if (wet > 0.0 && is_level(uv, at, far)) return Mirror(GLAZE, at, vec2(0.0), wet, 1.0);
    }
    return none;
}

vec3 normal_of(Mirror m, float px_m) { // of its waves
    vec2 place = to_world(m.at.xy);
    if (m.kind == WET) { // it lies as rough as earth does
        vec2 rough = vec2(rough_at(place, 2.3), rough_at(place + 7.0, 2.3)) - 0.5;
        return normalize(vec3(rough * 0.16, 1.0));
    }
    vec2 slope = swell_slope(place, screen.w);
    if (m.kind == RIVER) { // the threads that wild_land.glsl draws, as ridges
        float speed = length(m.flow), here = threads(place, m.flow / speed, speed, px_m);
        const float STEP_M = 0.06;
        slope = vec2(threads(place + vec2(STEP_M, 0.0), m.flow / speed, speed, px_m), threads(place + vec2(0.0, STEP_M), m.flow / speed, speed, px_m)) - here;
        slope *= 1.4 / STEP_M;
    }
    // the small ones that the swell carries: they break the picture into pieces and leave it where it is
    vec2 lies = vec2(dot(place, right.xy), 2.2 * dot(place, normalize(fwd.xy)));
    vec2 fine = 0.075 * (vec2(rough_at(lies + vec2(0.11, 0.17) * screen.w, 5.0), rough_at(lies - vec2(0.13, 0.15) * screen.w, 5.0)) - 0.5);
    // seen this flat, a small tilt moves the image far; and no wind raises a swell on a puddle
    float calm = m.kind == POND && is_canal() || m.kind == PUDDLE ? mix(0.12, 0.5, smoothstep(0.5, 8.0, length(wind.zw))) : m.kind == STILL ? mix(0.30, 1.0, smoothstep(0.5, 6.0, length(wind.zw))) : 1.0;
    float rings = m.kind == RIVER ? 0.25 : m.kind == PUDDLE ? 0.16 : 0.6; // a finger of water carries no high wave
    return normalize(vec3(calm * (fine - slope * 0.009) - rings * wave_slope(m.at.xy), 1.0));
}

#ifdef TRACE
const float REACH_M = 6.0, FAR_REACH_M = 14.0; // how far a ray is followed; the far one over a canal and a street, to what stands behind them
const float THICK_M = 0.30; // how thick what it meets is taken to be

vec2 on_picture(vec4 at) { return at.xy / at.w * 0.5 + 0.5; }
// where in the picture the ray meets something; z: how sure that is, 0..1. has_sky: the water was drawn with the sky in it
vec3 met_by(vec3 from, vec3 ray, float jitter, int steps, bool goes_far, bool has_sky) {
    vec4 start = to_screen * vec4(from, 1.0), going = to_screen * vec4(ray, 0.0);
    vec3 perhaps = vec3(0.0); // the last it may have met
    float leaves_m = (start.w - start.y) / max(going.y - going.w, 1e-3); // after so far it is over the upper edge of the picture
    float reach = goes_far ? min(FAR_REACH_M, leaves_m) : min(REACH_M, 2.6 * ORBIT_HALF_VIEW * start.w), was_m = 0.0;
    for (int i = 0; i < steps; i++) {
        float along = reach * pow((float(i) + jitter) / float(steps), 1.4);
        vec4 at = start + going * along;
        vec2 uv = on_picture(at);
        if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) break;
        float behind = at.w - far_at(uv);
        if (behind > 0.0 && behind < THICK_M + along - was_m) {
            float before = was_m, after = along;
            for (int k = 0; k < 4; k++) { // where it went in
                float middle = 0.5 * (before + after);
                at = start + going * middle;
                if (at.w > far_at(on_picture(at))) after = middle; else before = middle;
            }
            at = start + going * after;
            uv = on_picture(at);
            float off = at.w - far_at(uv);
            if (off < 0.10 + 0.35 * along) { // else it passes behind something thin near by; far off one had rather see the side that is known
                vec2 edge = smoothstep(vec2(0.0), vec2(0.10), min(uv, 1.0 - uv));
                perhaps = vec3(uv, edge.x * edge.y * (1.0 - smoothstep(0.7, 1.0, along / (goes_far ? FAR_REACH_M : reach))));
                // the air over a canal is full of petals: there it goes on past them to what it surely meets
                if (!is_canal() || off < 0.10 + 0.03 * along) return perhaps;
            }
        }
        was_m = along;
    }
    if (perhaps.z > 0.0 || !goes_far || is_canal()) return perhaps;
    // Nothing near: what is farther off than that (houses, the sky, a bolt) lies where the ray points, wherever it began.
    vec2 uv = on_picture(going);
    if (going.w <= 0.0 || any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))) || far_at(uv) < FAR_REACH_M) return perhaps;
    if (has_sky && far_at(uv) > 0.8 * ORBIT_FAR_M) return perhaps;
    vec2 edge = smoothstep(vec2(0.0), vec2(0.10), min(uv, 1.0 - uv));
    return vec3(uv, edge.x * edge.y);
}
// The lamps in what is wet: from the foot of each a long streak comes towards whoever looks, wider the farther it is, for
// every grain of the ground throws it a little elsewhere. rough: 1 earth, 0 water
float streaks_at(vec3 pos, float rough) {
    float sum = 0.0;
    for (int i = 0; i < lamp_count.x; i++) {
        if (lamp_now[i].w <= 0.0 || (i < LAMPS_WITH_SHADOW && lamp_door[i].z > 0.0)) continue; // a door is a wall of light: the ray itself finds it
        vec3 to = lamp_now[i].xyz - pos;
        float aside = dot(to.xy, right.xy), before = dot(to.xy, normalize(fwd.xy)), long_ = 0.7 + 0.6 * clamp(to.z, 0.0, 2.0);
        if (before < -0.2 || before > 5.0 * long_) continue;
        float wide = mix(0.05, 0.10, rough) + 0.05 * before;
        float light = lamp_now[i].w * exp(-aside * aside / (wide * wide) - before / long_) * smoothstep(-0.2, 0.25, before);
        if (light < 0.004) continue;
        if (i < LAMPS_WITH_SHADOW) light *= lamp_free(i, pos + vec3(0.0, 0.0, 0.05), lamp_now[i].xyz);
        sum += light;
    }
    return sum;
}
void main() {
    outColour = vec4(0.0);
    Mirror m = mirror_at(vUv);
    outColour.z = -1.0; // for the second pass: nothing mirrors here
    if (m.kind == NONE) return;
    if (m.kind == GLAZE) { // PERF: no ray is followed: what counts in it is worked out in glazed()
        outColour = vec4(0.0, 0.0, 0.0, -m.strong); // w below 0 tells the second pass
        return;
    }
    vec3 way = m.at - eye.xyz;
    float far = length(way), px_m = far / screen.z;
    way /= far;
    seen_from_m = far;
    vec2 ring = m.kind == WET ? vec2(0.0) : wave_slope(m.at.xy);
    vec3 ray = reflect(way, normal_of(m, px_m));
    ray.z = max(ray.z, 0.05);
    // By eye: true water gives back a fiftieth where one looks down on it, and one would see nothing. It does grow at a flat angle.
    float flat_ = 1.0 - max(-way.z, 0.0), gives = m.strong * m.bare * min((m.kind == PUDDLE ? 0.85 : 0.55) + 1.4 * flat_ * flat_, 1.0);
    // PERF: wet earth shows no more than where a light is; and seen from high up a ray soon meets what stands there, while
    // over the water it runs far (with 12 steps there her eyes are missed, with 8 from high up the stone lantern)
    float most = mix(14.0, 10.0, smoothstep(0.57, 0.67, -way.z));
    bool in_canal = m.kind == POND && is_canal(), goes_far = in_canal || m.kind == PUDDLE || m.kind == WET || m.kind == STILL; // a boat on the lake, and the hills behind it
    float least = 6.0;
    if (goes_far) least = 10.0, most = 18.0;
    int steps = int((m.kind == WET ? 0.6 : 1.0) * mix(least, most, quality[QUALITY_TRACED]) + 0.5);
    // over a canal and a puddle all begin alike: the edge of what stands in it stays clean
    float begins = in_canal || m.kind == PUDDLE ? 0.85 : 0.7 + 0.3 * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    vec3 met = met_by(m.at + vec3(0.0, 0.0, 0.02), normalize(ray), begins, steps, goes_far, m.kind == STILL);
    float shown = met.z * (in_canal ? 1.0 : gives); // the rest of a canal is filled by canal_image
    if (shown <= 0.0 && !in_canal && (m.kind == WET || dot(ring, ring) < 0.000025)) shown = -0.5; // it mirrors, but only the sky and the moon
    outColour = vec4(met.z > 0.0 ? met.xy - vUv : vec2(0.0), shown, streaks_at(m.at, m.kind == WET ? 1.0 : 0.0) * m.strong * mix(0.4, 1.0, m.bare));
}
#else
uniform sampler2D uGlow;  // what TRACE has found
uniform vec2 uFoundPx;    // so much of it is in use
vec4 found_at(vec2 uv) { return textureLod(uGlow, clamp(uv * uFoundPx, vec2(0.5), uFoundPx - 0.5) / vec2(textureSize(uGlow, 0)), 0.0); }
// The lanterns and lit doors in a wet stone: each where a mirror would show it, and a faint streak over and under it
vec3 lanterns_in(vec3 pos, vec3 way) {
    vec2 ahead = normalize(way.xy);
    float up_m = -way.z / length(way.xy); // for each metre that the image lies before the lamp
    vec3 sum = vec3(0.0);
    for (int i = 0; i < lamp_count.x; i++) {
        if (lamp_now[i].w <= 0.0) continue;
        vec3 to = lamp_now[i].xyz - pos;
        float before = dot(to.xy, ahead), aside = dot(to.xy, vec2(ahead.y, -ahead.x)), high = before * up_m - to.z;
        if (before < 0.0 || before > 6.0) continue;
        bool is_door = i < LAMPS_WITH_SHADOW && lamp_door[i].z > 0.0;
        vec2 half_m = is_door ? vec2(0.60, 0.85) : vec2(0.15, 0.21), at = vec2(aside, high) / half_m;
        float shape = is_door ? smoothstep(1.04, 0.96, max(abs(at.x), abs(at.y))) : smoothstep(1.15, 0.85, length(at));
        vec2 bars = abs(fract(vec2(aside, high) / vec2(0.30, 0.24)) - 0.5); // of the door; a lantern has its ribs
        shape *= is_door ? smoothstep(0.42, 0.37, max(bars.x, bars.y)) * 0.55 : 0.55 + 0.45 * sin(high * 150.0);
        float streak = 0.10 * exp(-aside * aside / (half_m.x * half_m.x) - abs(high) / 0.7);
        sum += min(lamp_now[i].w, 1.0) * ((is_door ? 0.40 : 1.0) * vec3(1.90, 0.95, 0.32) * shape + WARM * streak);
    }
    return sum;
}
// A wet stone or plank is a dark mirror: the lanterns and lit doors stand in it, and the sky where nothing else does.
// Asked at the middle of a sign: the image is made of signs.
vec3 glazed(vec3 at) {
    vec3 way = normalize(at - eye.xyz);
    vec2 place = to_world(at.xy);
    float even = 0.35 + 1.1 * rough_at(vec2(dot(place, right.xy) * 4.0, dot(place, normalize(fwd.xy))), 2.3); // the film is not
    vec3 sky_ = sky_colour(vec3(way.xy, -way.z)) * (0.06 + 0.45 * pow(1.0 + way.z, 3.0)); // by eye, as for the water below
    way.z += (rough_at(place * 3.0, 2.3) - 0.5) * 0.03;
    return even * (sky_ + 2.4 * lanterns_in(at, way)) * world_left();
}
// The moon. The camera never looks towards the true one: its image is hung where the camera can see it, but it is there only
// when the moon is up, as strong and as full as that is. Calm water shows a disc; where the water moves each wave throws its
// own glint, and they stand in a road towards whoever looks.
// While the clouds part it waits until they have parted before the true one.
float moon_is_free() { return clouds.w > 0.0 ? 1.0 - clouds.z * (1.0 - parted(her.xy + to_light.xy * CLOUD_BASE_M / max(to_light.z, 0.05))) : 1.0; }
float moon_shines() { return strike.w > 0.0 || burns.y > 0.0 ? 0.0 : moon_is_free() * to_light.w * smoothstep(0.02, 0.15, to_light.z) * (1.0 - direct.w) * step(0.01, distance(to_light.xyz, to_sun.xyz)); }
vec2 from_moon(vec2 uv) { return ((uv - 0.5) * screen.xy / screen.z - moon.xy) / on_rings.w; } // 1: its rim
float disc(vec2 off) { // with its seas, and dark where the sun does not reach it
    float far2 = dot(off, off), full = dot(to_sun.xyz, to_light.xyz); // -1: the sun stands behind whoever looks
    float lit = dot(vec3(off, sqrt(max(1.0 - far2, 0.0))), vec3(sqrt(max(1.0 - full * full, 0.0)), 0.0, -full));
    float seas = smoothstep(0.35, 0.75, 0.5 + 0.3 * sin(off.x * 3.1 + 1.7 * sin(off.y * 2.3 + 0.4)) + 0.25 * sin(off.y * 3.7 - off.x * 1.3 + 2.0));
    return mix(0.45, 1.0, seas) * smoothstep(-0.05, 0.12, lit) * smoothstep(1.0, 0.92, far2);
}
// moves: how much the water does; beat: 0..1, how much the wave of this sign turns to the moon just now
float moon_in(vec2 off, vec2 slope, float moves, float beat) {
    float below = max(-off.y, 0.0), wide = 0.75 + 0.12 * below;
    float road = exp(-off.x * off.x / (wide * wide)) * smoothstep(1.2, 0.2, off.y) * exp(-0.13 * below);
    float glint = road * smoothstep(1.0 - 0.75 * road, 1.15 - 0.75 * road, beat) * 1.5;
    return max(disc(off + slope * (4.0 + 60.0 * moves)) * (1.0 - smoothstep(0.25, 0.8, moves)), glint * smoothstep(0.02, 0.6, moves + 0.22));
}
// What a canal shows where no ray has met anything: the upside down drawing. A wave shows at its place what lies a little
// beside in that. spot: the middle of a sign
bool is_canal_at(vec2 uv) {
    vec2 off = (uv - 0.5) * screen.xy / screen.z;
    vec3 way = fwd.xyz + right.xyz * off.x + up.xyz * off.y;
    float to = (water_z() - eye.z) / way.z;
    return way.z < 0.0 && all(greaterThan(uv, vec2(0.0))) && all(lessThan(uv, vec2(1.0))) && far_at(uv) > to - 0.01 && pond_at(eye.xy + way.xy * to) < 1.0;
}
const float BENDS_PX = 0.55; // of what a true mirror would turn aside; by eye, or no tree could be known
vec3 canal_image(vec3 spot, vec2 across, vec2 ahead, float px_m) {
    vec4 at = to_screen * vec4(spot, 1.0);
    vec2 uv = at.xy / at.w * 0.5 + 0.5, bends = normal_of(Mirror(POND, spot, vec2(0.0), 1.0, 1.0), px_m).xy;
    vec2 by = BENDS_PX * 2.0 * screen.z * vec2(0.3 * dot(bends, across), dot(bends, ahead)) / screen.xy;
    if (is_canal_at(uv + by)) uv += by;
    vec3 image = vec3(0.0);
    for (int i = 0; i < 4; i++) image += 0.25 * picture_at(uv + vec2(float(i & 1) * 4.0 - 2.0, float(i) * 3.0 - 4.5) / screen.xy);
    return image;
}
const float DARK_SIDE = 0.28; // of the light on the other side of a wave
void main() {
    ivec2 texel = ivec2(vUv * uFoundPx);
    vec4 found = texelFetch(uGlow, texel, 0), round_ = found_at(vUv);
    vec2 off = from_moon(vUv);
    float moon = off.y < 1.6 && abs(off.x) < 3.5 ? moon_shines() : 0.0;
    // PERF: most of a picture ends here, before it is asked what lies there
    if (round_.z <= -0.99 || round_.z <= -0.45 && round_.w < 0.004 && moon <= 0.0) discard;
    found.z = max(found.z, 0.0);
    if (found.w < 0.0) { // a glaze, and so wet
        if (is_somebody(uHerForm, uDepth, vUv * screen.xy)) discard;
        vec3 at = place_at(vUv), across = vec3(right.xy, 0.0), ahead = vec3(normalize(fwd.xy), 0.0);
        float px_m = length(at - eye.xyz) / screen.z;
        vec2 cell_m = vec2(0.026, 0.050) * exp2(max(ceil(log2(px_m / 0.0045)), 0.0));
        vec2 grid = vec2(dot(to_world(at.xy), across.xy), dot(to_world(at.xy), ahead.xy)) / cell_m, in_cell = grid - floor(grid), aside = (0.5 - in_cell) * cell_m;
        uint own = hash_at(ivec2(floor(grid)), 119u);
        float ink = sign_ink(one_of((own & 4u) == 0u ? FOUR(3, 24, 40, 56) : FOUR(6, 5, 46, 32), own >> 5), in_cell, cell_m.x / px_m); // # 8 H X & % N @
        outColour = vec4(glazed(at + across * aside.x + ahead * aside.y) * ink, 0.80) * -found.w; // over the stone's own signs, which go dark
        return;
    }
    Mirror m = mirror_at(vUv);
    if (m.kind == NONE) discard;
    float px_m = length(m.at - eye.xyz) / screen.z;
    seen_from_m = px_m * screen.z;
    vec2 place = to_world(m.at.xy), across = right.xy, ahead = normalize(fwd.xy);
    if (m.kind == RIVER && river_stone(place).x > 0.0) discard;
    // from the middle of the texel on the image runs the other way up: so it is as sharp as the picture
    vec2 middle = (vec2(texel) + 0.5) / uFoundPx, hit = middle + found.xy + (vUv - middle) * vec2(1.0, -1.0), px = 1.0 / screen.xy;
    bool is_wet = m.kind == WET, in_canal = m.kind == POND && is_canal(), is_clear = in_canal || m.kind == PUDDLE;
    vec3 image = vec3(0.0);
    if (found.z > 0.0 && is_wet) for (int i = 0; i < 4; i++) image += 0.25 * picture_at(hit + px * vec2(float(i & 1) * 4.0 - 2.0, float(i) * 12.0 - 18.0));
    else if (found.z > 0.0) image = picture_at(hit);
    // The sign belongs to its place on the water and never changes; light runs through the signs.
    vec2 cell_m = is_wet ? vec2(0.036, 0.090) : vec2(0.046, 0.086);
    // signs of canal and puddle are small close by too: they are the grain of a picture, and large ones look like paving
    cell_m *= is_clear ? exp2(ceil(log2(max(px_m, 0.0008) / 0.0065))) : exp2(max(ceil(log2(px_m / 0.0100)), 0.0));
    if (is_clear) cell_m.y *= cell_stretch(m.at);
    vec2 grid = vec2(dot(place, across), dot(place, ahead)) / cell_m;
    if (is_wet) grid.y += 7.0 * chance(hash_u(uint(int(floor(grid.x)) + 65536)), 0u); // no rows: they made a mat of it
    vec2 cell = floor(grid), at = grid - cell;
    uint own = hash_at(ivec2(cell), 117u);
    vec2 aside = (0.5 - at) * cell_m;
    if (is_wet) { // runs of water between the crumbs, long towards the eye
        float grain_ = 0.6 * rough_at(vec2(dot(place, across) * 5.0, dot(place, ahead) * 0.9), 6.0) + 0.4 * rough_at(place, 1.3);
        float ink = sign_ink(one_of((own & 4u) == 0u ? FOUR(92, 1, 27, 40) : FOUR(8, 9, 92, 3), own >> 5), at, cell_m.x / px_m); // | ! ; H ( ) | #
        float film = smoothstep(0.24, 0.52, grain_), sign_ = ink * (0.5 + chance(own, 16u));
        image *= smoothstep(0.02, 0.12, luminance(image)); // earth is too rough to show what is dim, as a night sky
        // the streak of a lamp is light on the water that covers the earth, and the signs in it glitter
        outColour = vec4(image * found.z * mix(2.7, 0.9, direct.w) * sign_ * film + WARM * round_.w * 3.8 * sign_ * (0.12 + 0.88 * film) * world_left(true), 0.0);
        return;
    }
    float ink = sign_ink(one_of((own & 4u) == 0u ? FOUR(3, 24, 40, 56) : FOUR(56, 5, 46, 11), own >> 5), at, cell_m.x / px_m); // # 8 H X X % N +
    vec3 seen = image * found.z * mix(0.55, 1.45, ink);
    if (in_canal && found.z < 1.0) seen += canal_image(m.at + vec3(across * aside.x + ahead * aside.y, 0.0), across, ahead, px_m) * (1.0 - found.z) * mix(0.18, 1.9, ink);
    seen += WARM * round_.w * (0.12 + 1.5 * ink) * smoothstep(0.35, 0.75, swell(place * 1.7, screen.w) + 0.5 * (chance(own, 16u) - 0.5)) * world_left(true); // the swell breaks it
    // Her eyes are a pixel or two from afar: the way found for nine pixels at once misses them, so it is worked out where they mirror.
    for (int i = 0; i < 2; i++) {
        if (vShine[i] <= 0.0) continue;
        vec4 under = to_screen * vec4(eyes[i].xy, 2.0 * m.at.z - eyes[i].z, 1.0);
        float off_px = distance(vUv * screen.xy, (under.xy / under.w * 0.5 + 0.5) * screen.xy) / max(1.0, 0.012 / px_m);
        seen += (EYE_LIGHT + vec3(0.10, 0.25, 0.25)) * vShine[i] * smoothstep(1.5, 0.5, off_px) * m.strong;
    }
    vec3 spot = m.at + vec3(across * aside.x + ahead * aside.y, 0.0);
    vec2 ring = wave_slope(spot.xy);
    float steep = length(ring), hides = in_canal ? 1.0 : (m.kind == PUDDLE ? 0.92 : m.kind == STILL ? 0.85 : 0.65) * found.z;
    // Light comes over the water from the far left: one side of a wave shows it, the other is dark. Each cell has one light: most of
    // it is in the sign, so a ring is a run of them.
    vec2 lit_from = 0.86 * ahead - 0.50 * across;
    float strong = m.kind == RIVER || m.kind == PUDDLE ? 0.4 : 1.0, least = m.kind == RIVER ? 0.09 : 0.012, front = strong * smoothstep(least, least + 0.13, dot(ring, lit_from));
    float back = strong * smoothstep(least, least + 0.13, -dot(ring, lit_from)), wave_ink = max(front, back) > 0.0 ? sign_ink(one_of(FOUR(94, 29, 13, 94), own >> 9), at, cell_m.x / px_m) : 0.0; // ~ = - ~, as all water
    float line = max(front, DARK_SIDE * back) * wave_ink; // the dark side has its signs too, faint ones
    if (line > 0.0 || front > 0.0) {
        vec3 from = normalize(spot - eye.xyz) * vec3(1.0, 1.0, -1.0);
        seen += sky_in_water(sky_shown(from, ring), vec3(0.62, 1.12, 0.98), vec3(0.35, mix(0.030, 0.060, direct.w), 1.0)) * ((in_canal ? 0.35 : 0.12) * front + (in_canal ? 6.0 : 3.6) * line) * world_left();
    }
    hides = max(hides, 0.60 * strong * smoothstep(least, least + 0.13, -dot(wave_slope(m.at.xy), lit_from)));
    if (moon > 0.0) {
        vec4 there = to_screen * vec4(spot, 1.0);
        vec2 slope = normal_of(Mirror(m.kind, spot, m.flow, 1.0, 1.0), px_m).xy;
        float moves = m.kind == RIVER ? 1.0 : smoothstep(0.012, 0.07, steep), sign_moon, body = disc(from_moon(there.xy / there.w * 0.5 + 0.5)) * (1.0 - smoothstep(0.1, 0.5, moves));
        float beat = 0.5 + 0.5 * sin(screen.w * (1.7 + 2.1 * chance(own, 0u)) + 44.0 * chance(own, 8u) + 60.0 * slope.y);
        sign_moon = moon_in(from_moon(there.xy / there.w * 0.5 + 0.5), vec2(dot(slope, across), dot(slope, ahead)), moves, beat);
        seen += vec3(1.0, 0.94, 0.80) * moon * (1.0 - 0.8 * (in_canal ? 1.0 : found.z)) * (0.08 * body + 1.9 * sign_moon * ink) * world_left();
    }
    outColour = vec4(seen, hides);
}
#endif
#endif
