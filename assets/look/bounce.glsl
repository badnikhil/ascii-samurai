// One bounce of light: what is lit throws its colour onto what is near it. Rays are marched through a grid of the lit
// colours round her, by this shader: no ray tracing hardware. The grid is filled from the finished pictures and keeps
// what has left them, so light comes from beside the picture too. A ray that meets nothing brings the colour of the sky
// there. Three passes, glr_bounce.c:
// GRID: each cell looks where it is in the picture and takes the colour seen there; a: how much of the cell is filled.
// GATHER: from each place that is seen, rays into the half of space before it; the mean with the picture before.
// SMOOTHED: neighbours at the same depth. bounced() in seen.glsl reads that in the next picture.
// not dimmed: it works on the finished picture
#ifdef VERTEX
out vec2 vUv;
flat out float vSkyGain; // from sky_colour() to the light that an open place gets from the sky at this hour (look_light.c)
void main() {
    float mean = 0.0;
    for (int i = 0; i < 16; i++) {
        float turn = 2.4 * float(i), out2 = (float(i) + 0.5) / 16.0;
        mean += luminance(sky_colour(vec3(sqrt(out2) * vec2(cos(turn), sin(turn)), sqrt(1.0 - out2)))) / 16.0;
    }
    vSkyGain = luminance(flat_sky()) / max(mean, 1e-5);
    vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
    vUv = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
#else
in vec2 vUv;
flat in float vSkyGain;
out vec4 outColour;
uniform sampler2DMS uDepth;
uniform sampler2D uHerForm;
uniform sampler3D uLightGrid;
uniform vec3 uCorner; // of the grid, in cells of the world
const vec3 CELLS = vec3(BOUNCE_CELLS, BOUNCE_CELLS, BOUNCE_LAYERS);
float land_is_dark() { return smoothstep(0.05, 0.0, snow_lies.z); } // on white snow the light is seen as it is, on dark soil it needs help
uint seed = hash_at(ivec2(gl_FragCoord.xy), floatBitsToUint(screen.w)); // another one in each picture, the same while time stands
float roll() { seed = hash_u(seed + 0x9e3779b9u); return unit(seed); }
vec3 vivid(vec3 colour, float more) { return max(mix(vec3(luminance(colour)), colour, more), 0.0); } // by eye: it is the colour one should see, not more light

#ifdef GRID
uniform sampler2D uPicture;
uniform vec3 uLastCorner;
uniform float uLayer;
const int TRIES = 6;
const float THICK = 2.0; // cells that a surface counts as filled behind what is seen: thinner, and land seen at a slant is not caught
uniform float uWaited; // so many pictures since this layer was drawn last
const float KEPT = 0.88, REMEMBERED = 0.9995; // of the last in each picture; what nobody sees any more fades in some ten seconds
// By eye: colours are thrown on more strongly than they are, dim ones most, or nobody sees it. What is bright is held:
// snow under a bench would light itself brighter and brighter, and the light of a flame comes from lamps.glsl already.
const float STRENGTH = 12.0, HELD = 15.0, HELD_MORE = 60.0;
// how far a place lies behind what the picture shows there, metres; px: where that is
float behind_picture(vec3 at, out vec2 px) {
    vec4 there = to_screen * vec4(at, 1.0);
    px = (there.xy / there.w * 0.5 + 0.5) * screen.xy;
    if (there.w <= 0.0 || any(lessThan(px, vec2(1.0))) || any(greaterThan(px, screen.xy - 1.0))) return 1e6; // beside the picture: as good as hidden
    return distance(at, eye.xyz) - seen_m(uDepth, px);
}
void main() {
    vec3 slot = vec3(floor(gl_FragCoord.xy), uLayer), cell = uCorner + mod(slot - uCorner, CELLS); // the grid wraps, so nothing moves in it when she walks
    bool is_known = all(greaterThanEqual(cell, uLastCorner)) && all(lessThan(cell, uLastCorner + CELLS));
    outColour = is_known ? texelFetch(uLightGrid, ivec3(slot), 0) * pow(REMEMBERED, uWaited) : vec4(0.0);
    vec3 sum = vec3(0.0);
    float strength = STRENGTH * mix(0.5, 1.0, land_is_dark());
    float seen = 0.0, filled = 0.0, weights = 1e-4;
    vec2 px;
    // PERF: most cells lie deep in the ground or high in the air: one look at the middle is enough for them
    float middle_m = behind_picture((cell + 0.5) * BOUNCE_CELL_M - origin.xyz, px);
    if (middle_m > (THICK + 1.0) * BOUNCE_CELL_M) return;
    bool is_in_air = middle_m < -1.5 * BOUNCE_CELL_M;
    if (is_in_air) seen = 1.0;
    for (int i = 0; i < TRIES && !is_in_air; i++) {
        float behind_m = behind_picture((cell + vec3(roll(), roll(), roll())) * BOUNCE_CELL_M - origin.xyz, px);
        if (behind_m > THICK * BOUNCE_CELL_M) continue; // hidden
        seen += 1.0;
        if (behind_m < -0.5 * BOUNCE_CELL_M) continue; // empty
        vec3 colour = textureLod(uPicture, px / screen.xy, 0.0).rgb;
        if (is_somebody(uHerForm, uDepth, px)) colour *= 0.15 * lit_rgb.w; // she is drawn brighter than the land, and by night by a light for the eye alone
        // The mean of what shines, not of the place: the black between letters is no dark ground.
        float level = luminance(colour);
        sum += vivid(colour, 1.5) * level * strength / (1.0 + (HELD + HELD_MORE * level) * level);
        weights += level;
        filled += 1.0;
    }
    if (seen > 0.0) outColour = mix(outColour, vec4(sum / weights, 1.0) * filled / seen, is_known ? 1.0 - pow(KEPT, uWaited) : 1.0);
}
#endif

#ifdef GATHER
const float REACH_M = 5.0, OFF_M = 1.3 * BOUNCE_CELL_M; // a ray begins so far off, or it meets its own place
const int STEPS = 14;
vec3 way_to(vec2 px) { return normalize(fwd.xyz + (right.xyz * (px.x - 0.5 * screen.x) + up.xyz * (px.y - 0.5 * screen.y)) / screen.z); }
vec3 place_at(vec2 px) { return eye.xyz + way_to(px) * seen_m(uDepth, px); }
vec3 nearer(vec3 a, vec3 b) { return dot(a, a) < dot(b, b) ? a : b; }
vec3 normal_there(vec2 px, vec3 at) {
    vec3 to_eye = normalize(eye.xyz - at);
    if (is_somebody(uHerForm, uDepth, px)) {
        vec2 side = texelFetch(uHerForm, ivec2(px), 0).xy;
        return normalize(right.xyz * side.x + cross(right.xyz, fwd.xyz) * side.y - fwd.xyz * sqrt(max(1.0 - dot(side, side), 0.0)));
    }
    if (at.z - height_at(at.xy) < 0.6 && tuft_at(at.xy, vec2(0.0)).r > 0.05) return normal_at(at.xy, 0.7); // blades of grass have no side
    vec2 x = vec2(3.0, 0.0), y = x.yx;
    vec3 across = nearer(place_at(px + x) - at, at - place_at(px - x)), upward = nearer(place_at(px + y) - at, at - place_at(px - y));
    vec3 normal = normalize(cross(across, upward) + 1e-7);
    return dot(normal, to_eye) < 0.0 ? -normal : normal;
}
// sky: how much of its light comes to the place at all; full: how full its colour is there
vec3 light_along(vec3 at, vec3 ray, float sky, float full) {
    vec3 middle = (uCorner + 0.5 * CELLS) * BOUNCE_CELL_M - origin.xyz, room = (0.5 * CELLS - 1.0) * BOUNCE_CELL_M;
    vec3 light = vec3(0.0);
    float free = 1.0, jitter = roll(), last_m = 0.0;
    for (int i = 0; i < STEPS && free > 0.05; i++) {
        float share = (float(i) + jitter) / float(STEPS);
        float far_m = REACH_M * share * mix(0.45, 1.0, share), cells = (far_m - last_m) / BOUNCE_CELL_M; // close by the steps are short
        vec3 there = at + ray * far_m;
        last_m = far_m;
        if (any(greaterThan(abs(there - middle), room))) break;
        vec4 met = textureLod(uLightGrid, (there + origin.xyz) / (CELLS * BOUNCE_CELL_M), 0.0);
        float stopped = 1.0 - pow(1.0 - min(met.a, 0.99), cells); // a long step goes through several cells
        light += free * stopped * met.rgb / max(met.a, 0.01);
        free *= 1.0 - stopped;
    }
    light *= float(has(BOUNCE));
    return has(SKYLIGHT) && ray.z > 0.0 ? light + free * sky * vivid(sky_colour(ray), full) : light;
}
void main() {
    vec2 px = floor(vUv * screen.xy) + 0.5;
    float far = seen_m(uDepth, px);
    vec3 at = place_at(px), normal = normal_there(px, at), sum = vec3(0.0);
    bool is_on_her = is_somebody(uHerForm, uDepth, px);
    // at dusk the sky is rose of itself, and helped it made all the ground violet
    float dusk = smoothstep(-0.21, -0.15, to_sun.z) * (1.0 - smoothstep(0.0, 0.10, to_sun.z));
    float full = is_on_her ? 0.30 : mix(mix(1.0, 2.2, land_is_dark()), 0.6, dusk * land_is_dark()); // dark soil shows no colour unless it is helped; her white silk was pink under a red sky
    float sky = (is_on_her ? mix(3.2, 1.0, to_light.w) : 1.6) * vSkyGain * sky_open(at + before_wall(normal)); // the rays reach 5 m: a house higher up is in that
    int rays = 1 + int(3.0 * max(2.0 * quality[QUALITY_BLUR] - 1.0, 0.0) + 0.5); // fewer when time is short, as the corners
    for (int i = 0; i < rays; i++) {
        float z = 2.0 * roll() - 1.0, turn = 6.2831853 * roll();
        vec3 ball = vec3(sqrt(1.0 - z * z) * vec2(cos(turn), sin(turn)), z);
        sum += light_along(at + normal * OFF_M, normalize(normal + 0.999 * ball), sky, full); // more rays straight ahead: how squarely light falls is in that
    }
    vec4 there = to_last * vec4(at, 1.0), before = textureLod(uBounce, there.xy / there.w * 0.5 + 0.5, 0.0);
    bool is_known = all(lessThan(abs(there.xy), vec2(there.w))) && abs(before.a - far) < 0.25;
    outColour = vec4(mix(sum / float(rays), before.rgb, is_known ? 0.94 : 0.0), far);
}
#endif

#ifdef SMOOTHED
uniform sampler2D uGlow; // what GATHER has drawn
void main() {
    ivec2 texel = ivec2(gl_FragCoord.xy), last = textureSize(uGlow, 0) - 1;
    vec4 here = texelFetch(uGlow, texel, 0);
    vec4 sum = vec4(here.rgb, 1.0);
    for (int i = 0; i < 8; i++) {
        ivec2 by = 2 * ivec2[](ivec2(-1, -1), ivec2(0, -1), ivec2(1, -1), ivec2(-1, 0), ivec2(1, 0), ivec2(-1, 1), ivec2(0, 1), ivec2(1, 1))[i];
        vec4 there = texelFetch(uGlow, clamp(texel + by, ivec2(0), last), 0);
        sum += vec4(there.rgb, 1.0) * smoothstep(0.30, 0.05, abs(there.a - here.a));
    }
    outColour = vec4(sum.rgb / sum.a, here.a);
}
#endif
#endif
