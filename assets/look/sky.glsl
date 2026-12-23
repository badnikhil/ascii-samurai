#ifdef VERTEX
out vec3 vWay;
void main() {
    vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
    float half_view = 0.5 * screen.y / screen.z;
    vWay = fwd.xyz + right.xyz * p.x * half_view * screen.x / screen.y + up.xyz * p.y * half_view;
    gl_Position = vec4(p, 0.99999, 1.0);
}
#else
in vec3 vWay;
out vec4 outColour;
// the part of the moon that the sun shines on
float moon_lit(vec3 way, float wide) {
    vec3 across = normalize(cross(to_moon.xyz, vec3(0.0, 0.0, 1.0))), over = cross(across, to_moon.xyz);
    vec2 at = vec2(dot(way, across), dot(way, over)) / wide;
    vec3 ball = across * at.x + over * at.y - to_moon.xyz * sqrt(max(1.0 - dot(at, at), 0.0));
    return 0.03 + 0.97 * smoothstep(-0.05, 0.12, dot(ball, to_sun.xyz));
}
vec3 disc(vec3 way, vec3 to, float wide, vec3 colour) {
    float off = acos(clamp(dot(way, to), -1.0, 1.0)) / wide;
    return colour * (smoothstep(1.02, 0.96, off) + 0.035 * exp(-off * 0.42) + 0.012 * exp(-off * 0.12));
}
void main() {
    vec3 way = normalize(vWay);
    // letters on the dome: they turn with it, not with the screen
    float up_ = asin(clamp(way.z, -1.0, 1.0)), turn = atan(way.y, way.x);
    float tall = 0.0135, row = floor(up_ / tall);
    float round_ = floor(6.2831853 * cos(row * tall) / (tall * 0.55)) + 1.0;
    float col = -turn / 6.2831853 * round_;
    vec2 at = vec2(fract(col), 1.0 - fract(up_ / tall));
    uint seed = hash_at(ivec2(floor(col), row), 3u);
    vec3 base = sky_colour(way);
    vec3 seen = base;
    float pick = unit(seed);
    float mark = ink_at(float(int[](14, 13, 94, 7, 12)[int(min(pick, 0.30) * 16.0)]), at);
    if (pick < 0.30) seen += base * mark * 1.1;
    float night = (1.0 - direct.w) * horizon.w;
    float star = unit(hash_u(seed));
    float spark = ink_at(star > 0.996 ? 10.0 : star > 0.985 ? 11.0 : 14.0, at);
    if (night > 0.02 && star > 0.965 && way.z > 0.0) {
        float glitter = 0.75 + 0.25 * sin(screen.w * (2.0 + 5.0 * pick) + star * 900.0);
        seen += spark * glitter * night * mix(vec3(0.7, 0.8, 1.0), vec3(1.0, 0.85, 0.7), pick) * (star > 0.985 ? 0.55 : 0.22);
    }
    float ink = ink_at(float(int[](3, 32, 48, 35)[int(unit(hash_u(seed + 9u)) * 4.0)]), at);
    float body = 0.30 + 0.75 * ink;
    if (to_sun.z > -0.05) seen += horizon.w * disc(way, to_sun.xyz, 0.028, mix(vec3(4.2, 1.7, 0.55), vec3(5.0, 4.4, 3.2), smoothstep(0.05, 0.45, to_sun.z)) * direct.w) * body;
    if (to_moon.z > -0.05) seen += horizon.w * disc(way, to_moon.xyz, 0.032, vec3(1.5, 1.6, 1.75) * to_moon.w * moon_lit(way, 0.032)) * body;
    outColour = vec4(way.z < 0.0 ? sky_colour(vec3(way.xy, 0.0)) : seen, 1.0);
}
#endif
