// Flakes: one letter each, slow, carried by the air and swirled by it. Nothing is kept between two pictures: where a
// flake is follows from its number, the time and how far the wind has blown.
#ifdef VERTEX
uniform int uKind;   // 0 flakes; 1 the few between her and the eye, large and soon past; 2 her breath; 3 what falls off her; 6 the breath of the horse
uniform vec4 uHers;  // her way, m/s; how much of it there is, 0..1. Of kind 4, snow off a bamboo: where from; since when, s
uniform vec3 uAbout; // what the picture is of: she, or what a camera that stands looks at. Of kind 6 the nostrils of the horse, and uDump the way it blows
// the ground under it; how much it was, 0..1. Of kind 5, clods round a print: uHers is where, how far the foot was drawn
// out ahead, since when it stands; uDump the way of the toes, since when it is out (below 0: not yet), its number
uniform vec3 uDump;
uniform vec4 uFlies; // of kind 4: its speed as it set out, and how wide it was
uniform float uBursts, uPhase; // 1: it has struck the ground and flies out all round. Of kind 6: who breathes, 0..1
out vec2 vAt;
flat out vec4 vColour;
flat out float vGlyph;
const float HIGH_M = 9.0;
const float DOT = 14.0, QUOTE = 7.0, STAR = 10.0, PLUS = 11.0, CROSS = 88.0, COLON = 26.0; // code - 32

// the air turns in eddies as wide as a yard: flakes that are near each other go round together
vec3 swirl(vec3 at, float t) {
    vec3 q = at * 0.75;
    return vec3(sin(q.y * 1.3 + q.z * 0.9 + t * 0.70) + 0.5 * sin(q.x * 2.1 - t * 1.13),
                cos(q.x * 1.1 - q.z * 0.8 + t * 0.62) + 0.5 * cos(q.y * 2.3 + t * 0.97),
                0.5 * sin(q.x * 0.9 + q.y * 1.2 + t * 0.81)) * 0.30;
}
void put(vec3 pos, vec2 at, vec3 light, float shows) {
    vColour = vec4(light, shows);
    gl_Position = to_screen * vec4(pos, 1.0);
    gl_Position.xy += at / (0.5 * screen.xy) * gl_Position.w;
}
vec3 hour_light() { return mix(vec3(0.42, 0.52, 0.72), vec3(1.00, 1.04, 1.12), lit_rgb.w); }
// A puff with each breath: out of her scarf or its nostrils, slower and wider as it goes, up and away with the wind; who
// breathes walks out of it.
void breath(vec3 from, vec3 ahead, vec2 corner, uint one, uint two) {
    float runs = smoothstep(1.5, 4.0, length(uHers.xy)), every = mix(2.8, 1.3, runs);
    float age = fract(screen.w / every + uPhase) * every - 0.55 * unit(one), lives = mix(0.7, 1.4, unit(two)), part = age / lives; // it leaves her for half a second
    if (age < 0.0 || part >= 1.0) return;
    vec3 pos = from - uHers.xyz * 0.6 * age;
    vec3 own = vec3(unit(hash_u(two)) + unit(hash_u(two ^ 9u)), unit(hash_u(two ^ 3u)) + unit(hash_u(two ^ 11u)), unit(hash_u(two ^ 5u)) + unit(hash_u(two ^ 13u))) - 1.0; // thick in its middle
    float out_ = 0.26 * (1.0 - exp(-2.5 * age)), wide = 0.018 + 0.085 * age;
    pos += ahead * out_ + own * wide + vec3(wind.zw * 0.05 * age, 0.09 * age) + (uHers.xyz + ahead * 0.2) * 0.25 * (1.0 - exp(-4.0 * age));
    float px_m = screen.z / max(dot(pos - eye.xyz, fwd.xyz), 0.1), tall = max(0.022 + 0.030 * part, 5.0 * screen.y / 1080.0 / px_m) * px_m;
    vGlyph = (one & 1u) == 0u ? 94.0 : (one & 2u) == 0u ? 67.0 : 7.0; // ~ c '
    put(pos, corner * vec2(0.5, 1.0) * 0.5 * tall, hour_light() * 0.85, uHers.w * 0.70 * (1.0 - part) * smoothstep(0.0, 0.08, age));
}
void her_breath(vec2 corner, uint one, uint two) {
    if (her.w < 0.5) return;
    vec3 left_ = normalize(eyes[0].xyz - eyes[1].xyz), ahead = normalize(cross(left_, vec3(0.0, 0.0, 1.0)));
    breath(0.5 * (eyes[0].xyz + eyes[1].xyz) + ahead * 0.10 - vec3(0.0, 0.0, 0.075), ahead, corner, one, two);
}
// Clods that she shakes from her head and her shoulders as she runs
void shed(vec2 corner, uint one, uint two) {
    const float LIVES_S = 0.75;
    float turns = unit(one) + screen.w / LIVES_S, age = fract(turns) * LIVES_S;
    uint again = hash_u(two ^ uint(int(floor(turns))));
    if (unit(again) > uHers.w || her.w < 0.5) return;
    float turn = 6.2832 * unit(hash_u(again)), high = (again & 3u) == 0u ? 1.58 : 1.32, wide = high > 1.5 ? 0.10 : 0.21;
    vec2 aside = vec2(cos(turn), sin(turn));
    vec3 pos = her.xyz + vec3(aside * (wide + 0.35 * age), high + 0.25 * age - 4.9 * age * age) - vec3(uHers.xy * 0.75 * age, 0.0);
    if (pos.z < height_at(pos.xy)) return;
    vGlyph = (one & 1u) == 0u ? STAR : PLUS;
    put(pos, corner * vec2(0.5, 1.0) * mix(5.0, 11.0, unit(two)) * screen.y / 1080.0 * clamp(sqrt(screen.z / length(eye.xyz - pos) / 140.0), 0.8, 2.0), hour_light(), 1.0 - 0.6 * age / LIVES_S);
}
// A crown lets go: clods fall, the smaller the slower, and break up into a veil of powder that hangs and drifts off
void dump(vec2 corner, uint one, uint two) {
    one = hash_u(one ^ hash_u(uint(uDump.z) + 311u)); // no two fall alike
    two = hash_u(one);
    float age = uHers.w - 0.22 * unit(one) * unit(one), fine = unit(two); // not all in the same moment
    if (age < 0.0) return;
    vec3 own = vec3(unit(hash_u(two)), unit(hash_u(two ^ 3u)), unit(hash_u(two ^ 5u))) * 2.0 - 1.0;
    float most = mix(10.0, 2.6, fine * fine), fell = most * most / 9.81 * log(cosh(min(9.81 * age / most, 20.0))); // against the air
    float slows = mix(0.9, 0.35, fine), goes = slows * (1.0 - exp(-age / slows)); // the finer the sooner the air stops it
    vec3 pos = uHers.xyz + own * abs(own) * vec3(uFlies.ww, 0.8 * uFlies.w + 0.35 * (1.0 - uBursts)) + vec3(own.xy * (0.05 + 0.25 * fine) * age + wind.zw * 0.22 * fine * age, -fell) + uFlies.xyz * goes;
    if (uBursts > 0.5) pos += vec3(own.xy * mix(2.2, 4.6, unit(hash_u(one ^ 71u))), abs(own.z) * mix(2.0, 6.0, unit(hash_u(one ^ 73u)))) * goes;
    float left_ = pos.z - uDump.x;
    float lies = 1.0;
    if (left_ < 0.0) { // it bursts on the ground
        lies = smoothstep(3.0, 1.2, age);
        if (fine < 0.4) return;
        pos.z = uDump.x + 0.05 + 0.25 * unit(hash_u(two ^ 7u));
        pos.xy += own.xy * 0.5;
    }
    vGlyph = fine > 0.6 ? ((one & 1u) == 0u ? DOT : QUOTE) : (one & 1u) == 0u ? STAR : CROSS;
    float tall = mix(26.0, 8.0, sqrt(fine)) * (uBursts > 0.5 ? 0.75 : 1.0) * screen.y / 1080.0 * clamp(sqrt(screen.z / length(eye.xyz - pos) / 140.0), 0.8, 2.0);
    put(pos, corner * vec2(0.5, 1.0) * 0.5 * tall, hour_light() * mix(mix(vec3(0.17, 0.24, 0.40), vec3(0.42, 0.50, 0.68), lit_rgb.w), vec3(1.0), step(0.40, unit(hash_u(one)))), mix(1.0, 0.75, fine) * (uBursts > 0.5 ? smoothstep(1.7, 0.5, age) * 0.75 : smoothstep(5.0, 3.0, age) * lies));
}
// A foot that comes down throws a little out before it, one that is pulled out drops what lies on it. They stay lying.
void clods(vec2 corner, uint one, uint two) {
    uint own = hash_u(two ^ hash_u(uint(uDump.z) + 917u)), more = hash_u(own), last = hash_u(more);
    bool falls = (gl_InstanceID & 1) == 1; // off the foot in the air
    float age = falls ? uDump.y - 0.30 * unit(one) : uHers.w;
    if (age < 0.0 || falls && uDump.y < 0.0) return;
    vec2 ahead = vec2(cos(uDump.x), sin(uDump.x)), left_ = vec2(-ahead.y, ahead.x);
    float side = unit(own) * 2.0 - 1.0, up = falls ? 0.0 : mix(0.4, 1.1, unit(more)), high = falls ? mix(0.05, 0.13, unit(more)) : 0.0;
    vec2 from = falls ? ahead * (0.19 + uHers.z + 1.6 * (uDump.y - age)) + left_ * side * 0.05
                      : ahead * (0.06 + 0.17 * sqrt(1.0 - side * side)) + left_ * side * 0.10;
    vec2 goes = falls ? ahead * mix(0.2, 0.9, unit(last)) + left_ * side * 0.15 : ahead * mix(0.1, 0.8, unit(last)) + left_ * side * 0.45;
    float flies = (up + sqrt(up * up + 2.0 * 9.81 * high)) / 9.81, t = min(age, flies);
    vec2 xy = uHers.xy + from + goes * t;
    float size = mix(0.006, 0.017, unit(last ^ own) * unit(more ^ one));
    vec3 pos = vec3(xy, height_at(xy) + snow_depth(xy, normal_at(xy, 0.7)) + high + up * t - 4.905 * t * t + 0.35 * size);
    float px_m = screen.z / max(dot(pos - eye.xyz, fwd.xyz), 0.1), tall = 2.2 * size * px_m;
    if (tall < 1.5) return; // smaller than a sign
    vec3 up_ = vec3(0.0, 0.0, 1.0);
    vec2 roofs = shelter_at(xy);
    vGlyph = (own & 3u) == 0u ? STAR : (own & 4u) == 0u ? QUOTE : DOT;
    put(pos, corner * vec2(0.5, 1.0) * tall, 1.08 * snow_light(stage_of(pos, up_), mix(0.55, 1.0, roofs.x * roofs.y), up_), 0.95);
}
void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    uint one = hash_u(uint(gl_InstanceID) + (uKind > 0 ? 70001u * uint(uKind) : 3u)), two = hash_u(one), three = hash_u(two), four = hash_u(three);
    float wet = snow.y, large = unit(three) * unit(three);
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vAt = corner * vec2(0.5, -0.5) + 0.5; vColour = vec4(0.0); vGlyph = 0.0;
    if (uKind == 2) { her_breath(corner, one, two); return; }
    if (uKind == 3) { shed(corner, one, two); return; }
    if (uKind == 4) { dump(corner, one, two); return; }
    if (uKind == 5) { clods(corner, one, two); return; }
    if (uKind == 6) { breath(uAbout, uDump, corner, one, two); return; }
    // Wet ones stick together, are larger and fall faster: 0.5 to 0.8 m/s fine, to 1.6 m/s
    float fast = mix(0.45, 0.80, unit(four)) + wet * mix(0.25, 0.80, large);
    const float BOX = LOOK_SEED_BOX_M;
    // so much of the wind it gets: among houses and near the ground less than high up. In eighths: nothing jumps where air.xy starts again
    float gets = uKind == 1 ? 0.125 : float(1u + four % 3u) / 8.0;
    float turns = unit(one) + screen.w * fast / HIGH_M, down = fract(turns) * HIGH_M;
    uint again = hash_u(two ^ uint(int(floor(turns)))); // each time somewhere else
    vec2 start = vec2(unit(again), unit(hash_u(again))) * BOX;
    vec3 middle = uAbout;
    vec2 xy = middle.xy + mod(start + air.xy * gets - mod(origin.xy, BOX) - middle.xy + 0.5 * BOX, BOX) - 0.5 * BOX;
    vec3 pos = vec3(xy, middle.z - 1.5 + HIGH_M - down);
    float edge = min(0.5 * BOX - max(abs(xy.x - middle.x), abs(xy.y - middle.y)), down); // it comes and goes softly
    if (uKind == 1) { // a small box on the way to the eye
        const vec3 ROUND = vec3(6.5, 6.5, 6.0);
        bool is_close = (four & 768u) == 0u; // a few right before the lens
        middle = mix(eye.xyz, uAbout, is_close ? 0.22 : 0.52);
        pos = vec3(unit(one), unit(two), unit(hash_u(four))) * ROUND + vec3(air.xy * gets, -screen.w * fast);
        pos = middle + mod(pos - mod(origin.xyz, ROUND) - middle + 0.5 * ROUND, ROUND) - 0.5 * ROUND;
        vec3 off = 0.5 * ROUND - abs(pos - middle);
        edge = min(off.x, min(off.y, off.z));
    }
    vec3 world = pos + mod(origin.xyz, 1024.0);
    pos += swirl(world, screen.w) * mix(1.0, 0.6, wet);
    pos.xy += (wind_at(pos.xy) - wind.zw) * 0.22; // a gust takes all of them along
    pos = knocked_aside(pos);
    float ground = height_at(pos.xy);
    if (pos.z < ground || edge < 0.0) return;
    if (pos.z < ground + 3.0 && shelter_at(pos.xy).x < 0.35) return; // under a roof
    float px_m = screen.z / max(dot(pos - eye.xyz, fwd.xyz), 0.1);
    // far more than life size, or none would be seen: a letter of 4 to 13 pixels of 1080
    float tall = mix(6.0, 9.5, unit(four)) + large * mix(4.0, 11.0, wet);
    tall *= clamp(sqrt(px_m * 1080.0 / screen.y / 140.0), 0.80, 1.9) * screen.y / 1080.0;
    if (uKind == 1) tall *= mix(1.3, 2.1, unit(two)) * ((four & 768u) == 0u ? 2.2 : 1.0); // the crosses are left out: so large they are read as letters
    float turn = 6.28 * unit(two) + screen.w * mix(-1.1, 1.1, unit(one)), s = sin(turn), c = cos(turn);
    vec2 at = vec2(corner.x * 0.5, corner.y) * tall * 0.5;
    at = vec2(at.x * c - at.y * s, at.x * s + at.y * c);
    vGlyph = uKind == 1 ? STAR : large > mix(0.55, 0.16, wet) ? ((one & 1u) == 0u ? STAR : (one & 2u) == 0u ? CROSS : PLUS) : (one & 3u) == 0u ? COLON : (one & 1u) == 0u ? QUOTE : DOT;
    if (vGlyph == QUOTE || vGlyph == COLON) at *= 1.6; // little of their cell is ink
    if (vGlyph == DOT) at *= 1.25; // larger it is a square
    // It shows by the light of the hour, and gold beside a lamp
    float lamps = 0.0;
    for (int i = 0; i < lamp_count.x; i++) {
        vec3 way = lamp_now[i].xyz - pos;
        lamps += lamp_pool(vec2(0.5 * lamp_now[i].w * lamp_falls(dot(way, way)))).x;
    }
    vec3 light = hour_light() + lamp_seen(lamps) * 0.55;
    float shows = mix(0.65, 1.0, unit(hash_u(four ^ 9u))) * clamp(edge / 1.2, 0.0, 1.0);
    shows *= behind_torn(pos);
    if (uKind == 1) shows *= (four & 768u) == 0u ? 0.30 : 0.55;
    put(pos, at, light, shows);
}
#else
in vec2 vAt;
flat in vec4 vColour;
flat in float vGlyph;
out vec4 outColour;
void main() {
    float ink = smoothstep(0.06, 0.40, texture(uGlyphs, vec3(vAt, vGlyph)).r) * vColour.a * world_left(); // as in rain.glsl
    if (ink < 0.004) discard;
    outColour = vec4(vColour.rgb * world_left(), ink);
}
#endif
