// A shell (glr_fireworks.c): the fire and smoke out of the tube, the shell on its way up, its stars with what they leave behind, and its smoke. Every letter finds
// its own place from the time since the burst, by the flight that fireworks.c has too. Colours are multiplied already.
#ifdef VERTEX
uniform int uDraws;     // one of these:
const int STARS = 0, SMOKE = 1, RISE = 2, MUZZLE = 3;
uniform vec4 uFrom;     // where it burst (before that: the muzzle), from the origin; seconds since
uniform vec4 uThrown;   // a star: how fast at first, how fast it falls in still air, how long it burns, how long its trail lasts; on its way up: m/s, how fast it falls
uniform int uStars, uTrail; // how many; letters in a whole trail
uniform vec4 uHeart;    // colour of those in the middle, which are thrown less far; their share
uniform vec3 uStar, uLater, uEmber;
uniform float uChangesAt; // from this share of its life on a star burns in uLater
uniform int uFlat, uSeed;
uniform vec2 uAir;      // the wind up there
uniform vec4 uLightAt[FIREWORKS_KEPT];
uniform vec4 uLight[FIREWORKS_KEPT];
uniform int uLights;
out vec2 vAt;
flat out vec4 vColour;
flat out float vGlyph;
const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
const float G = 9.81, TAU = 6.2831853;
const float EMBER_FALLS_MPS = 0.9; // a crumb of charcoal is so light that it soon hangs in the wind

vec3 flown(vec3 mps, float falls, float s) { // firework_flown
    float brakes_m = falls * falls / G;
    vec3 wind_ = vec3(uAir, 0.0), way = wind_ * s, goes = mps - wind_;
    for (int i = 0; i < FIREWORK_FLOWN_STEPS; i++) {
        float dt = s * float(2 * i + 1) / float(FIREWORK_FLOWN_STEPS * FIREWORK_FLOWN_STEPS);
        goes.z -= 0.5 * G * dt;
        float speed = max(length(goes), 1e-3), slows = 1.0 + speed * dt / brakes_m;
        way += goes * brakes_m * log(slows) / speed;
        goes /= slows;
        goes.z -= 0.5 * G * dt;
    }
    return way;
}
// evenly to all sides however many there are: each next point lies in the largest gap (Roberts' R2 sequence)
vec3 any_side(int nth, float from) {
    float z = 1.0 - 2.0 * fract(float(nth) * 0.7548776662 + from), turn = TAU * fract(float(nth) * 0.5698402910 + 7.0 * from);
    return vec3(sqrt(max(1.0 - z * z, 0.0)) * vec2(cos(turn), sin(turn)), z);
}
float from_seed(int salt) { return unit(hash_u(uint(uSeed) * 31u + uint(salt))); }
vec3 on_ring(int nth) {
    float turn = TAU * fract(float(nth) * 0.6180339887), lies = TAU * from_seed(3);
    vec3 axis = normalize(vec3(cos(lies), sin(lies), 0.9)), one = normalize(cross(axis, vec3(0.0, 0.0, 1.0)));
    return cos(turn) * one + sin(turn) * cross(axis, one);
}
bool in_heart(int star) { return unit(hash_u(uint(star) * 7919u + 11u)) < uHeart.w; }
vec3 thrown(int star) { // m/s
    bool is_heart = in_heart(star);
    vec3 way = uFlat == 1 && !is_heart ? on_ring(star) : any_side(star, from_seed(1));
    float uneven = 1.0 + 0.05 * (unit(hash_u(uint(star) * 131u + uint(uSeed))) - 0.5);
    return way * uThrown.x * uneven * (is_heart ? 0.30 : 1.0);
}
void hide() { gl_Position = vec4(0.0, 0.0, 2.0, 1.0); vColour = vec4(0.0); vGlyph = 14.0; vAt = vec2(0.0); }
void show(vec3 at, float half_m, float least_px) { // the sign stands upright and is never smaller in the picture than so many pixels
    vec2 corner = CORNER[gl_VertexID % 6];
    at = mirrored(at);
    float size = max(half_m, least_px * screen.y / 1920.0 * dot(at - eye.xyz, fwd.xyz) / screen.z);
    vAt = vec2(corner.x, -corner.y) * 0.5 + 0.5;
    if (uMirror > 0.0) vColour.rgb *= 0.80; // by eye: at so flat a look true water gives back less
    gl_Position = laid_in_water(at + (right.xyz * corner.x * 0.6 + up.xyz * corner.y) * size);
}
void draw_star(int star, int behind) { // behind: 0 the star itself, 1 .. the letters of its trail
    float burns = uThrown.z * mix(0.82, FIREWORK_LAST_STAR, unit(hash_u(uint(star) * 613u + uint(uSeed)))), s = uFrom.w;
    uint own = hash_u(uint(star) * 257u + uint(behind) * 65537u + uint(uSeed));
    if (behind == 0) {
        if (s >= burns) { hide(); return; }
        float share = s / uThrown.z, left = 1.0 - smoothstep(0.80, 1.0, s / burns);
        vec3 colour = in_heart(star) ? uHeart.rgb : mix(uStar, uLater, smoothstep(uChangesAt - 0.03, uChangesAt + 0.05, share + 0.05 * (unit(own) - 0.5)));
        colour = mix(colour, vec3(1.0, 0.9, 0.75), 0.75 * exp(-s / 0.10)); // white in the burst
        float beat = 0.80 + 0.20 * sin(screen.w * (19.0 + 9.0 * unit(own)) + TAU * unit(own >> 3));
        vColour = vec4(colour * 3.4 * beat * mix(0.25, 1.0, left) * world_left(true), 0.9);
        vGlyph = one_of(FOUR(10, 11, 56, 10), (own >> 4) + uint(screen.w * 6.0)); // * + X *
        show(uFrom.xyz + flown(thrown(star), uThrown.y, s), 0.34 * mix(0.6, 1.0, left), 8.5 * mix(0.6, 1.0, left));
        return;
    }
    // Each crumb stays where the star has left it, so the letters of a trail do not run after the star.
    float apart = uThrown.w / float(uTrail), left_at = (floor(s / apart) - float(behind - 1)) * apart, old = s - left_at;
    if (left_at <= 0.03 || left_at > burns || old < 0.0 || old > uThrown.w) { hide(); return; }
    float cools = old / uThrown.w;
    vec3 at = uFrom.xyz + flown(thrown(star), uThrown.y, left_at) + vec3(uAir * old, -EMBER_FALLS_MPS * old);
    at += 0.35 * cools * (vec3(unit(own), unit(own >> 2), unit(own >> 4)) - 0.5);
    float glows = exp(-2.6 * cools) * (1.0 - cools) * mix(0.45, 1.25, unit(hash_u(own)));
    vColour = vec4(mix(uEmber, vec3(0.9, 0.12, 0.03), 0.6 * cools) * 1.7 * glows * world_left(true), 0.8 * min(3.0 * glows, 1.0));
    vGlyph = cools < 0.35 ? one_of(FOUR(11, 26, 1, 27), own >> 5) : one_of(FOUR(26, 7, 14, 12), own >> 5); // + : ! ; then : ' . ,
    show(at, 0.28, 7.5);
}
void draw_smoke(int nth) { // it hangs where the stars have flown, spreads and goes with the wind; the next burst shines through it
    float s = uFrom.w, mine = unit(hash_u(uint(nth) * 911u + uint(uSeed))), made_at = 0.05 + 0.5 * mine, old = s - made_at;
    if (old <= 0.0) { hide(); return; }
    int star = nth * 3 + 1;
    vec3 at = uFrom.xyz + flown(thrown(star), uThrown.y, made_at * mix(0.3, 1.0, unit(hash_u(uint(nth))))) + vec3(uAir * old, 0.0);
    vec3 curls = vec3(sin(0.31 * at.z + 0.35 * s + 6.0 * mine), cos(0.27 * at.x + 0.30 * s + 9.0 * mine), sin(0.29 * at.y - 0.33 * s));
    at += curls * min(0.45 * old, 3.0);
    float thick = smoothstep(0.0, 0.8, old) * (1.0 - smoothstep(0.45, 1.0, s / FIREWORK_SMOKE_S));
    vec3 lit = 0.030 * (lit_rgb.rgb + 1.5 * shade_rgb.rgb);
    for (int i = 0; i < uLights; i++) {
        vec3 way = uLightAt[i].xyz - at;
        lit += uLight[i].rgb * 0.34 / (1.0 + dot(way, way) / 260.0);
    }
    vColour = vec4(lit * mix(0.55, 1.3, mine) * world_left(), 0.55) * thick;
    vGlyph = one_of(FOUR(94, 8, 9, 83), hash_u(uint(nth)) >> 7); // ~ ( ) s
    show(at, 0.65 + 0.075 * old, 10.0);
}
void draw_rise(int nth) { // the shell is dark; a charge on it burns and leaves a faint golden tail
    float left_at = nth == 0 ? uFrom.w : (floor(uFrom.w * 42.0) - float(nth - 1)) / 42.0, old = uFrom.w - left_at;
    if (left_at <= 0.0) { hide(); return; }
    float cools = old * 42.0 / float(33);
    uint own = hash_u(uint(nth) * 77u + uint(left_at * 42.0 + 0.5));
    vec3 at = uFrom.xyz + flown(uThrown.xyz, uThrown.w, left_at) + vec3(uAir, -1.5) * old + 0.30 * old * (vec3(unit(own), unit(own >> 2), 0.0) - 0.5);
    vColour = vec4(mix(vec3(1.0, 0.62, 0.22), vec3(0.8, 0.16, 0.04), cools) * (nth == 0 ? 2.2 : 0.95 * (1.0 - cools)) * world_left(true), 0.8 * (1.0 - cools));
    vGlyph = nth == 0 ? 10.0 : one_of(FOUR(26, 7, 14, 1), own >> 5); // * then : ' . !
    show(at, 0.10, nth == 0 ? 7.0 : 5.0);
}
void draw_muzzle(int nth) { // a cone of fire that is smoke a moment later; the air stops it within a few metres
    float s = uFrom.w, mine = unit(hash_u(uint(nth) * 389u + uint(uSeed)));
    vec3 aside = any_side(nth, 0.37), way = normalize(uThrown.xyz) + 0.30 * aside;
    vec3 at = uFrom.xyz + flown(way * mix(4.0, 34.0, mine * mine), 3.0, min(s, 1.2)) + vec3(uAir * 0.35, 0.35) * s + aside * 0.45 * sqrt(s);
    float burns = exp(-s / mix(0.05, 0.16, mine)), thick = smoothstep(3.4, 0.6, s) * smoothstep(0.0, 0.03, s) * smoothstep(1.2, 2.8, distance(at, eye.xyz)); // before the lens a sign would be a slab
    vec3 grey = 0.16 * lit_rgb.rgb + 0.10 * shade_rgb.rgb;
    vColour = vec4(mix(grey * mix(0.5, 1.3, unit(hash_u(uint(nth)))), vec3(3.4, 1.9, 0.65), burns) * world_left(true), 0.7) * thick;
    vGlyph = burns > 0.35 ? one_of(FOUR(3, 10, 5, 32), uint(nth)) : one_of(FOUR(94, 8, 9, 83), uint(nth)); // # * % @ then ~ ( ) s
    show(at, mix(0.022, 0.050, mine) * (1.0 + 0.7 * s), 5.0);
}
void main() {
    if (uDraws == STARS) draw_star(gl_InstanceID % uStars, gl_InstanceID / uStars);
    else if (uDraws == SMOKE) draw_smoke(gl_InstanceID);
    else if (uDraws == RISE) draw_rise(gl_InstanceID);
    else draw_muzzle(gl_InstanceID);
}
#else
in vec2 vAt;
flat in vec4 vColour;
flat in float vGlyph;
out vec4 outColour;
void main() {
    float ink = ink_at(vGlyph, vAt);
    if (ink < 0.02) discard;
    outColour = vColour * ink;
}
#endif
