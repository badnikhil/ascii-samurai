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
    if (height_at(vPos.xy) + max(water_at(vPos.xy).x, 0.0) > origin.w + 0.02) discard;
    float far = length(vPos - eye.xyz);
    vec3 way = (vPos - eye.xyz) / far;
    float size = exp2(ceil(log2(18.0 * far / screen.z / 0.06))) * 0.06;
    vec2 cell_m = vec2(0.6, 1.0) * size * vec2(1.0, 1.6);
    vec2 grid = (vPos.xy + mod(origin.xy, 1024.0)) / cell_m, cell = floor(grid), at = grid - cell;
    vec2 centre = vPos.xy + (0.5 - at) * cell_m;
    uint seed = hash_at(ivec2(cell), 77u);
    vec2 place = centre + origin.xy; // in the world: the origin goes with her
    vec3 wave = waves(place, screen.w);
    float calm = clamp(12.0 / far, 0.12, 1.0);
    vec3 normal = normalize(vec3(-wave.xy * calm * 2.0, 1.0));
    float fresnel = 0.03 + 0.97 * pow(1.0 - clamp(dot(-way, normal), 0.0, 1.0), 5.0);
    vec3 mirrored = reflect(way, normal);
    mirrored.z = abs(mirrored.z);
    vec3 glint = direct.rgb * pow(max(dot(mirrored, to_light.xyz), 0.0), 160.0) * 9.0;
    float depth = origin.w - height_at(centre);
    float shallow = exp(-max(depth, 0.0) / 1.3);
    vec3 deep = mix(vec3(0.006, 0.035, 0.050), vec3(0.03, 0.17, 0.155), shallow);
    float up = clamp(to_light.z, 0.0, 1.0);
    vec3 seen = deep * (direct.rgb * up * 0.9 + sky.rgb) + fresnel * sky_colour(mirrored) * 2.0 + glint;
    float crest = smoothstep(0.02, 0.10, wave.z);
    float run = sin(depth * 7.0 + screen.w * 1.3 + 0.5 * sin(place.x * 0.7) + 0.6 * sin(place.y * 0.45));
    float torn = unit(hash_u(seed)) + 0.25 * sin(place.x * 1.9 + place.y * 1.3 + screen.w * 0.8);
    float foam = smoothstep(0.75, 0.05, depth) * smoothstep(0.0, 0.9, run) + smoothstep(0.10, 0.02, depth) * 0.7;
    foam *= smoothstep(0.15, 0.55, torn);
    foam = clamp(foam, 0.0, 1.0);
    seen = mix(seen, vec3(0.85, 0.9, 0.95) * (direct.rgb * up + sky.rgb), foam);
    float level = clamp(crest * 0.45 + unit(seed) * 0.25 + foam + luminance(glint) * 1.2, 0.0, 1.0);
    //                     ' '  .   -   ~   ~   =   ~   =   o   O
    int glyph = int[](14, 13, 13, 94, 94, 29, 94, 29, 79, 47)[int(level * 9.0)];
    float ink = ink_at(float(glyph), vec2(at.x, 1.0 - at.y)) * smoothstep(0.02, 0.10, level);
    float flat_ = smoothstep(0.30, 0.05, -way.z) * 0.6;
    outColour = vec4(mix(seen * (0.34 - 0.22 * foam), seen * (0.9 + level), mix(ink, 0.4, flat_)), 1.0);
}
#endif
