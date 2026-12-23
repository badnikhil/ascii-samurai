// what the wind carries: seeds and bits of straw, so that it can be seen
#ifdef VERTEX
out vec2 vAt;
flat out vec4 vColour;
flat out float vGlyph;
void main() {
    int id = gl_VertexID / 6;
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    uint seed = hash_u(uint(id) + 991u), more = hash_u(seed), most = hash_u(more);
    const float BOX = LOOK_SEED_BOX_M;
    float speed = length(wind.zw);
    vec2 start = vec2(unit(seed), unit(more)) * BOX;
    float own = float(5u + most % 3u) / 8.0; // eighths: nothing jumps where air.xy starts again
    vec2 drift = air.xy * own;
    vec2 abs_xy = start + drift - mod(origin.xy, BOX);
    vec2 middle = her.xy;
    vec2 xy = middle + mod(abs_xy - middle + BOX * 0.5, BOX) - BOX * 0.5;
    float t = screen.w * (0.6 + unit(seed ^ 7u)) + 6.0 * unit(more);
    xy += vec2(sin(t * 1.3), cos(t * 1.1)) * 0.3;
    float up_ = 0.25 + 2.1 * pow(unit(hash_u(most)), 1.6) + 0.22 * sin(t * 1.7);
    vec3 pos = vec3(xy, height_at(xy) + up_);
    float far = length(pos - eye.xyz);
    float show_ = smoothstep(2.0, 7.0, speed) * step(unit(most ^ 3u), smoothstep(1.0, 10.0, speed));
    // small, not close to the eye, and never between the eye and her
    vec3 to_her = her.xyz + vec3(0.0, 0.0, 0.9) - eye.xyz;
    float along_her = dot(pos - eye.xyz, normalize(to_her));
    float beside = length(pos - eye.xyz - normalize(to_her) * along_her);
    bool is_over_her = along_her < length(to_her) + 0.5 && beside < 1.1 * along_her / length(to_her) + 0.1;
    float size = max(0.010, 3.0 * far / screen.z) * (show_ > 0.0 && far > 3.0 && !is_over_her ? 1.0 : 0.0);
    bool is_straw = (more & 3u) == 0u;
    vec3 along = right.xyz, over = up.xyz;
    pos += (along * corner.x * 0.62 + over * corner.y) * size;
    vGlyph = is_straw ? 13.0 : (more & 4u) == 0u ? 10.0 : 7.0;
    vColour = vec4((is_straw ? vec3(0.75, 0.62, 0.25) : vec3(0.85, 0.88, 0.8)) * (direct.rgb * 0.75 + sky.rgb), show_);
    vAt = vec2(corner.x, -corner.y) * 0.5 + 0.5;
    gl_Position = to_screen * vec4(pos, 1.0);
}
#else
in vec2 vAt;
flat in vec4 vColour;
flat in float vGlyph;
out vec4 outColour;
void main() {
    float ink = ink_at(vGlyph, vAt);
    if (ink < 0.1) discard;
    outColour = vec4(vColour.rgb, ink);
}
#endif
