// The rain that the eye sees. Its drops are a sample of their own, made here from the hour, the rate and the
// slant of the rain; the ones that src/rain.c lets fall are for the ground, the sound and the flat views. Both
// end on the same things: uTops says for each spot round her how high the topmost one is, and what it is.
#ifdef VERTEX
uniform int uKind;       // which of the parts in main()
uniform vec4 uTile;      // the south-west corner of a square of rain, from the origin; its side; which one it is
uniform vec4 uRain;      // mm/h; east and north for each metre down; the ground at her feet, from the origin
uniform vec4 uEdge;      // the lower edge of a roof: from x, to x, y, z
uniform sampler2D uTops; // height in the world and RainSurface, for cells of the world, over and over
uniform vec4 uTopsAt;    // the south-west corner of what it knows, from the origin; its side; 1 / the side of a cell
out vec2 vAt;
flat out vec4 vColour;
flat out float vGlyph;
flat out float vSoft; // 1: out of focus

const float PERCENT = 5.0, AND = 6.0, QUOTE = 7.0, CLOSE = 9.0, STAR = 10.0, COMMA = 12.0, DASH = 13.0, DOT = 14.0, COLON = 26.0; // code - 32
const float RING = 79.0, TICK = 64.0, BAR = 92.0, TILDE = 94.0;
const float GROUND = 0.0, SOLID = 1.0, ROOF = 2.0, LEAVES = 3.0, WATER = 4.0; // RainSurface
const float HIGH_M = 9.0, FADES_M = 1.5, GRAVITY = 9.81;
const int LETTERS_OF_RING = 16;
const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));

uint lottery;
float draw() { lottery = hash_u(lottery + 0x9e3779b9u); return unit(lottery); }

// How bright water is there: hardly at all before a night sky, a little by day, and near a lamp as much as it gives.
vec4 water_light(vec3 pos) {
    float sum = 0.0;
    for (int i = 0; i < counts.z; i++) {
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
    vec2 corner = CORNER[gl_VertexID % 6], at = corner * vec2(0.5 * wide, 1.0) * tall_px * larger(pos) * 0.5 * screen.y / 1080.0;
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
    int nth = gl_VertexID / 6;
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

// most are one sign, so small and faint that they are only a veil; some are streaks
void falling(bool is_streak) {
    lottery = hash_u(uint(gl_InstanceID) ^ hash_u(uint(uTile.w) + (is_streak ? 1u : 0u)));
    float bright = draw();
    float fast = is_streak ? mix(5.5, 8.5, bright) : mix(3.0, 5.0, bright);
    float turns = draw() + screen.w * fast / HIGH_M, part = fract(turns);
    lottery ^= hash_u(uint(int(floor(turns)))); // each time somewhere else
    vec2 start = vec2(draw(), draw());
    float down = part * HIGH_M;
    vec3 speed = vec3(uRain.yz * (is_streak ? 0.9 : 1.15), -1.0) * fast;
    vec3 pos = vec3(uTile.xy + start * uTile.z + speed.xy / fast * (down - 0.6 * HIGH_M), uRain.w + HIGH_M - down);
    if (pos.z < top_at(pos.xy).x) return;
    float begins = clamp(down / FADES_M, 0.0, 1.0);
    bright = mix(0.30, 1.0, bright * bright) * begins;
    if (is_streak) put_streak(pos, speed, draw() < 0.35 ? 4 : 3, mix(10.0, 15.0, draw()), 0.8, bright);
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
    int nth = gl_VertexID / 6;
    float lives = 1.1, turns = draw() + screen.w / lives, age = fract(turns) * lives;
    lottery ^= hash_u(uint(int(floor(turns))));
    vec2 xy = uTile.xy + vec2(draw(), draw()) * uTile.z, top = top_at(xy);
    float strong = draw(), other = draw();
    uint each = hash_u(lottery + uint(nth) * 101u);
    vec3 pos = vec3(xy, top.x);
    bool is_water = top.y == WATER || (top.y == GROUND && pond_at(xy) < 0.97);
    if (is_ring && !is_water) return;
    vec4 light = water_light(pos);
    if (is_water) {
        if (top.y == GROUND) pos.z = water_z();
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
// little of the veil hangs between the eye and her
float clear_of_her(vec3 pos) {
    vec3 to_her = her.xyz + vec3(0.0, 0.0, 0.8) - eye.xyz, way = normalize(to_her), to = pos - eye.xyz;
    float along = dot(to, way);
    if (her.w < 0.5 || along > length(to_her) + 0.4) return 1.0;
    return mix(0.15, 1.0, smoothstep(0.7, 2.0, length(to - way * along)));
}
// In a downpour the burst drops hang over roof and ground: tiny signs that jump about, and the breath of large
// ones that the wind takes along, so faint that only many together are a veil. It is thicker farther off.
void haze() {
    lottery = hash_u(uint(gl_InstanceID) ^ hash_u(uint(uTile.w) + 11u));
    if (gl_VertexID >= 6) return;
    bool is_breath = gl_InstanceID % 6 == 0;
    float lives = mix(1.8, 3.6, draw()) * (is_breath ? 1.0 : 0.2), turns = draw() + screen.w / lives, part = fract(turns);
    lottery ^= hash_u(uint(int(floor(turns))));
    vec2 xy = uTile.xy + vec2(draw(), draw()) * uTile.z, top = top_at(xy);
    float over = is_breath ? mix(0.1, 0.8, draw()) : 0.30 * draw() * draw();
    vec3 pos = vec3(xy + uRain.yz * 2.5 * (is_breath ? part - 0.5 : 0.3 * part), top.x + grass_at(xy) + over);
    float farther = dot(pos - eye.xyz, fwd.xyz) / max(dot(her.xyz - eye.xyz, fwd.xyz), 1.0);
    vec4 light = water_light(pos);
    float shows = sin(part * 3.14159) * (top.y == ROOF ? 1.3 : 1.0);
    vSoft = is_breath ? 1.0 : 0.0;
    vColour = vec4(light.rgb, light.a * shows * (is_breath ? 0.060 * smoothstep(0.70, 1.35, farther) * clear_of_her(pos) : 0.5));
    if (is_breath) put_letter(draw() < 0.5 ? PERCENT : AND, pos, mix(110.0, 230.0, draw()), 2.4, 0.4 * (draw() - 0.5), 0.10);
    else put_letter(draw() < 0.6 ? DOT : QUOTE, pos, 6.0, 1.0, 0.0, 0.05);
}
// Along the lower edge of a roof hangs a row of drops; each fills, lets go and falls faster and faster.
void drip() {
    const float APART_M = 0.09;
    lottery = hash_u(uint(gl_InstanceID) + uint(int(uEdge.z * 13.0)) * 977u);
    int nth = gl_VertexID / 6;
    vec3 pos = vec3(uEdge.x + (float(gl_InstanceID) + 0.4 * draw()) * APART_M, uEdge.z, uEdge.w);
    if (pos.x > uEdge.y || nth > 3) return;
    float every = mix(0.9, 2.6, draw()) * clamp(sqrt(6.0 / uRain.x), 0.7, 3.0), turns = draw() + screen.w / every;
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
    int nth = gl_VertexID / 6;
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
void main() {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vAt = vec2(0.0); vColour = vec4(0.0); vGlyph = 0.0; vSoft = 0.0;
    if (uKind < 2) falling(uKind == 1);
    else if (uKind < 4) landing(uKind == 3);
    else if (uKind == 4) haze();
    else if (uKind == 5) drip();
    else if (uKind == 6) on_her();
    else passing();
}
#else
in vec2 vAt;
flat in vec4 vColour;
flat in float vGlyph;
flat in float vSoft;
out vec4 outColour;
void main() {
    // so small that the stroke of a letter is thinner than a pixel: ink_at would take it for paper
    float ink = smoothstep(0.06, 0.40, texture(uGlyphs, vec3(vAt, vGlyph)).r);
    if (vSoft > 0.0) { // only its breath is left, and that ends before the edge of the letter
        vec2 off = vAt * 2.0 - 1.0;
        float whole = max(1.0 - dot(off, off), 0.0), lod = log2(float(textureSize(uGlyphs, 0).y)) - 2.0;
        ink = textureLod(uGlyphs, vec3(vAt, vGlyph), lod).r * whole * whole * 2.0;
    }
    ink *= vColour.a;
    if (ink < 0.001) discard;
    outColour = vec4(vColour.rgb, ink);
}
#endif
