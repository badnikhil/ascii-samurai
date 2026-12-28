#ifdef VERTEX
out vec3 vPos;
void main() {
    vec2 at = vec2(gl_VertexID % 3 == 1 ? 1.0 : 0.0, gl_VertexID % 3 == 2 ? 1.0 : 0.0);
    if (gl_VertexID >= 3) at = 1.0 - at;
    vPos = vec3(eye.xy + (at * 2.0 - 1.0) * 2800.0, origin.w);
    gl_Position = to_screen * vec4(vPos, 1.0);
}
#else
in vec3 vPos;
out vec4 outColour;
vec3 waves(vec2 xy, float t) {
    vec2 slope = vec2(0.0);
    float height = 0.0;
    for (int i = 0; i < 5; i++) {
        float turn = float(i) * 1.7 + 0.4, long_m = 9.0 / (1.0 + 0.9 * float(i));
        vec2 dir = vec2(cos(turn * 0.35 - 1.6), sin(turn * 0.35 - 1.6));
        float k = 6.2831853 / long_m, w = sqrt(9.81 * k);
        float phase = dot(dir, xy) * k - w * t + float(i) * 2.1;
        float tall = 0.012 * long_m;
        slope += dir * k * tall * cos(phase);
        height += tall * sin(phase);
    }
    return vec3(slope, height);
}
void main() {
    // no sea where the ground or fresh water is higher: it showed through rivers and the sunk hems of land.glsl
    float bed = height_at(vPos.xy), river = max(water_at(vPos.xy).x, 0.0), over_sea = bed + river - sea_ends(vPos.xy, river, bed + river);
    if (over_sea > 0.0) discard;
    float far = length(vPos - eye.xyz), px_m = far / screen.z;
    vec3 way = (vPos - eye.xyz) / far;
    vec2 place = vPos.xy + mod(origin.xy, 1024.0);
    float depth = max(origin.w - bed, 0.0);
    vec2 out_ = vec2(height_at(vPos.xy - vec2(3.0, 0.0)) - height_at(vPos.xy + vec2(3.0, 0.0)), height_at(vPos.xy - vec2(0.0, 3.0)) - height_at(vPos.xy + vec2(0.0, 3.0)));
    out_ = length(out_) > 0.05 ? normalize(out_) : vec2(0.91, -0.42); // away from the land
    out_ = normalize(mix(out_, vec2(0.35, -0.94), smoothstep(0.25, 0.9, depth)) + 1e-4); // farther out along the swell, or it would turn in circles over every hollow
    vec2 along = vec2(-out_.y, out_.x);
    // the swell comes in, stands up where it feels the ground, breaks and runs out in foam
    float bent = rough_at(place, 47.0) - 0.5, torn = rough_at(place + along * 0.1 * screen.w, 12.0);
    float at = 6.6 * sqrt(depth + 0.02) + 3.2 * bent + 0.75 * screen.w, part = fract(at / 6.2831853); // 0: the crest, then its back
    float near = smoothstep(2.6, 0.7, depth) * smoothstep(0.30, 0.50, torn + 0.15);
    float crest = exp(-pow((part - 0.5) / 0.055, 2.0)) * near, face = smoothstep(0.30, 0.47, part) * step(part, 0.5) * near;
    float back = smoothstep(1.0, 0.52, part) * step(0.5, part) * near;
    float broken = smoothstep(1.1, 0.45, depth);
    // farther out it comes in long low rows
    float row = fract(dot(place, normalize(vec2(-0.35, 0.94))) * -0.27 + 1.0 * bent + 0.11 * screen.w), swell = smoothstep(0.40, 0.49, row) * smoothstep(0.56, 0.49, row);
    swell *= smoothstep(0.7, 1.8, depth) * smoothstep(0.30, 0.55, torn);
    float trough = smoothstep(0.05, 0.40, row) * smoothstep(0.48, 0.40, row) * smoothstep(0.7, 1.8, depth);
    vec2 drift = place + out_ * 0.12 * sin(screen.w * 0.75) + vec2(0.05, 0.03) * screen.w;
    // its foam tears into flakes, and there are fewer the farther the crest has left them behind
    float flakes = 0.55 * grain(drift + along * 2.0 * bent, 9.0).g + 0.45 * rough_at(drift + 3.0, 3.6);
    float lace = back * smoothstep(0.62 - 0.17 * back, 0.72 - 0.15 * back, flakes);
    // on the sand: a thin bright hem, behind it a few flakes
    float run = depth + 0.04 * sin(screen.w * 0.75 + 5.0 * bent) + 0.05 * (rough_at(drift, 5.0) - 0.5);
    float hem = smoothstep(0.045, 0.015, run), film = smoothstep(0.16, 0.05, run) * smoothstep(0.52, 0.64, flakes);
    float foam = max(crest * broken, max(broken * lace, max(max(0.75 * hem, 0.6 * film), swell * smoothstep(0.62, 0.85, torn + 0.3 * (rough_at(place, 5.0) - 0.5)) * 0.55)));
    foam = max(foam, river > 0.0 ? foam_at_mouth(place, over_sea) : 0.0);
    swell = max(swell, wave_front(vPos.xy));
    // small waves of the wind on it all
    vec3 wave = waves(place, screen.w);
    float ruffle = rough_at(place + vec2(0.35, -0.22) * screen.w, 19.0) + 0.5 * (rough_at(place - vec2(0.2, 0.3) * screen.w, 7.0) - 0.5);
    vec3 normal = normalize(vec3(-wave.xy * 1.6 + out_ * (0.5 * face - 0.3 * back), 1.0)), sent = reflect(way, normal);
    sent.z = abs(sent.z);
    Heaven sky_ = sky_shown(vec3(way.xy, -way.z), 0.12 * wave.xy);
    vec3 sky_in = sky_.light * (1.25 + 0.6 * sky_.low) * mix(1.0, 1.0 - 0.75 * sky_.near, sky_.low), light = stage_of(vec3(vPos.xy, origin.w), normal) * mix(2.6, 1.0, lit_rgb.w);
    vec3 body = mix(vec3(0.004, 0.045, 0.090), vec3(0.015, 0.160, 0.160), exp(-depth / 0.9));
    body = mix(body, vec3(0.160, 0.140, 0.095), 0.75 * exp(-depth / 0.16)); // sand under it
    float coarse = coarse_at(px_m);
    vec2 over = signs_on(place + 0.5, px_m, vec2(0.170, 0.080) * coarse, along, 0.22, 0.80, 42u, FOUR(94, 29, 13, 94));
    vec3 seen = body * light * (0.55 + 0.8 * ruffle) * (1.0 - 0.55 * max(face, 0.8 * trough)) + (vec3(0.05, 0.13, 0.14) * light + 0.25 * sky_in) * swell * (0.25 + 1.5 * over.x) + sky_in * (0.10 + 0.22 * smoothstep(0.52, 0.80, ruffle + 0.8 * wave.z));
    if (lit_rgb.w < 0.5) seen += direct.rgb * pow(max(dot(sent, to_light.xyz), 0.0), 60.0) * 1.2 * smoothstep(0.55, 0.85, ruffle); // the moon
    vec2 froth = signs_on(drift, px_m, vec2(0.050, 0.060) * coarse, along, 6.28, 1.0, 43u, FOUR(79, 10, 67, 6));
    vec2 bubble = signs_on(drift + 0.6, px_m, vec2(0.062, 0.074) * coarse, along, 6.28, 0.35, 44u, FOUR(79, 16, 8, 14));
    vec3 colour = seen * mix(0.16, max(0.35 + 1.5 * smoothstep(0.35, 0.80, ruffle) * (0.5 + 0.8 * over.y), 0.75 + 0.30 * exp(-depth / 0.9)), over.x);
    float share = max(sun_share(way, 0.045), 0.6 * sky_.road);
    colour += sun_on_water() * share * (0.03 + 0.08 * over.x + 1.3 * over.x * sun_spark(share, over.y, smoothstep(0.25, 0.75, ruffle + 0.8 * wave.z)));
    // the pale water behind the surf is the brightest: there the signs stand out most (max above)
    // where there is less foam there are fewer signs of it, none paler
    float shown = froth.x * smoothstep(froth.y - 0.12, froth.y + 0.12, foam * 1.15 - 0.10), ring = bubble.x * step(bubble.y, foam);
    float white = max(max(shown * (0.42 + 0.35 * froth.y), 0.95 * ring), 0.05 * smoothstep(0.3, 0.9, foam));
    outColour = vec4((vec3(0.0009, 0.0010, 0.0018) + mix(colour * mix(2.2, 1.0, lit_rgb.w), vec3(0.60, 0.68, 0.70) * less_orange(light) * mix(1.7, 1.0, lit_rgb.w), white)) * world_left(), 1.0);
}
#endif
