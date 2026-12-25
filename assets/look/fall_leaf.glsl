// ferns and hanging grass on the rock of the waterfall: signs laid out once (look_fall.c), swayed here
#ifdef VERTEX
layout(location = 0) in vec3 aAt;
layout(location = 1) in vec3 aAlong;
layout(location = 2) in vec2 aSize;
layout(location = 3) in vec2 aSways;
layout(location = 4) in uint aGlyph;
uniform vec3 uLip;
uniform vec4 uFall;
out vec2 vAt;
flat out vec3 vColour;
flat out float vGlyph;
void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    uint plant = hash_u(aGlyph >> 8);
    float own = unit(plant);
    vec3 pos = aAt + uLip, foot = vec3(uFall.xy * 1.7, -uFall.z) + uLip;
    // the wind of the island, and near the water the air that the fall drags along
    vec3 from_foot = pos - foot;
    float near = exp(-0.05 * dot(from_foot, from_foot)), t = screen.w;
    vec2 blow = wind_at(pos.xy) * 0.012 + normalize(from_foot.xy + 1e-3) * near * 0.05;
    pos.xy += blow * aSways.x * aSways.x * (1.0 + 0.7 * sin(t * (2.1 + own) + 20.0 * own + 3.0 * aSways.x) + 0.35 * sin(t * (5.3 + 2.0 * own) + 40.0 * own));
    pos.z -= 0.015 * near * aSways.x * sin(t * 7.0 + 30.0 * own);
    vec3 to_eye = normalize(eye.xyz - pos), across = normalize(cross(aAlong, to_eye) + 1e-4);
    float px = length(eye.xyz - pos) / screen.z;
    vec2 size = max(aSize, vec2(3.0, 5.0) * px);
    vec3 normal = normalize(vec3(aAlong.xy * 0.4, 1.0));
    vec3 light = on_grass(less_orange(stage_of(pos + vec3(0.0, 0.0, 0.05), normal)) + 0.5 * shade_rgb.rgb, 0.5) * mix(1.9, 0.95, lit_rgb.w);
    vec3 green = mix(vec3(0.070, 0.200, 0.050), vec3(0.150, 0.250, 0.050), unit(hash_u(plant)));
    green = mix(luminance(green) * vec3(0.62, 1.05, 1.25), green, mix(0.45, 1.0, lit_rgb.w));
    vColour = green * light * aSways.y * mix(0.35, 1.15, aSways.x);
    vGlyph = float(aGlyph & 255u);
    vAt = corner * 0.5 + 0.5;
    pos += across * corner.x * size.x * 0.5 + aAlong * corner.y * size.y * 0.62;
    gl_Position = to_screen * vec4(pos, 1.0);
    gl_Position.z -= nearer_z(0.02, gl_Position.w);
}
#else
in vec2 vAt;
flat in vec3 vColour;
flat in float vGlyph;
out vec4 outColour;
void main() {
    float ink = ink_at(vGlyph, vAt), dark = smoothstep(0.02, 0.20, texture(uGlyphs, vec3(vAt, vGlyph), 1.5).r) * 0.75;
    float cover = max(ink, dark); // a dark edge parts it from the rock
    if (cover < 0.05) discard;
    outColour = vec4(vColour * ink / cover, cover);
    outColour.rgb *= world_left();
}
#endif
