// The spray that hangs in the air: haze, no signs. A few sheets of it stand one behind the other before the fall, so that
// each thing is behind those it is behind. In it the sun draws its bow.
#ifdef VERTEX
uniform vec3 uLip;
uniform vec4 uFall;
out vec3 vPos;
flat out float vSheet;
void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, 0), vec2(1, 0), vec2(1, 1), vec2(-1, 0), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    vSheet = float(gl_VertexID / 6);
    vec3 foot = uLip + vec3(uFall.xy * (0.9 + 1.5 * vSheet), -uFall.z);
    vPos = foot + right.xyz * corner.x * 8.5 + vec3(0.0, 0.0, 1.0) * corner.y * (uFall.z + 1.5);
    gl_Position = to_screen * vec4(vPos, 1.0);
}
#else
in vec3 vPos;
flat in float vSheet;
uniform vec3 uLip;
uniform vec4 uFall;
uniform vec2 uStream;
out vec4 outColour;
// the colours of the bow by the angle from the point opposite the sun, degrees: red at 42.4, violet at 40.6; the second
// one, the other way round, from 50.4 to 53.6 and much paler; between them it is a little darker
vec3 bow(float angle) {
    vec3 first = exp(-pow((vec3(42.1, 41.4, 40.7) - angle) / vec3(0.62, 0.58, 0.55), vec3(2.0)));
    vec3 second = exp(-pow((vec3(50.9, 51.8, 53.0) - angle) / vec3(0.9), vec3(2.0)));
    return first + 0.22 * second + 0.10 * smoothstep(41.5, 38.0, angle);
}
void main() {
    vec2 off = vPos.xy - uLip.xy;
    float z = vPos.z - uLip.z + uFall.z;
    vec2 wind_ = vec2(dot(wind.zw, uFall.xy), dot(wind.zw, vec2(-uFall.y, uFall.x)));
    vec2 at = vec2(dot(off, uFall.xy), dot(off, vec2(-uFall.y, uFall.x))) - wind_ * 0.16 * z; // it drifts as it rises
    float round_ = exp(-at.y * at.y / 7.5 - (at.x - 2.0) * (at.x - 2.0) / 9.0);
    float high = exp(-z / 1.5) + 0.32 * exp(-(z - 2.0) * (z - 2.0) / 9.0);
    if (round_ * high < 0.012) discard; // nothing to see there
    // it wells up in puffs and tears
    float across = dot(vPos.xy + mod(origin.xy, 1024.0), right.xy) - dot(wind.zw, right.xy) * 0.55 * screen.w, t = screen.w;
    float broad = textureLod(uRough, vec2(across / 9.0 + 0.37 * vSheet, (z - 0.75 * t) / 7.0 + 0.61 * vSheet), 0.0).r;
    float fine = textureLod(uRough, vec2((across + 0.9 * broad) / 3.7 - 0.021 * t, (z - 1.15 * t) / 3.1 + 0.23 * vSheet), 0.0).r;
    float puffs = smoothstep(0.30, 0.72, 0.62 * broad + 0.38 * fine);
    float much = round_ * high * puffs * smoothstep(0.0, 0.7, z) * mix(0.55, 0.85, clamp(uStream.y - 0.6, 0.0, 1.0));
    float haze = 1.0 - exp(-0.75 * much);
    vec3 way = normalize(vPos - eye.xyz);
    vec3 in_map = (to_shadow[1] * vec4(vPos, 1.0)).xyz * 0.5 + 0.5; // haze has no sharp shadows: four looks a metre apart
    float lit = 0.0;
    for (int i = 0; i < 4; i++) lit += 0.25 * textureLod(uShadowFar, vec3(in_map.xy + (vec2(i & 1, i >> 1) - 0.5) * (0.006 + 0.004 * fine), in_map.z - 0.0016), 0.0);
    float against = pow(max(dot(way, to_light.xyz), 0.0), 3.0);
    vec3 light = on_foam(lit * to_light.w * 0.9 + 0.1) * mix(0.55, 0.85 + 0.6 * against, lit * to_light.w) * mix(0.80, 0.70, lit_rgb.w);
    vec3 seen = light * haze;
    float angle = degrees(acos(clamp(dot(way, -to_light.xyz), -1.0, 1.0)));
    float in_mist = 0.25 + 0.75 * puffs;
    float sprayed = exp(-at.y * at.y / 26.0 - (at.x - 2.5) * (at.x - 2.5) / 18.0) * (exp(-z / 3.2)) * smoothstep(0.0, 0.5, z) * in_mist;
    vec3 colours = bow(angle);
    colours = mix(vec3(luminance(colours)) * vec3(0.8, 0.95, 1.1), colours, lit_rgb.w); // by the moon it is white
    seen += colours * sprayed * lit * to_light.w * luminance(lit_rgb.rgb) * mix(0.055, 0.19, lit_rgb.w);
    outColour = vec4(seen, haze);
}
#endif
