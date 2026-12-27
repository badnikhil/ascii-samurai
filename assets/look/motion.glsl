// Motion blur, over the finished picture: while the shutter is open what moves draws a streak. Three steps: SPEED finds how
// long the streak of every pixel is, FASTEST the longest one near each tile, and the last draws them.
#ifdef VERTEX
out vec2 vUv;
void main() {
    vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
    vUv = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
#else
in vec2 vUv;
uniform sampler2D uSharp, uHerWay, uStreaks, uFastest;
uniform vec4 uShutter; // open so much of the time since the picture before; 1 / the seconds it is open; the longest streak, pixels

#if defined SPEED
uniform sampler2D uHerForm;
uniform sampler2DMS uDepth;
uniform vec4 uScreenBefore[4]; // to_screen of the picture before
uniform vec3 uMovedOrigin;     // from the origin then to that of now
out vec4 outStreak; // right and up, pixels; 1 / how far off, 1 / m
const vec2 FAST_MPS = vec2(2.2, 4.0); // across the picture: slower than the first (she walks, the camera with her) all stays sharp
void main() {
    ivec2 at = ivec2(gl_FragCoord.xy);
    float per_m = nearness(uDepth, at, 0), deep_m = 1.0 / max(per_m, 1e-3);
    vec2 way;
    if (is_somebody(uHerForm, uDepth, gl_FragCoord.xy)) {
        way = texelFetch(uHerWay, at, 0).xy;
    } else { // the land stands still: the camera alone moves it
        vec2 off = (gl_FragCoord.xy - 0.5 * screen.xy) / screen.z;
        vec3 place = eye.xyz + (fwd.xyz + right.xyz * off.x + up.xyz * off.y) * deep_m;
        vec4 before = mat4(uScreenBefore[0], uScreenBefore[1], uScreenBefore[2], uScreenBefore[3]) * vec4(place + uMovedOrigin, 1.0);
        way = before.w > 0.0 ? gl_FragCoord.xy - (before.xy / before.w * 0.5 + 0.5) * screen.xy : vec2(0.0);
    }
    vec2 streak = way * uShutter.x;
    float px = length(streak), mps = px * uShutter.y * deep_m / screen.z;
    streak *= smoothstep(FAST_MPS.x, FAST_MPS.y, mps) * min(1.0, uShutter.z / max(px, 1e-3));
    outStreak = vec4(streak, per_m, 0.0);
}

#elif defined FASTEST
out vec2 outStreak;
void main() {
    int reach = int(ceil(0.5 * uShutter.z));
    ivec2 first = ivec2(gl_FragCoord.xy) * TILE_PX, last = ivec2(screen.xy) - 1;
    vec3 fastest = vec3(0.0); // z: its length, squared
    // PERF: one pixel of 64, each row begins elsewhere: a thin streak crosses one of them. Every other one each way took 3 ms
    for (int y = 0; y < TILE_PX + 2 * reach; y += 8)
        for (int x = (y / 8 * 3) % 8; x < TILE_PX + 2 * reach; x += 8) {
            vec2 streak = texelFetch(uStreaks, clamp(first + ivec2(x, y) - reach, ivec2(0), last), 0).xy;
            float long_ = dot(streak, streak);
            if (long_ > fastest.z) fastest = vec3(streak, long_);
        }
    outStreak = fastest.xy;
}

#else
out vec4 outColour;
const float TAPS = 32.0;
void main() {
    ivec2 at = ivec2(vUv * screen.xy), last = ivec2(screen.xy) - 1;
    vec4 here = texelFetch(uStreaks, at, 0);
    vec2 fastest = textureLod(uFastest, vUv, 0.0).xy;
    vec3 light = texelFetch(uSharp, at, 0).rgb;
    float own_px = 0.5 * length(here.xy);
    if (dot(fastest, fastest) > 1.0) {
        vec2 own = own_px > 0.5 ? here.xy : fastest;
        float grain = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
        vec4 sum = vec4(light, 1.0) / max(own_px, 1.0); // the longer the streak, the less of the thing in one place
        for (float i = 0.0; i < TAPS; i++) {
            vec2 off = (mod(i, 2.0) < 1.0 ? fastest : own) * ((i + grain) / TAPS - 0.5);
            ivec2 from = clamp(at + ivec2(round(off)), ivec2(0), last);
            vec4 there = texelFetch(uStreaks, from, 0);
            float away = length(off), its_px = 0.5 * length(there.xy);
            float before_it = clamp(0.5 + (there.z / max(here.z, 1e-4) - 1.0) * 20.0, 0.0, 1.0); // 1: it is the nearer one by some 3 %
            // either its streak lies over this pixel, or this pixel is on the move and lets it be seen
            float share = before_it * step(away, its_px) / max(its_px, 1.0) + (1.0 - before_it) * step(away, own_px) / max(own_px, 1.0);
            sum += vec4(texelFetch(uSharp, from, 0).rgb, 1.0) * share;
        }
        light = sum.rgb / sum.a;
    }
    outColour = on_screen(light, gl_FragCoord.xy);
}
#endif
#endif
