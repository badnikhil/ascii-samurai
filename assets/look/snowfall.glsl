// Flakes: one letter each, slow, carried by the air and swirled by it. Nothing is kept between two pictures: where a
// flake is follows from its number, the time and how far the wind has blown.
#ifdef VERTEX
uniform int uIsNear; // 1: the few between her and the eye, large and soon past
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
void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    uint one = hash_u(uint(gl_InstanceID) + (uIsNear == 1 ? 70001u : 3u)), two = hash_u(one), three = hash_u(two), four = hash_u(three);
    float wet = snow.y, large = unit(three) * unit(three);
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vAt = corner * vec2(0.5, -0.5) + 0.5; vColour = vec4(0.0); vGlyph = 0.0;
    // Wet ones stick together, are larger and fall faster: 0.5 to 0.8 m/s fine, to 1.6 m/s
    float fast = mix(0.45, 0.80, unit(four)) + wet * mix(0.25, 0.80, large);
    const float BOX = LOOK_SEED_BOX_M;
    // so much of the wind it gets: among houses and near the ground less than high up. In eighths: nothing jumps where air.xy starts again
    float gets = uIsNear == 1 ? 0.125 : float(1u + four % 3u) / 8.0;
    float turns = unit(one) + screen.w * fast / HIGH_M, down = fract(turns) * HIGH_M;
    uint again = hash_u(two ^ uint(int(floor(turns)))); // each time somewhere else
    vec2 start = vec2(unit(again), unit(hash_u(again))) * BOX;
    vec3 middle = her.xyz;
    vec2 xy = middle.xy + mod(start + air.xy * gets - mod(origin.xy, BOX) - middle.xy + 0.5 * BOX, BOX) - 0.5 * BOX;
    vec3 pos = vec3(xy, middle.z - 1.5 + HIGH_M - down);
    float edge = min(0.5 * BOX - max(abs(xy.x - middle.x), abs(xy.y - middle.y)), down); // it comes and goes softly
    if (uIsNear == 1) { // a small box on the way to the eye
        const vec3 ROUND = vec3(6.5, 6.5, 6.0);
        middle = mix(eye.xyz, her.xyz, 0.52);
        pos = vec3(unit(one), unit(two), unit(hash_u(four))) * ROUND + vec3(air.xy * gets, -screen.w * fast);
        pos = middle + mod(pos - mod(origin.xyz, ROUND) - middle + 0.5 * ROUND, ROUND) - 0.5 * ROUND;
        vec3 off = 0.5 * ROUND - abs(pos - middle);
        edge = min(off.x, min(off.y, off.z));
    }
    vec3 world = pos + mod(origin.xyz, 1024.0);
    pos += swirl(world, screen.w) * mix(1.0, 0.6, wet);
    pos.xy += (wind_at(pos.xy) - wind.zw) * 0.22; // a gust takes all of them along
    float ground = height_at(pos.xy);
    if (pos.z < ground || edge < 0.0) return;
    if (pos.z < ground + 3.0 && shelter_at(pos.xy).x < 0.35) return; // under a roof
    float px_m = screen.z / max(dot(pos - eye.xyz, fwd.xyz), 0.1);
    // far more than life size, or none would be seen: a letter of 4 to 13 pixels of 1080
    float tall = mix(6.0, 9.5, unit(four)) + large * mix(4.0, 11.0, wet);
    tall *= clamp(sqrt(px_m * 1080.0 / screen.y / 140.0), 0.80, 1.9) * screen.y / 1080.0;
    if (uIsNear == 1) tall *= mix(1.3, 2.1, unit(two)); // the crosses are left out: so large they are read as letters
    float turn = 6.28 * unit(two) + screen.w * mix(-1.1, 1.1, unit(one)), s = sin(turn), c = cos(turn);
    vec2 at = vec2(corner.x * 0.5, corner.y) * tall * 0.5;
    at = vec2(at.x * c - at.y * s, at.x * s + at.y * c);
    vGlyph = uIsNear == 1 ? STAR : large > mix(0.55, 0.16, wet) ? ((one & 1u) == 0u ? STAR : (one & 2u) == 0u ? CROSS : PLUS) : (one & 3u) == 0u ? COLON : (one & 1u) == 0u ? QUOTE : DOT;
    if (vGlyph == QUOTE || vGlyph == COLON) at *= 1.6; // little of their cell is ink
    if (vGlyph == DOT) at *= 1.25; // larger it is a square
    // It shows by the light of the hour, and gold beside a lamp
    float lamps = 0.0;
    for (int i = 0; i < lamp_count.x; i++) {
        vec3 way = lamp_now[i].xyz - pos;
        lamps += lamp_now[i].w * lamp_falls(dot(way, way));
    }
    vec3 light = mix(vec3(0.42, 0.52, 0.72), vec3(1.00, 1.04, 1.12), lit_rgb.w) + lamp_seen(lamps * 0.5) * 0.55;
    float shows = mix(0.65, 1.0, unit(hash_u(four ^ 9u))) * clamp(edge / 1.2, 0.0, 1.0);
    if (uIsNear == 1) shows *= 0.55;
    vColour = vec4(light, shows);
    gl_Position = to_screen * vec4(pos, 1.0);
    gl_Position.xy += at / (0.5 * screen.xy) * gl_Position.w;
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
