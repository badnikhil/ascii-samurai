// The rain that the eye sees. Its drops are a sample of their own, made here from the hour, the rate and the
// slant of the rain; the ones that src/rain.c lets fall are for the ground, the sound and the flat views. Both
// end on the same things: uTops says for each spot round her how high the topmost one is, and what it is.
#ifdef VERTEX
uniform int uKind;       // which of the parts in main()
uniform vec4 uTile;      // the south-west corner of a square of rain, from the origin; its side; which one it is
uniform vec4 uRain;      // mm/h; east and north for each metre down; the ground at her feet, from the origin
uniform vec4 uEdge;      // the lower edge of a roof, or a crown of leaves: from x, to x, y, z
uniform float uDeep;     // 0 for a roof; the crown reaches so far to both sides of y
uniform vec4 uPrints[48]; // her footprints: x, y from the origin, which way, how fresh 0..1
uniform vec4 uFeet[4];   // where her foot came down in water, from the origin, and how long ago
uniform sampler2D uTops; // height in the world and RainSurface, for cells of the world, over and over
uniform vec4 uTopsAt;    // the south-west corner of what it knows, from the origin; its side; 1 / the side of a cell
out vec2 vAt;
flat out vec4 vColour;
flat out float vGlyph;

const float QUOTE = 7.0, CLOSE = 9.0, STAR = 10.0, COMMA = 12.0, DASH = 13.0, DOT = 14.0, COLON = 26.0; // code - 32
const float TICK = 64.0, BAR = 92.0, TILDE = 94.0;
const float GROUND = 0.0, SOLID = 1.0, ROOF = 2.0, LEAVES = 3.0, WATER = 4.0; // RainSurface
const float HIGH_M = 9.0, FADES_M = 1.5, GRAVITY = 9.81;
const int LETTERS_OF_RING = 16;
const vec2 CORNER[4] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, 1));

uint lottery;
float draw() { lottery = hash_u(lottery + 0x9e3779b9u); return unit(lottery); }

// How bright water is there: hardly at all before a night sky, a little by day, and near a lamp as much as it gives.
vec4 water_light(vec3 pos) {
    float sum = 0.0;
    for (int i = 0; i < counts.z && shade_rgb.w > 0.0; i++) {
        vec3 way = lamps[i].xyz - pos;
        float far2 = dot(way, way);
        sum += lamps[i].w / (far2 + 0.35) * exp(-far2 * 0.05);
    }
    sum = min(sum * 1.6 * shade_rgb.w, 1.0);
    vec3 hour = mix(vec3(0.50, 0.62, 0.85), vec3(0.93, 0.98, 1.05), lit_rgb.w);
    return vec4(mix(hour, vec3(1.25, 0.86, 0.50), sum), mix(0.44, 0.66, lit_rgb.w) + sum);
}
vec2 top_at(vec2 xy) { // its height from the origin, and what it is
    vec2 at = xy - uTopsAt.xy;
    if (any(lessThan(at, vec2(0.1))) || any(greaterThan(at, vec2(uTopsAt.z - 0.1)))) return vec2(height_at(xy), GROUND);
    ivec2 cell = ivec2(floor((xy + mod(origin.xy, uTopsAt.z)) * uTopsAt.w)) & 127;
    vec2 top = texelFetch(uTops, cell, 0).rg;
    return vec2(top.r - origin.z, top.g);
}
float grass_at(vec2 xy) { vec4 tuft = tuft_at(xy, vec2(0.0)); return tuft.g * 2.55 * step(0.1, tuft.r); }
float px_per_m(vec3 pos) { return screen.z / max(dot(pos - eye.xyz, fwd.xyz), 0.1); }
// close by a letter is larger, but by less than the thing: rain stays fine
float larger(vec3 pos) { return clamp(sqrt(px_per_m(pos) * 1080.0 / screen.y / 140.0), 0.85, 2.0); }
// upright to the eye, tall_px high on a picture of 1080 lines seen from 24 m, `wide` of its own breadth, turned to the right at its upper end
void put_letter(float glyph, vec3 pos, float tall_px, float wide, float turn, float nearer_m) {
    vec2 corner = CORNER[gl_VertexID % 4], at = corner * vec2(0.5 * wide, 1.0) * tall_px * larger(pos) * 0.5 * screen.y / 1080.0;
    vec2 way = vec2(sin(turn), cos(turn));
    at = vec2(at.x * way.y + at.y * way.x, at.y * way.y - at.x * way.x);
    vGlyph = glyph;
    vAt = vec2(corner.x, -corner.y) * 0.5 + 0.5;
    gl_Position = to_screen * vec4(pos, 1.0);
    gl_Position.xy += at / (0.5 * screen.xy) * gl_Position.w;
    gl_Position.z -= nearer_z(nearer_m, gl_Position.w);
}
// a column of signs on the way it came, the lowest the brightest
void put_streak(vec3 pos, vec3 speed, int letters, float tall_px, float wide, float strong) {
    int nth = gl_VertexID / 4;
    if (nth >= letters) return;
    vec2 way = vec2(dot(speed, right.xyz), dot(speed, up.xyz));
    float turn = atan(way.x, way.y), step_m = tall_px * larger(pos) * 0.62 * screen.y / 1080.0 / (px_per_m(pos) * max(length(way), 0.1));
    turn -= 3.14159265 * round(turn / 3.14159265);
    const float SIGN[5] = float[](BAR, COLON, QUOTE, BAR, DOT);
    uint own = hash_u(lottery);
    float glyph = letters == 1 ? ((own & 1u) == 0u ? QUOTE : (own & 2u) == 0u ? DOT : TICK) : SIGN[(uint(nth) + (own & 1u)) % 5u];
    vec4 light = water_light(pos);
    vColour = vec4(light.rgb, min(light.a * strong * (1.0 - 0.8 * float(nth) / float(letters)), 1.0));
    put_letter(glyph, pos - speed * (float(nth) * step_m), tall_px, wide, turn, 0.0);
}

// most are one sign, so small and faint that they are only a veil; some are streaks. In a
// downpour there are more of them farther off than she is, finer, and they close the view.
void falling(bool is_streak, bool is_far) {
    lottery = hash_u(uint(gl_InstanceID) ^ hash_u(uint(uTile.w) + (is_far ? 11u : is_streak ? 1u : 0u)));
    float bright = draw();
    float fast = is_streak ? mix(5.5, 8.5, bright) : mix(3.0, 5.0, bright);
    float turns = draw() + screen.w * fast / HIGH_M, part = fract(turns);
    lottery ^= hash_u(uint(int(floor(turns)))); // each time somewhere else
    vec2 start = vec2(draw(), draw());
    float down = part * HIGH_M;
    vec3 speed = vec3(uRain.yz * (is_streak ? 0.9 : 1.15), -1.0) * fast;
    vec3 pos = vec3(uTile.xy + start * uTile.z + speed.xy / fast * (down - 0.6 * HIGH_M), uRain.w + HIGH_M - down);
    if (pos.z < top_at(pos.xy).x) return;
    if (is_far && draw() > smoothstep(1.0, 1.4, dot(pos - eye.xyz, fwd.xyz) / dot(her.xyz - eye.xyz, fwd.xyz))) return;
    float begins = clamp(down / FADES_M, 0.0, 1.0);
    bright = mix(0.30, 1.0, bright * bright) * begins;
    // Blades by day are as light as a streak, as large, and in a wind they lean as it does: it is lost before them
    float on_green = lit_rgb.w * step(0.1, tuft_at(pos.xy, vec2(0.0)).r);
    bright *= 1.0 + 0.9 * on_green;
    if (is_streak) put_streak(pos, speed, draw() < 0.35 ? 4 : 3, mix(10.0, 15.0, draw()) * (is_far ? 0.75 : 1.0) * (1.0 + 0.3 * on_green), 0.8, bright);
    else put_streak(pos, speed, 1, mix(7.0, 11.0, draw()), 0.9, 0.7 * bright);
}
// a few between the eye and the place: long, soft, soon gone
void passing() {
    const vec3 BOX = vec3(7.0, 7.0, 6.0);
    lottery = hash_u(uint(gl_InstanceID) + 77u);
    float fast = mix(7.0, 9.0, draw());
    vec3 middle = eye.xyz + fwd.xyz * 9.0, speed = vec3(uRain.yz * 0.8, -1.0) * fast;
    vec3 pos = vec3(draw(), draw(), draw()) * BOX;
    float gone = screen.w * fast;
    pos = mod(pos + vec3(0.0, 0.0, -gone) - mod(origin.xyz, BOX) - middle, BOX) - 0.5 * BOX;
    float edge = min(min(0.5 * BOX.x - abs(pos.x), 0.5 * BOX.y - abs(pos.y)), 0.5 * BOX.z - abs(pos.z));
    pos.xy += uRain.yz * 0.8 * -pos.z;
    pos += middle;
    if (length(pos - her.xyz) < 5.0) return;
    put_streak(pos, speed, 5, mix(13.0, 19.0, draw()), 0.5, 0.34 * clamp(edge, 0.0, 1.0) * mix(0.5, 1.0, draw()));
}
// where they land: on something hard a crown of a few signs that jump, among grass a spark, on water a glitter; and rings
void landing(bool is_ring) {
    lottery = hash_u(uint(gl_InstanceID) ^ hash_u(uint(uTile.w) + (is_ring ? 6u : 5u)));
    int nth = gl_VertexID / 4;
    float lives = 1.1, turns = draw() + screen.w / lives, age = fract(turns) * lives;
    lottery ^= hash_u(uint(int(floor(turns))));
    vec2 xy = uTile.xy + vec2(draw(), draw()) * uTile.z, top = top_at(xy);
    float strong = draw(), other = draw();
    uint each = hash_u(lottery + uint(nth) * 101u);
    vec3 pos = vec3(xy, top.x);
    bool is_water = top.y == WATER || (top.y == GROUND && (pond_at(xy) < 0.97 || puddle_at(xy) > 0.0));
    if (is_ring && !is_water) return;
    vec4 light = water_light(pos);
    if (is_water) {
        if (top.y == GROUND && pond_at(xy) < 0.97) pos.z = water_z();
        if (!is_ring) { // the water is rough with rain
            float gone = fract(turns * 5.0);
            if (nth > 0) return;
            vColour = vec4(light.rgb, min(light.a * 1.1 * (1.0 - gone) * mix(0.3, 1.0, strong * strong), 1.0));
            put_letter(strong > 0.7 ? TILDE : strong > 0.35 ? DASH : QUOTE, pos, mix(6.0, 10.0, strong), 1.0, 0.0, 0.05);
            return;
        }
        strong = strong * strong * strong; // most are tiny
        float part = age / mix(0.35, 1.1, strong);
        if (nth >= LETTERS_OF_RING || part >= 1.0) return;
        float turn = float(nth) * 6.2831853 / float(LETTERS_OF_RING), radius = 0.012 + mix(0.07, 0.24, strong) * age;
        vec2 on = vec2(cos(turn), sin(turn) * 0.8); // by eye a little flatter than they lie
        pos.xy += (right.xy * on.x + normalize(fwd.xy) * on.y) * radius;
        float along = atan(-on.y, on.x * -fwd.z);
        float tall_px = 6.2831853 * radius * px_per_m(pos) / float(LETTERS_OF_RING) * 1.6 * 1080.0 / screen.y / larger(pos);
        float thin = clamp(tall_px / 4.0, 0.3, 1.0); // while it is small its letters lie on each other
        vColour = vec4(light.rgb, min(light.a * 0.85 * thin * (1.0 - part) / (1.0 + 9.0 * radius), 1.0));
        put_letter(CLOSE, pos, clamp(tall_px, 3.5, 8.0), 0.55, along, 0.05);
        return;
    }
    // Only the drops that burst are seen on the hard things. A crown opens upwards, breaks into drops, and is
    // over in a quarter of a second. Among grass there is a spark on the blades.
    float grass = top.y == GROUND ? grass_at(xy) : 0.0, part = age / mix(0.18, 0.32, strong);
    bool is_soft = top.y == LEAVES || (top.y == GROUND && (grass > 0.05 || grass_at(xy + 0.12) > 0.05 || grass_at(xy - 0.12) > 0.05));
    if (part >= 1.0 || nth > (is_soft ? 0 : strong > 0.5 ? 4 : 2)) return;
    pos.z += grass * mix(0.5, 0.95, other);
    float side = nth == 0 ? 0.0 : (nth & 1) == 1 ? 1.0 : -1.0, far = nth > 2 ? 1.9 : nth > 0 ? 1.0 : 0.0, tall_px = 9.0, turn = 0.0;
    float glyph = QUOTE;
    if (!is_soft) {
        float fly = mix(0.6, 1.0, strong) * part * (nth > 2 ? 0.8 : 1.0);
        pos += right.xyz * side * far * (0.022 + 0.040 * fly);
        pos.z += (0.30 * fly - 0.30 * fly * fly) * (nth == 0 ? 1.3 : 0.8);
        turn = side * 0.5 * (1.0 - part);
        glyph = part < 0.45 ? (nth == 0 ? BAR : QUOTE) : (each & 1u) == 0u ? DOT : COMMA;
    }
    float shows = (is_soft ? 0.8 : top.y == GROUND ? 1.8 : 2.3) * (1.0 - part * part) * mix(0.5, 1.0, strong);
    vColour = vec4(light.rgb * 1.1, min(light.a * shows, 1.0));
    put_letter(glyph, pos, tall_px, 1.0, turn, 0.05);
}
// Along the lower edge of a roof hangs a row of drops; each fills, lets go and falls faster and faster.
void drip() {
    const float APART_M = 0.09;
    lottery = hash_u(uint(gl_InstanceID) + uint(int(uEdge.z * 13.0)) * 977u);
    int nth = gl_VertexID / 4;
    vec3 pos = vec3(uEdge.x + (float(gl_InstanceID) + 0.4 * draw()) * APART_M, uEdge.z, uEdge.w);
    if (pos.x > uEdge.y || nth > 3) return;
    if (uDeep > 0.0) { // anywhere under the crown, which is round
        float turn = 6.2831853 * draw(), out_ = sqrt(draw());
        pos.xy = vec2(0.5 * (uEdge.x + uEdge.y) + 0.5 * (uEdge.y - uEdge.x) * out_ * cos(turn), uEdge.z + uDeep * out_ * sin(turn));
    }
    float every = mix(0.9, 2.6, draw()) * clamp(sqrt(6.0 / max(uRain.x, 0.1)), 0.7, 3.0), turns = draw() + screen.w / every;
    float age = fract(turns) * every, filled = min(age / (every * 0.5), 1.0), strong = mix(0.6, 1.0, draw());
    vec4 light = water_light(pos);
    if (nth == 0) { // the one that hangs
        vColour = vec4(light.rgb * 1.2, min((light.a + 0.55) * strong * mix(0.6, 1.0, filled), 1.0));
        put_letter(filled < 0.3 ? DOT : QUOTE, pos, mix(12.0, 15.0, filled), 1.0, 0.0, 0.40);
        return;
    }
    float down = 0.5 * GRAVITY * age * age, fast = GRAVITY * age, ground = top_at(pos.xy).x;
    pos.z -= max(down - float(nth - 1) * fast * 0.012, 0.0);
    if (pos.z < ground) return;
    light = water_light(pos);
    vColour = vec4(light.rgb * 1.1, min((light.a + 0.35) * strong * (1.2 - 0.3 * float(nth)), 1.0));
    put_letter(nth == 1 ? BAR : nth == 2 ? COLON : QUOTE, pos, 11.0, 0.9, 0.0, 0.40);
}
// what bursts on her head, her shoulders and her sleeves
void on_her() {
    if (her.w < 0.5) return;
    lottery = hash_u(uint(gl_InstanceID) + 313u);
    int nth = gl_VertexID / 4;
    if (nth > 2) return;
    float lives = mix(0.25, 0.5, draw()), turns = draw() + screen.w / lives, part = fract(turns) * 2.0;
    if (part >= 1.0) return;
    lottery ^= hash_u(uint(int(floor(turns))));
    float where = draw(), turn = 6.2831853 * draw(), high = where < 0.35 ? 1.60 : where < 0.8 ? 1.33 : 0.95;
    float wide = where < 0.35 ? 0.09 : where < 0.8 ? 0.21 : 0.27, fly = part * 0.13;
    vec3 pos = her.xyz + vec3(cos(turn) * wide, sin(turn) * wide, high);
    turn += (float(nth) - 1.0) * 0.9;
    pos += vec3(cos(turn), sin(turn), 0.0) * fly * 0.7 + vec3(0.0, 0.0, 0.9 * fly - 4.9 * fly * fly);
    vec4 light = water_light(pos);
    vColour = vec4(light.rgb * 1.2, min((light.a + 0.35) * (1.0 - part), 1.0));
    put_letter(nth == 0 ? (part < 0.4 ? STAR : DOT) : QUOTE, pos, nth == 0 ? 7.0 : 5.5, 1.0, 0.0, 0.30);
}
// her step in a puddle: a ring runs out, and drops jump out of it
void foot() {
    const int JUMP = 10;
    vec4 at = uFeet[gl_InstanceID];
    int nth = gl_VertexID / 4;
    lottery = hash_u(uint(nth) * 101u + uint(gl_InstanceID));
    vec3 pos = at.xyz;
    vec4 light = water_light(pos);
    if (nth < LETTERS_OF_RING) {
        float turn = float(nth) * 6.2831853 / float(LETTERS_OF_RING), part = at.w / 0.7, radius = 0.08 + 0.55 * at.w;
        if (part >= 1.0) return;
        vec2 on = vec2(cos(turn), sin(turn) * 0.8);
        pos.xy += (right.xy * on.x + normalize(fwd.xy) * on.y) * radius;
        vColour = vec4(light.rgb, min(light.a * 1.3 * (1.0 - part), 1.0));
        put_letter(CLOSE, pos, 9.0, 0.6, atan(-on.y, on.x * -fwd.z), 0.05);
        return;
    }
    float turn = (float(nth) + draw()) * 6.2831853 / float(JUMP), up_mps = mix(1.0, 1.9, draw());
    float high = up_mps * at.w - 0.5 * GRAVITY * at.w * at.w;
    if (nth >= LETTERS_OF_RING + JUMP || high < 0.0) return;
    pos += vec3(vec2(cos(turn), sin(turn)) * mix(0.5, 1.1, draw()) * at.w, high);
    vColour = vec4(light.rgb * 1.2, min(light.a * 1.8, 1.0));
    put_letter((nth & 1) == 0 ? QUOTE : DOT, pos, 10.0, 1.0, 0.0, 0.10);
}
// a footprint in wet earth: a rim of signs in the shape of a sole, and the sky in the water between
void footprint() {
    const int RIM = 10;
    vec4 print = uPrints[gl_InstanceID];
    int nth = gl_VertexID / 4;
    vec2 ahead = vec2(cos(print.z), sin(print.z)), aside = vec2(-ahead.y, ahead.x), on;
    bool is_rim = nth < RIM;
    float turn = float(nth) * 6.2831853 / float(RIM);
    on = is_rim ? vec2(0.135 * cos(turn), (0.044 + 0.012 * cos(turn)) * sin(turn)) : vec2(0.09 * float(nth - RIM - 1), 0.0);
    vec2 xy = print.xy + ahead * (on.x + 0.05) + aside * on.y;
    vec3 pos = vec3(xy, height_at(xy));
    vec4 light = water_light(pos);
    vec2 along = ahead * -sin(turn) * 0.135 + aside * cos(turn) * 0.05;
    float tilt = atan(dot(along, right.xy), dot(along, normalize(fwd.xy)) * -fwd.z);
    tilt -= 3.14159265 * round(tilt / 3.14159265);
    float shine = is_rim ? 0.55 : 0.75 + 0.25 * sin(screen.w * 1.3 + print.x * 9.0 + float(nth));
    vColour = vec4(is_rim ? light.rgb * vec3(0.75, 0.66, 0.60) : light.rgb * vec3(0.55, 0.80, 1.15), min(light.a * shine * print.w, 1.0));
    put_letter(is_rim ? BAR : TILDE, pos, is_rim ? 6.0 : 8.0, 1.0, is_rim ? tilt : 0.0, 0.05);
}
void main() {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vAt = vec2(0.0); vColour = vec4(0.0); vGlyph = 0.0;
    if (uKind < 2) falling(uKind == 1, false);
    else if (uKind < 4) landing(uKind == 3);
    else if (uKind == 4) falling(true, true);
    else if (uKind == 5) drip();
    else if (uKind == 6) on_her();
    else if (uKind == 7) passing();
    else if (uKind == 8) foot();
    else footprint();
}
#else
in vec2 vAt;
flat in vec4 vColour;
flat in float vGlyph;
out vec4 outColour;
void main() {
    // so small that the stroke of a letter is thinner than a pixel: ink_at would take it for paper
    float ink = smoothstep(0.06, 0.40, texture(uGlyphs, vec3(vAt, vGlyph)).r);
    ink *= vColour.a;
    if (ink < 0.004) discard;
    outColour = vec4(vColour.rgb, ink);
}
#endif
