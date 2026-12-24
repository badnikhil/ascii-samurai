// the rain: every drop is a character turned along its way, every splash a few that open and vanish
#ifdef VERTEX
layout(location = 0) in float aX;
layout(location = 1) in float aY;
layout(location = 2) in float aZ;
layout(location = 3) in float aEast;
layout(location = 4) in float aNorth;
layout(location = 5) in float aFall;
layout(location = 6) in float aDiameter;
layout(location = 7) in vec4 aLanding; // where, and the diameter
layout(location = 8) in uint aStep;
layout(location = 9) in uvec2 aSurface; // what it fell on; 1: it bursts
uniform int uSplash;   // 0 the drops, 1 the splashes
uniform float uBack;   // so many seconds before the end of the step is the picture
uniform int uNow;      // the step
uniform float uStep;   // seconds in one
out vec2 vAt;
flat out vec4 vColour;
flat out float vGlyph;

const float QUOTE = 7.0, COMMA = 12.0, DOT = 14.0, SLASH = 15.0, COLON = 26.0, RING = 79.0; // code - 32
const float BACKSLASH = 60.0, BAR = 92.0, TILDE = 94.0, CLOSE = 9.0;
const float SLASH_RAD = 0.40;        // how far the atlas's / leans
const float SHUTTER_S = 0.06;        // a drop is as long as the way it falls in this time
const float STREAK_FROM_MM = 0.75;
const float SECOND_LETTER[4] = float[](COLON, QUOTE, COLON, BAR);
const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));

// The light that water throws back: a little of the sky, and of a lamp near by as much as it gives.
vec3 light_in_water(vec3 pos) {
    vec3 hour = mix(vec3(0.46, 0.58, 0.80), vec3(0.92, 0.98, 1.05), lit_rgb.w);
    float sum = 0.0;
    for (int i = 0; i < counts.z; i++) {
        vec3 way = lamps[i].xyz - pos;
        float far2 = dot(way, way);
        sum += lamps[i].w / (far2 + 0.5) * exp(-far2 * 0.07);
    }
    return hour + vec3(1.0, 0.55, 0.20) * min(sum * 2.4, 1.6);
}
// a letter upright to the eye, tall_px high, turned by `turn` to the right at its upper end
void put_letter(vec3 pos, float tall_px, float turn, float nearer_m) {
    vec2 corner = CORNER[gl_VertexID % 6], half_px = vec2(0.5, 1.0) * tall_px * 0.5;
    vec2 at = corner * half_px, way = vec2(sin(turn), cos(turn));
    at = vec2(at.x * way.y + at.y * way.x, at.y * way.y - at.x * way.x);
    vAt = vec2(corner.x, -corner.y) * 0.5 + 0.5;
    gl_Position = to_screen * vec4(pos, 1.0);
    gl_Position.xy += at / (0.5 * screen.xy) * gl_Position.w;
    gl_Position.z -= nearer_z(nearer_m, gl_Position.w);
}
void drop() {
    vec3 speed = vec3(aEast, aNorth, -aFall), pos = vec3(aX, aY, aZ) - origin.xyz - speed * uBack;
    float far = dot(pos - eye.xyz, fwd.xyz), px_per_m = screen.z / max(far, 0.1);
    if (far < 5.0) return;
    vec2 way = vec2(dot(speed, right.xyz), dot(speed, up.xyz)); // as the eye sees it
    float turn = atan(way.x, way.y);
    turn -= 3.14159265 * round(turn / 3.14159265); // a letter has no head
    int nth = gl_VertexID / 6; // the head, and one more on the way it came
    float strong = smoothstep(0.6, 2.4, aDiameter), tall_px = max(length(way) * SHUTTER_S * px_per_m / 2.0, 13.0);
    if (aDiameter < STREAK_FROM_MM) { // too small for a streak
        if (nth > 0) return;
        vGlyph = (hash_u(uint(gl_InstanceID)) & 1u) == 0u ? QUOTE : DOT;
        tall_px = clamp(tall_px * 0.7, 9.0, 18.0);
    } else {
        vGlyph = nth == 0 ? BAR : SECOND_LETTER[hash_u(uint(gl_InstanceID)) & 3u];
        if (vGlyph == BAR && abs(turn) > 0.5 * SLASH_RAD) {
            vGlyph = turn > 0.0 ? SLASH : BACKSLASH;
            turn -= sign(turn) * SLASH_RAD;
        }
        pos -= speed * (float(nth) * 0.85 * tall_px / max(length(way) * px_per_m, 1.0));
    }
    float near = clamp(21.0 / far, 0.6, 1.5);
    vColour = vec4(light_in_water(pos), min(near * mix(0.6, 1.1, strong) * (nth == 0 ? 1.0 : 0.6), 1.0));
    put_letter(pos, tall_px, turn, 0.0);
}
void splash() {
    float age = float(uNow - int(aStep)) * uStep - uBack;
    int nth = gl_VertexID / 6;
    vec3 pos = aLanding.xyz - origin.xyz;
    uint seed = hash_u(aStep * 7919u + uint(gl_InstanceID)), own = hash_u(seed + uint(nth) * 101u);
    bool is_foot = aSurface.x == 5u, is_puddle = aSurface.x == 0u && water_at(pos.xy).y > 1.5;
    bool is_pond = pond_at(pos.xy) < 0.98 && aSurface.x == 0u;
    float letter_m = 0.13, strong = smoothstep(0.5, 3.0, aLanding.w);
    if (is_pond || is_puddle || aSurface.x == 4u) { // a ring of ) runs out over the water, a quarter of a metre in a second
        float lives = mix(0.45, 1.0, strong), part = age / lives;
        if (nth >= 8 || part >= 1.0 || age < 0.0) return;
        if (is_pond) pos.z = water_z();
        float turn = float(nth) * 0.78539816, radius = 0.05 + 0.26 * age;
        pos.xy += (right.xy * cos(turn) + normalize(fwd.xy) * sin(turn) * 0.8) * radius;
        vGlyph = CLOSE; // turned along the ring
        vColour = vec4(light_in_water(pos), (1.0 - part) * mix(0.6, 1.0, strong));
        put_letter(pos, max(0.085 * screen.z / length(pos - eye.xyz), 9.0), -turn, 0.06);
        return;
    }
    // among grass it bursts on the blades
    vec4 tuft = tuft_at(pos.xy, vec2(0.0));
    if (aSurface.x == 0u || is_foot) pos.z += tuft.g * 2.55 * step(0.1, tuft.r) * mix(0.4, 0.95, unit(seed));
    bool bursts = aSurface.y == 1u;
    float lives = bursts ? mix(0.24, 0.40, strong) : 0.12, part = age / lives;
    if (part >= 1.0 || age < 0.0 || nth > (is_foot ? 7 : bursts ? 5 : 0)) return;
    if (nth == 0) { // where it struck: a spot that opens
        vGlyph = !bursts ? DOT : part < 0.35 ? RING : TILDE;
        letter_m *= bursts ? mix(0.8, 1.5, part) : 0.9;
    } else {
        float turn = (float(nth) + unit(own)) * 6.2831853 / 5.0, speed = mix(0.7, 1.5, unit(hash_u(own))) * mix(0.8, 1.2, strong) * (is_foot ? 1.5 : 1.0);
        pos.xy += vec2(cos(turn), sin(turn)) * speed * 0.9 * age;
        pos.z += max(speed * 0.95 * age - 4.905 * age * age, 0.0);
        vGlyph = part < 0.5 ? QUOTE : (own & 1u) == 0u ? DOT : COMMA;
    }
    vColour = vec4(light_in_water(pos), (1.0 - part * part) * mix(0.75, 1.0, strong));
    put_letter(pos, max(letter_m * screen.z / length(pos - eye.xyz), 9.0), 0.0, 0.05);
}
void main() {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vAt = vec2(0.0); vColour = vec4(0.0); vGlyph = 0.0;
    if (uSplash == 1) splash();
    else drop();
}
#else
in vec2 vAt;
flat in vec4 vColour;
flat in float vGlyph;
out vec4 outColour;
void main() {
    float ink = ink_at(vGlyph, vAt) * vColour.a;
    if (ink < 0.03) discard;
    outColour = vec4(vColour.rgb, ink);
}
#endif
