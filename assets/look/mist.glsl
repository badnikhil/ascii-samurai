// Mist: air that scatters the light of the sun, the moon and the lamps to the eye. glr_mist.c draws it in three programs:
// MARCH, small: along each line of sight, how much light the mist adds (rgb) and how much it leaves of what is behind (a);
// EVEN_OUT, as small: each texel the mean of 4 by 4 of the first, so it lies on the corner in their middle; then over the picture, in letters where the mist is thick.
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

#ifdef MARCH
layout(location = 1) out float outFar; // how far off is what is seen there
uniform float uSteps; // at most
const float STEPS_A_METRE = 1.0, STEPS_LEAST = 8.0;
const float TOP_M = 7.0, REACH_M = 45.0; // no mist higher over her feet, or farther from the eye
// all by eye
const float THIN = 0.030, THIN_TALL_M = 2.6;    // of the light lost in a metre near the ground; it thins with height
const float DENSE = 0.45, DENSE_TALL_M = 0.60;  // the same in hollows and over water
const float HOLLOW_M = 1.2;                     // so far under the land around it a place is all hollow
const float SUN_GAIN = 0.26, LAMP_GAIN_IN_MIST = 5.0, SKY_GAIN = 0.22;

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
        else if (i < LAMPS_WITH_SHADOW && lamp_inside[i].w > 0.0) light *= lamp_free(i, pos, lamp_now[i].xyz);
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
    vec3 sun = SUN_GAIN * lit_rgb.rgb * to_light.w * thrown_on(dot(way, to_light.xyz)), sky_light = SKY_GAIN * ((has(SKYLIGHT) ? vec3(0.0) : shade_rgb.rgb) + sky.rgb + bounced(eye.xyz + way * outFar));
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
const vec2 MIST_LETTER_M = vec2(0.036, 0.068);
const float ON_HER = 0.3; // so much of it lies over her, but all of it at her feet

void main() {
    vec2 px = gl_FragCoord.xy, at = px * uSmall / screen.xy - 1.0, part = fract(at);
    float here_m = seen_m(uDepth, px), weights = 0.0;
    vec4 mist = vec4(0.0);
    for (int i = 0; i < 4; i++) {
        vec2 corner = vec2(i & 1, i >> 1), share = mix(1.0 - part, part, corner);
        ivec2 texel = clamp(ivec2(floor(at) + corner), ivec2(0), ivec2(uSmall) - 1);
        float weight = share.x * share.y * alike(far_at(texel + 1), here_m);
        mist += weight * texelFetch(uGlow, texel, 0);
        weights += weight;
    }
    mist /= weights;
    // Letters on an upright net through the middle of the picture. They stay where they are and the mist goes through them.
    vec2 per_px = eye.w / screen.z / MIST_LETTER_M, middle = vec2(dot(eye.xyz + origin.xyz, right.xyz), dot(eye.xyz + origin.xyz, up.xyz)) / MIST_LETTER_M;
    vec2 net = middle + (px - 0.5 * screen.xy) * per_px, cell = floor(net), in_ = vec2(fract(net.x), 1.0 - fract(net.y));
    vec2 cell_uv = ((cell + 0.5 - middle) / per_px + 0.5 * screen.xy) / screen.xy;
    float thick = 1.0 - textureLod(uGlow, (cell_uv * uSmall - 0.5) / vec2(textureSize(uGlow, 0)), 0.0).a;
    uint own = hash_at(ivec2(cell), 77u);
    float ink = ink_of(ramp_pick(0, thick, unit(own)), in_) * chance(own, 0u); // some letters faint, or they would be a net
    mist.rgb *= mix(1.0, 0.85 + 0.75 * ink, smoothstep(0.12, 0.40, thick));

    if (is_somebody(uHerForm, uDepth, px)) {
        float up_m = eye.z + here_m * way_through(px).z - her.z;
        mist = mix(vec4(0.0, 0.0, 0.0, 1.0), mist, mix(1.0, ON_HER, smoothstep(0.1, 0.8, up_m)));
    }
    outColour = mist;
}
#endif
#endif
#endif
