// Where a stone has touched the water: rings that go out and cross each other, drops, and the moon's image, which the
// rings break and which grows whole again behind them. For the water of a pond, a river or the sea alike.
// To hand over to whoever makes all water answer (feature/rays): `ring_slope` with uTouch is all that still_water needs.
uniform vec4 uTouch[24]; // place, how long ago, how strong (look_skim.h)
uniform vec4 uWay[24];   // the stone's way, m/s; the height of the water; 1: it sank there
uniform int uTouches, uPart;
uniform float uMoon;
// The camera never looks towards the true moon: its image hangs at this place of the picture, as slopes to the right
// and up, but only when the moon is up, and as bright as that is.
const vec2 MOON_HANGS = vec2(0.050, 0.070);
const float MOON_WIDE = 0.017; // half of it, by eye: four times the true one
const float RUNS_MPS = 0.40, SPREADS_M = 0.45; // no ring is farther out than that
const int DROPS = 22; // as in glr_skim.c

#ifdef VERTEX
out vec2 vAt;
flat out vec4 vColour;
flat out float vGlyph;
out float vWater; // its height
const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
vec2 on_water(vec2 slopes, float z) {
    vec3 way = fwd.xyz + right.xyz * slopes.x + up.xyz * slopes.y;
    return eye.xy + way.xy * ((z - eye.z) / min(way.z, -0.02));
}
void main() {
    vec2 corner = CORNER[gl_VertexID % 6];
    vAt = corner * vec2(0.5, -0.5) + 0.5;
    vGlyph = 0.0; vColour = vec4(0.0);
    if (uPart == 0) {
        float z = uTouches > 0 ? uWay[0].z : fresh.x;
        vec2 low = vec2(1e6), high = vec2(-1e6);
        for (int i = 0; i < uTouches; i++) {
            float reach = SPREADS_M + RUNS_MPS * uTouch[i].z;
            low = min(low, uTouch[i].xy - reach); high = max(high, uTouch[i].xy + reach);
        }
        if (uMoon > 0.0) { // one box for both, or what lies in both would be drawn twice
            for (int i = 0; i < 4; i++) {
                vec2 at = on_water(MOON_HANGS + 3.2 * MOON_WIDE * CORNER[i == 3 ? 5 : i], z);
                low = min(low, at); high = max(high, at);
            }
        }
        vWater = z;
        gl_Position = gl_InstanceID > 0 || low.x > high.x ? vec4(2.0, 2.0, 2.0, 1.0)
                                                           : to_screen * vec4(mix(low, high, corner * 0.5 + 0.5), z + 0.01, 1.0);
        return;
    }
    // the drops: thrown up round the stone, more of them ahead, and gone as they come down again
    vec4 touch = uTouch[gl_InstanceID], way = uWay[gl_InstanceID];
    int nth = gl_VertexID / 6;
    uint seed = hash_at(ivec2(nth, int(touch.w * 1000.0)), uint(int(floor((touch.x + origin.x) * 50.0))));
    float turn = 6.2831853 * unit(seed), hard = touch.w, own = unit(hash_u(seed)), t = touch.z;
    float up_mps = (way.w > 0.5 ? 1.6 : 0.9 + 1.5 * min(hard, 1.2)) * (0.45 + 0.75 * own);
    vec2 out_mps = vec2(cos(turn), sin(turn)) * (0.25 + 0.55 * unit(hash_u(seed ^ 9u))) * (0.5 + hard) + (way.w > 0.5 ? vec2(0.0) : way.xy * 0.16 * own);
    float z = up_mps * t - 4.905 * t * t;
    vWater = way.z;
    if (z < 0.0 || float(nth) > float(DROPS) * (0.25 + 0.9 * min(hard, 1.0))) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }
    vec3 pos = vec3(touch.xy + out_mps * (t + 0.02), way.z + z + 0.02);
    float letter = max(0.030 + 0.022 * own, 5.0 * length(eye.xyz - pos) / screen.z);
    vGlyph = own < 0.3 ? 7.0 : own < 0.6 ? 14.0 : own < 0.85 ? 79.0 : 10.0; // ' . o *
    vec3 stage = stage_of(pos, vec3(0.0, 0.0, 1.0));
    vColour = vec4(vec3(0.75, 0.88, 1.0) * (0.35 + 0.9 * stage), 0.95);
    gl_Position = to_screen * vec4(pos + (right.xyz * corner.x * 0.6 + up.xyz * corner.y) * letter, 1.0);
}
#else
in vec2 vAt;
flat in vec4 vColour;
flat in float vGlyph;
in float vWater;
out vec4 outColour;

// One splash is a parcel of waves: those of 35 cm run ahead at 0.37 m/s and the shorter ones of 16 cm follow at 0.25, and
// in each parcel the crests go twice as fast as the parcel does, come up at its rear and are gone at its front.
vec2 ring_slope(vec2 at) {
    vec2 sum = vec2(0.0);
    for (int i = 0; i < uTouches; i++) {
        vec2 off = at - uTouch[i].xy;
        float far = length(off), t = uTouch[i].z;
        if (far > SPREADS_M + RUNS_MPS * t) continue;
        float wide = 0.09 + 0.045 * t, longs = (far - 0.05 - 0.37 * t) / (wide * 1.5), shorts = (far - 0.04 - 0.25 * t) / wide;
        float slope = 0.38 * sin(18.0 * (far - 0.74 * t)) * exp(-longs * longs - t * 0.16) + 0.55 * sin(39.0 * (far - 0.50 * t)) * exp(-shorts * shorts - t * 0.42);
        sum += off / max(far, 0.02) * slope * uTouch[i].w / sqrt(1.0 + 2.5 * far);
    }
    return sum;
}
// The moon in water that is tilted by `tilt` there: 0 beside its image
// row: calm water shifts whole strips to the side, more of it towards the rim, and leaves some out
float moon_in(vec2 slopes, vec2 tilt, float row) {
    vec2 off = (slopes - MOON_HANGS + 0.55 * vec2(dot(tilt, right.xy), 0.5 * dot(tilt, normalize(fwd.xy)))) / MOON_WIDE;
    float own = unit(hash_u(uint(int(row) + 4096))), sways = sin(screen.w * (0.7 + own) + 40.0 * own);
    off.x += (0.10 + 0.34 * abs(off.y)) * sways;
    off.y *= 0.86;
    float gap = step(0.72, own) * smoothstep(0.25, 0.8, abs(off.y)) * smoothstep(-0.2, 0.6, sways);
    return smoothstep(1.08, 0.92, length(off)) * (1.0 - gap) + 0.10 * exp(-0.7 * dot(off, off));
}
void main() {
    if (uPart == 1) {
        float ink = ink_at(vGlyph, vAt);
        if (ink < 0.05) discard;
        outColour = vec4(vColour.rgb * world_left(), ink * vColour.a);
        return;
    }
    vec2 px = (gl_FragCoord.xy - 0.5 * screen.xy) / screen.z;
    vec3 way = fwd.xyz + right.xyz * px.x + up.xyz * px.y;
    vec2 top = eye.xy + way.xy * ((vWater - eye.z) / way.z);
    float px_m = length(eye.xyz - vec3(top, vWater)) / screen.z;
    // signs that keep their cells and only change their light
    vec2 CELL_M = vec2(0.054, 0.086) * exp2(max(ceil(log2(px_m / 0.0125)), 0.0));
    vec2 across = right.xy, ahead = normalize(fwd.xy), place = to_world(top);
    vec2 grid = vec2(dot(place, across), dot(place, ahead)) / CELL_M;
    grid.x += 31.0 * unit(hash_u(uint(int(floor(grid.y)) + 4096)));
    vec2 cell = floor(grid), at = grid - cell;
    uint seed = hash_at(ivec2(cell), 57u);
    vec2 off = (0.5 - at) * CELL_M, centre = top + across * off.x + ahead * off.y;
    bool is_water = pond.z > 0.0 ? pond_at(centre) < 0.94 : height_at(centre) < vWater - 0.01;
    vec2 slope = ring_slope(centre);
    float steep = length(slope);
    vec3 to = vec3(centre, vWater) - eye.xyz;
    vec2 slopes = vec2(dot(to, right.xyz), dot(to, up.xyz)) / dot(to, fwd.xyz);
    float moon = uMoon > 0.0 ? moon_in(slopes, slope, floor(grid.y)) * uMoon : 0.0;
    float shows = smoothstep(0.006, 0.040, steep);
    if (!is_water || max(shows, moon) < 0.02) discard;

    vec3 sight = normalize(to), tilted = normalize(vec3(-slope, 1.0));
    vec3 seen = reflect(sight, tilted);
    seen.z = abs(seen.z);
    vec3 calm = sky_colour(vec3(sight.xy, -sight.z)), sky_ = sky_colour(seen);
    // the flank that throws the light of moon or sun into the eye
    vec3 half_ = normalize(to_light.xyz - sight);
    vec2 needs = half_.xy / max(half_.z, 0.05);
    needs *= min(1.0, 0.22 / max(length(needs), 1e-3)); // so steep are the steepest: nearer to it is all they can
    vec2 miss = -slope - needs;
    float glint = exp(-dot(miss, miss) / 0.012);
    vec3 hue = mix(vec3(0.62, 0.80, 1.0), lit_rgb.rgb / max(luminance(lit_rgb.rgb), 1e-3), 0.5);
    float flank = 0.5 + 0.5 * dot(slope, -ahead) / max(steep, 1e-3); // that one shows the sky over the horizon, the other the deep
    vec3 light = hue * (0.04 + 0.75 * flank * flank * flank + 1.30 * glint) * smoothstep(0.0, 0.14, steep) * mix(0.55, 1.0, lit_rgb.w) + max(sky_ - calm, 0.0) * 1.2;
    float glyph = one_of(steep > 0.16 ? FOUR(94, 29, 9, 94) : FOUR(94, 13, 94, 14), seed); // ~ = ) ~ on a steep one, ~ - ~ . else
    float ink = sign_ink(glyph, at, CELL_M.x / px_m);
    vec3 deep = vec3(0.0022, 0.0075, 0.0095);
    vec3 colour = mix(deep + 0.05 * light, light, ink);
    float covers = shows * 0.92;
    // the moon: a closed body of signs
    float disc = sign_ink(one_of(FOUR(32, 3, 10, 5), seed >> 5), at, CELL_M.x / px_m); // @ # * %
    colour = mix(colour, vec3(0.95, 0.92, 0.80) * mix(0.20, 1.25, disc), min(moon, 1.0));
    outColour = vec4(colour * world_left(), max(covers, min(moon * 1.2, 0.97)));
}
#endif
