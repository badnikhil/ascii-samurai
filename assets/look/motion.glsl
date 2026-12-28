// Motion blur, over the finished picture: while the shutter is open what moves draws a streak. Three steps: SPEED finds how
// long the streak of every pixel is, FASTEST the longest one near each tile, and the last draws them.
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
uniform sampler2D uSharp, uHerWay, uStreaks, uFastest;
uniform vec4 uShutter; // open so much of the time since the picture before; 1 / the seconds it is open; the longest streak, pixels

#if defined SPEED
uniform sampler2D uHerForm;
uniform sampler2DMS uDepth;
uniform vec4 uScreenBefore[4]; // to_screen of the picture before
uniform vec3 uMovedOrigin;     // from the origin then to that of now
out vec4 outStreak; // right and up, pixels; 1 / how far off, 1 / m; 1: somebody or the horse, no streak over it
const vec2 FAST_MPS = vec2(2.2, 4.0); // across the picture: slower than the first (she walks, the camera with her) all stays sharp
const float BEFORE_IT_M = 8.0;
void main() {
    ivec2 at = ivec2(gl_FragCoord.xy);
    float per_m = nearness(uDepth, at, 0), deep_m = 1.0 / max(per_m, 1e-3);
    vec2 way;
    vec4 its_way = texelFetch(uHerWay, at, 0);
    // the horse, and the blades of grass close before it: as streaks they made its legs look like glass
    bool is_horse = its_way.z > 0.0 && per_m > 0.98 * its_way.z && 1.0 / its_way.z - deep_m < BEFORE_IT_M;
    bool is_one = is_somebody(uHerForm, uDepth, gl_FragCoord.xy);
    if (is_horse || is_one) {
        way = its_way.xy;
    } else { // the land stands still: the camera alone moves it
        vec2 off = (gl_FragCoord.xy - 0.5 * screen.xy) / screen.z;
        vec3 place = eye.xyz + (fwd.xyz + right.xyz * off.x + up.xyz * off.y) * deep_m;
        vec4 before = mat4(uScreenBefore[0], uScreenBefore[1], uScreenBefore[2], uScreenBefore[3]) * vec4(place + uMovedOrigin, 1.0);
        way = before.w > 0.0 ? gl_FragCoord.xy - (before.xy / before.w * 0.5 + 0.5) * screen.xy : vec2(0.0);
    }
    vec2 streak = way * uShutter.x;
    float px = length(streak), mps = px * uShutter.y * deep_m / screen.z;
    streak *= smoothstep(FAST_MPS.x, FAST_MPS.y, mps) * min(1.0, uShutter.z / max(px, 1e-3));
    outStreak = vec4(streak, per_m, is_horse || is_one ? 1.0 : its_way.w);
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
const float TAPS_MOST = 32.0, TAPS_LEAST = 8.0;
const float WIDE = 6.0;                    // of the letters
const vec2 LETTERS_FROM = vec2(4.0, 8.0);  // pixels of streak in a picture 1080 high: with less the letters of the things can still be read
struct Streak {
    vec3 light;
    vec2 way;       // pixels, from end to end; that of what passes over the place, where it stands still itself
    bool is_moving; // it is the place itself that moves
};
// is_light_seen: else only the way is asked for, and light is what is sharp there
Streak streak_at(vec2 px, bool is_light_seen) {
    ivec2 at = ivec2(px), last = ivec2(screen.xy) - 1;
    vec4 here = texelFetch(uStreaks, at, 0);
    vec2 fastest = textureLod(uFastest, px / screen.xy, 0.0).xy;
    vec3 light = texelFetch(uSharp, at, 0).rgb;
    // never a streak itself: in a blow her sleeves became dots that one saw through
    if (here.w > 0.0) return Streak(light, vec2(0.0), false);
    float own_px = 0.5 * length(here.xy);
    bool is_moving = own_px > 0.5;
    float shown_px = LETTERS_FROM.x * screen.y / 1080.0; // PERF: a shorter one changes nothing
    if (max(dot(fastest, fastest), dot(here.xy, here.xy)) <= shown_px * shown_px) return Streak(light, vec2(0.0), false);
    vec2 own = is_moving ? here.xy : fastest;
    if (is_moving && !is_light_seen) return Streak(light, own, true); // PERF: its way is known without a look round
    float longest = max(length(own), length(fastest)), taps = floor(clamp(longest, TAPS_LEAST, is_light_seen ? TAPS_MOST : 0.5 * TAPS_MOST));
    float grain = fract(52.9829189 * fract(dot(px, vec2(0.06711056, 0.00583715))));
    vec4 sum = vec4(light, 1.0) / max(own_px, 1.0); // the longer the streak, the less of the thing in one place
    float passing = 0.0; // the share of others that pass over a place that stands still
    for (float i = 0.0; i < taps; i++) {
        vec2 off = (mod(i, 2.0) < 1.0 ? fastest : own) * ((i + grain) / taps - 0.5);
        ivec2 from = clamp(at + ivec2(round(off)), ivec2(0), last);
        vec4 there = texelFetch(uStreaks, from, 0);
        float away = length(off), its_px = 0.5 * length(there.xy);
        float before_it = clamp(0.5 + (there.z / max(here.z, 1e-4) - 1.0) * 20.0, 0.0, 1.0); // 1: it is the nearer one by some 3 %
        // either its streak lies over this pixel, or this pixel is on the move and lets it be seen
        float over = before_it * step(away, its_px) / max(its_px, 1.0);
        if (there.w > 0.5 && dot(off, there.xy) < 0.0) over = 0.0; // a streak of somebody lies behind the part that moves, never before it
        float share = over + (1.0 - before_it) * step(away, own_px) / max(own_px, 1.0);
        sum += vec4(texelFetch(uSharp, from, 0).rgb, 1.0) * share;
        passing += over * step(0.75, before_it); // not she over herself
    }
    return Streak(sum.rgb / sum.a, is_moving ? own : fastest * smoothstep(0.02, 0.10, passing / sum.a), is_moving);
}
void main() {
    vec2 px = vUv * screen.xy, cell = vec2(letter_cell(WIDE).x), middle = cell_middle(px, cell);
    Streak here = streak_at(px, false);
    vec3 light = texelFetch(uSharp, ivec2(px), 0).rgb; // what moves little keeps its own signs
    float long_1080 = length(here.way) * 1080.0 / screen.y;
    if (long_1080 > LETTERS_FROM.x) {
        Streak there = streak_at(middle, true);
        if (there.is_moving != here.is_moving || there.way == vec2(0.0)) there = streak_at(px, true); // the edge of a thing that moves goes through the cell
        // each character is turned the way the streak goes: - becomes a dash of it
        vec2 along = there.way / max(length(there.way), 1e-3), off = px - middle;
        if (along.x < 0.0) along = -along;
        off = vec2(dot(off, along), dot(off, vec2(-along.y, along.x)));
        float ink = letter_ink(letter_level(there.light), LETTERS_STREAK, off, cell);
        light = mix(light, inked(there.light, ink), smoothstep(LETTERS_FROM.x, LETTERS_FROM.y, long_1080));
    }
    outColour = on_screen(light, gl_FragCoord.xy);
}
#endif
#endif
