// Mist: air that scatters the light of the sun, the moon and the lamps to the eye. glr_mist.c draws it in three programs:
// MARCH, small: along each line of sight, how much light the mist adds (rgb) and how much it leaves of what is behind (a);
// EVEN_OUT, as small: each texel the mean of 4 by 4 of the first, so it lies on the corner in their middle; then over the picture: as light on the signs there, and as signs of its own where it is thick.
#ifdef VERTEX
void main() { gl_Position = vec4((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1, 0.0, 1.0); }
#else
uniform sampler2DMS uDepth;
uniform vec2 uSmall; // the size of the small picture, in its own pixels
layout(location = 0) out vec4 outColour;
vec3 way_through(vec2 px) { // from the eye through that pixel, 1 m long
    vec2 off = (px - 0.5 * screen.xy) / screen.z;
    return normalize(fwd.xyz + right.xyz * off.x + up.xyz * off.y);
}

const float REACH_M = 45.0; // no mist farther from the eye

#ifdef MARCH
layout(location = 1) out float outFar; // how far off is what is seen there
uniform float uSteps; // at most
const float STEPS_A_METRE = 1.0, STEPS_LEAST = 8.0;
const float TOP_M = 7.0; // no mist higher over her feet
// all by eye
const float THIN = 0.030, THIN_TALL_M = 2.6;    // of the light lost in a metre near the ground; it thins with height
const float DENSE = 0.45, DENSE_TALL_M = 0.60;  // the same in hollows and over water
const float HOLLOW_M = 1.2;                     // so far under the land around it a place is all hollow
const float SUN_GAIN = 0.26, LAMP_GAIN_IN_MIST = 5.0, SKY_GAIN = 0.22, BURST_GAIN = 0.10; // the last: of SUN_GAIN; fireworks would drown the picture in one colour

// x: how high the ground or the water lies there, on the mean of some metres; y: 0 open land .. 1 water or a hollow
vec2 land_under(vec2 xy) {
    vec2 uv = (xy + origin.xy + 0.5) / vec2(textureSize(uHeight, 0));
    // the smaller copies of the heights are means over 6 m and 32 m
    float ground = textureLod(uHeight, uv, 2.5).r - origin.z, around = textureLod(uHeight, uv, 5.0).r - origin.z;
    float damp = clamp((around - ground) / HOLLOW_M, 0.0, 1.0), deep_m = water_at(xy).x;
    damp = max(damp, smoothstep(-0.4, 0.1, deep_m)); // rivers and lakes
    damp = max(damp, smoothstep(1.4, 1.0, pond_at(xy))); // the pond of a garden
    if (deep_m > 0.0) ground = max(ground, textureLod(uHeight, uv, 0.0).r - origin.z + deep_m);
    return ground < origin.w ? vec2(origin.w, 1.0) : vec2(ground, damp); // or the sea
}
// Banks of mist some metres wide, 0..1. They drift with the air, the larger ones slower; air.xy starts again at 0 after 8 boxes.
float bank_at(vec3 pos) {
    vec2 at = pos.xy + mod(origin.xy, 8.0 * LOOK_SEED_BOX_M) + 0.8 * (pos.z + origin.z);
    float narrow = textureLod(uClouds, (at - air.xy) / LOOK_SEED_BOX_M, 0.0).r;
    float broad = textureLod(uClouds, (at.yx - 0.5 * air.yx) / (2.0 * LOOK_SEED_BOX_M), 0.0).r;
    return smoothstep(0.30, 0.70, 0.5 * (narrow + broad));
}
// the share of light that a metre of the mist scatters there
float mist_at(vec3 pos) {
    vec2 land = land_under(pos.xy);
    float up_m = max(pos.z - land.x, 0.0);
    return air.z * (0.25 + 1.5 * bank_at(pos)) * (THIN * exp(-up_m / THIN_TALL_M) + DENSE * land.y * exp(-up_m / DENSE_TALL_M));
}
// 1 where the sun or the moon reaches. She is in the near map alone, far crowns are in the far one alone: both are asked
float sun_at(vec3 pos) {
    vec3 near = (to_shadow[0] * vec4(pos, 1.0)).xyz, far = (to_shadow[1] * vec4(pos, 1.0)).xyz;
    float lit = 1.0;
    if (max(abs(far.x), abs(far.y)) < 0.98) lit = textureLod(uShadowFar, far * 0.5 + 0.5, 0.0);
    if (max(abs(near.x), abs(near.y)) < 0.98) lit = min(lit, textureLod(uShadowNear, near * 0.5 + 0.5, 0.0));
    return lit * cloud_light(pos.xy);
}
// PERF: the lamps whose light a line of sight comes through; most lines have none
int lamps_met[LAMPS_SHINING], lamps_met_count = 0;
void meet_lamps(vec3 way, float from_m, float to_m) {
    for (int i = 0; i < lamp_count.x; i++) {
        vec3 to = lamp_now[i].xyz - eye.xyz, off = to - way * clamp(dot(to, way), from_m, to_m);
        if (lamp_now[i].w > 0.0 && dot(off, off) < LAMP_REACH_M * LAMP_REACH_M) lamps_met[lamps_met_count++] = i;
    }
}
float lamps_at(vec3 pos) {
    float sum = 0.0;
    for (int k = 0; k < lamps_met_count; k++) {
        int i = lamps_met[k];
        vec3 way = lamp_now[i].xyz - pos;
        float far2 = dot(way, way);
        if (far2 > LAMP_REACH_M * LAMP_REACH_M) continue;
        float light = lamp_now[i].w * lamp_falls(far2 + 0.1);
        if (i < LAMPS_WITH_SHADOW && lamp_door[i].z > 0.0) light *= DOOR_GLOW;
        else if (i < LAMPS_WITH_SHADOW && lamp_inside[i].w > 0.0) light *= lamp_free(i, pos, lamp_now[i].xyz) * (lamp_door[i].w > 2.5 ? 2.5 : 1.0); // by eye: a blade of light out of a cut door
        sum += light;
    }
    return sum;
}
// Mist throws light mostly onward, so it shines towards the sun (Henyey and Greenstein); a part has been thrown so often
// that it goes every way. 1 on average.
float thrown_on(float cosine) {
    const float G = 0.76, EVERY_WAY = 0.3;
    return mix((1.0 - G * G) / pow(1.0 + G * G - 2.0 * G * cosine, 1.5), 1.0, EVERY_WAY);
}

void main() {
    vec2 px = floor(floor(gl_FragCoord.xy) * screen.xy / uSmall) + 0.5;
    vec3 way = way_through(px);
    // the piece of the way that lies in the mist: from the eye or the top of the mist to what is seen there
    outFar = seen_m(uDepth, px);
    float from_m = 0.0, to_m = min(outFar, REACH_M), at_top_m = (her.z + TOP_M - eye.z) / way.z;
    if (way.z < 0.0) from_m = max(at_top_m, 0.0);
    else if (at_top_m > 0.0) to_m = min(to_m, at_top_m);
    outColour = vec4(0.0, 0.0, 0.0, 1.0);
    if (to_m <= from_m) return;
    // each pixel of a square of 4 by 4 begins its steps elsewhere; EVEN_OUT takes their mean
    ivec2 cell = ivec2(gl_FragCoord.xy) & 3;
    const int ORDER[16] = int[](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
    float begin = (float(ORDER[cell.x + 4 * cell.y]) + 0.5) / 16.0;
    float steps = clamp(ceil((to_m - from_m) * STEPS_A_METRE), STEPS_LEAST, uSteps), step_m = (to_m - from_m) / steps;
    vec3 sun = SUN_GAIN * mix(1.0, BURST_GAIN, burns.y) * lit_rgb.rgb * to_light.w * thrown_on(dot(way, to_light.xyz)), sky_light = SKY_GAIN * ((has(SKYLIGHT) ? vec3(0.0) : shade_rgb.rgb) + sky.rgb + bounced(eye.xyz + way * outFar));
    meet_lamps(way, from_m, to_m);
    for (int i = 0; i < int(steps); i++) {
        vec3 pos = eye.xyz + way * (from_m + (float(i) + begin) * step_m);
        float lost = 1.0 - exp(-mist_at(pos) * step_m);
        if (lost < 0.0002) continue;
        outColour.rgb += outColour.a * lost * (sun * sun_at(pos) + sky_light + WARM * LAMP_GAIN_IN_MIST * lamps_at(pos));
        outColour.a *= 1.0 - lost;
    }
    outColour.rgb *= world_left();
}
#else
uniform sampler2D uGlow, uPicture; // the mist: marched for EVEN_OUT, then even; and outFar
float far_at(ivec2 texel) { return texelFetch(uPicture, clamp(texel, ivec2(0), ivec2(uSmall) - 1), 0).r; }
// little of what stands nearer or farther than the place itself, or mist would bleed over edges
float alike(float a_m, float b_m) { return 0.001 + 1.0 / (0.05 + abs(a_m / b_m - 1.0)); }

#ifdef EVEN_OUT
void main() {
    ivec2 texel = ivec2(gl_FragCoord.xy), last = ivec2(uSmall) - 1;
    float here_m = far_at(texel + 1), weights = 0.0;
    outColour = vec4(0.0);
    for (int i = 0; i < 16; i++) {
        ivec2 at = clamp(texel + ivec2(i & 3, i >> 2) - 1, ivec2(0), last);
        float weight = alike(far_at(at), here_m);
        outColour += weight * texelFetch(uGlow, at, 0);
        weights += weight;
    }
    outColour /= weights;
}
#else
uniform sampler2D uHerForm;
// Its characters lie on upright nets that stand in the land one behind the other, so far apart; they drift with the air.
const float NETS_M = 3.0, SIGN_M = 0.036, BEFORE_M = 6.0; // no net is seen that stands farther than this before what is behind it
const int NETS = 2;
const float ON_HER = 0.3; // so much of it lies over her, but all of it at her feet
vec4 mist_before(float here_m, vec2 px) { // what lies between the eye and something so far off
    vec2 at = px * uSmall / screen.xy - 1.0, part = fract(at);
    float weights = 0.0;
    vec4 mist = vec4(0.0);
    for (int i = 0; i < 4; i++) {
        vec2 corner = vec2(i & 1, i >> 1), share = mix(1.0 - part, part, corner);
        ivec2 texel = clamp(ivec2(floor(at) + corner), ivec2(0), ivec2(uSmall) - 1);
        float weight = share.x * share.y * alike(far_at(texel + 1), here_m);
        mist += weight * texelFetch(uGlow, texel, 0);
        weights += weight;
    }
    return mist / weights;
}

// How much of a glare is its core: only there signs are bold, and not all of them; round it they thin out to faint ones.
float core_of(vec3 light) { return smoothstep(0.55, 1.10, luminance(light)); }
const float BOLD_MOST = 0.35; // of the signs in the middle of a beam
// The k-th net before something that lies deep_m along the way the camera looks. size_m: how wide a sign is; share: of the
// cells that have one; bold: of these that are bold. How much ink is there
float sign_of_net(int k, vec2 px, float deep_m, float size_m, float share, float bold) {
    vec3 stands = eye.xyz + mod(origin.xyz, 8.0 * LOOK_SEED_BOX_M) - vec3(air.xy, 0.0);
    float from_m = dot(stands, fwd.xyz), net = floor((from_m + deep_m) / NETS_M) - float(k), far_m = net * NETS_M - from_m;
    if (far_m < 3.0) return 0.0; // so close to the eye they would be posters
    vec2 cell_px = vec2(size_m, 1.9 * size_m) * screen.z / far_m;
    vec2 begins = 0.5 * screen.xy - vec2(dot(stands, right.xyz), dot(stands, up.xyz)) * screen.z / far_m;
    vec2 cell = floor((px - begins) / cell_px), middle = begins + (cell + 0.5) * cell_px;
    uint own = hash_at(ivec2(cell), 77u + uint(int(net) & 1023));
    float is_there = smoothstep(0.0, 0.1, share - chance(own, 0u)); // a few alone, or they would be a wall
    if (is_there <= 0.0) return 0.0;
    vec2 in_ = (px - middle) / cell_px * vec2(1.0, -1.0) + 0.5;
    float near = smoothstep(BEFORE_M, 0.6 * BEFORE_M, deep_m - far_m) * smoothstep(3.0, 4.5, far_m);
    float faint = 0.4 + 0.6 * chance(own, 16u);
    bool is_bold = chance(own, 24u) < bold;
    return ink_at(one_of(is_bold ? FOUR(3, 32, 24, 10) : FOUR(14, 26, 94, 13), own >> 8), in_) * near * is_there * (is_bold ? 1.0 : faint); // # @ 8 * or . : ~ -
}
// Thick mist hides the signs behind it, so it is made of its own: cells on one upright net through what the picture is of. It drifts
// with the air. Each cell has the light of the mist in its middle, as paper and as one sign. size_m: how wide a cell is.
float beam = 0.0; // 0..1: lamplight out of a cut door, in however thin a mist: close signs on a dark paper; set first in main
const float BODY_PX = 7.5; // about so wide in a picture 1080 high
vec4 mist_in_cells(vec2 px, float here_m, float size_m) {
    vec3 stands = eye.xyz + mod(origin.xyz, 8.0 * LOOK_SEED_BOX_M) - vec3(air.xy, 0.0);
    float px_a_m = screen.z / eye.w;
    vec2 cell_px = letter_cell(1.0) / letter_cell(1.0).x * size_m * px_a_m;
    vec2 begins = 0.5 * screen.xy - vec2(dot(stands, right.xyz), dot(stands, up.xyz)) * px_a_m;
    vec2 at = (px - begins) / cell_px;
    float row = floor(at.y), aside = unit(hash_u(uint(int(row)))); // each row begins elsewhere, or it is a ruled page
    vec2 cell = vec2(floor(at.x + aside), row), middle = begins + (cell + vec2(0.5 - aside, 0.5)) * cell_px;
    vec4 mist = mist_before(here_m, middle);
    uint own = hash_at(ivec2(cell), 77u);
    float wisps = textureLod(uRough, cell * vec2(0.011, 0.045), 0.0).r, glare = smoothstep(0.18, 0.60, luminance(mist.rgb)); // long and low
    bool is_bold = chance(own, 16u) < BOLD_MOST * core_of(mist.rgb);
    float level = 0.9 * smoothstep(0.25, 0.75, wisps) + 0.35 * (chance(own, 0u) - 0.5); // no wall of one sign
    level = mix(level, 0.45 + 0.55 * chance(own, 0u), beam);
    float ink = is_bold ? letter_ink(0.55 + 0.45 * chance(own, 0u), LETTERS_DISC, px - middle, cell_px)
                        : letter_ink(level, LETTERS_MIST, px - middle, cell_px) * mix(0.55, 1.0, chance(own, 8u));
    return vec4(mist.rgb * mix(mix(mix(0.72, 0.40, glare), 0.28, beam), mix(1.95, 2.9, beam), ink), mist.a);
}
vec4 mist_body(vec2 px, float here_m) { // near the border of two sizes both are half there, so no sign jumps when the camera comes closer
    float size = log2(BODY_PX * screen.y / 1080.0 * eye.w / screen.z), other = smoothstep(0.35, 0.65, fract(size));
    vec4 mist = other < 1.0 ? mist_in_cells(px, here_m, exp2(floor(size))) : vec4(0.0);
    return other > 0.0 ? mix(mist, mist_in_cells(px, here_m, exp2(floor(size) + 1.0)), other) : mist;
}
// The light of the mist would lie over the ground as one colour: it lies on signs there. 1 on average, or not the ground
float ground_signs(vec2 px, float here_m) {
    vec3 at = eye.xyz + way_through(px) * here_m;
    if (here_m > REACH_M || abs(at.z - height_at(at.xy)) > 0.05) return 1.0;
    float px_m = here_m / screen.z;
    vec2 place = to_world(at.xy), sign_ = strewn(vec2(0.86 * place.x - 0.51 * place.y, 0.51 * place.x + 0.86 * place.y), px_m, 0.060 * coarse_at(px_m), 2); // % : * ;
    return mix(0.45, 1.40 + 0.80 * sign_.y, sign_.x);
}
bool is_room_open() { // of the village, by a cut in its paper door
    bool any = false;
    for (int i = 0; i < min(lamp_count.x, LAMPS_WITH_SHADOW); i++) any = any || lamp_door[i].w > 2.5;
    return any;
}
void main() {
    vec2 px = gl_FragCoord.xy;
    float here_m = seen_m(uDepth, px);
    // What stands in it keeps its own signs, and the mist lies on them as light.
    vec4 mist = mist_before(here_m, px);
    float glare = smoothstep(0.18, 0.60, luminance(mist.rgb)), thick = max(smoothstep(0.10, 0.60, 1.0 - mist.a), glare), deep_m = min(here_m, REACH_M) * dot(way_through(px), fwd.xyz);
    bool is_hers = is_somebody(uHerForm, uDepth, px);
    // so much of it is its own signs: where it is thick, and where it glares over something plain, as culms far off in a beam
    float hides = is_hers ? 0.0 : max(smoothstep(0.10, 0.35, 1.0 - mist.a), 0.8 * glare);
    if (!is_hers && is_room_open()) beam = smoothstep(0.006, 0.024, mist.r - mist.b);
    hides = max(hides, beam);
    vec4 body = hides > 0.0 ? mist_body(px, here_m) : vec4(0.0);
    if (thick > 0.0 && hides < 1.0 && !is_hers) {
        float size_m = SIGN_M * exp2(max(round(log2(eye.w / 9.0)), 0.0)); // from far off they must still be read
        // Glaring mist would be one flat colour: there its signs are close, on a paper a step darker.
        float share = 0.10 + 0.45 * thick + 0.15 * glare, ink = 0.0;
        for (int k = 0; k < NETS; k++) {
            float shown = k == 0 ? 1.0 : min(4.0 * quality[QUALITY_BLUR], 1.0); // PERF: one net alone when time is short
            if (shown > 0.0) ink = max(ink, shown * sign_of_net(k, px, deep_m, size_m, share, BOLD_MOST * core_of(mist.rgb)));
        }
        mist.rgb *= mix(1.0, mix(mix(0.90, 0.50, glare), 2.4, ink), thick) * ground_signs(px, here_m);
    }
    mist = mix(mist, body, hides);
    if (is_hers) {
        float up_m = eye.z + here_m * way_through(px).z - her.z;
        mist = mix(vec4(0.0, 0.0, 0.0, 1.0), mist, mix(1.0, ON_HER, smoothstep(0.1, 0.8, up_m)));
    }
    outColour = mist;
}
#endif
#endif
#endif
