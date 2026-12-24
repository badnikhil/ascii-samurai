// needles, leaves and bark: whole characters on the dark bodies of tree_body.glsl, always upright or
// nearly. Which sign stands where is in the patterns of tree_signs.c.
#ifdef VERTEX
layout(location = 0) in vec4 aAt;
layout(location = 1) in vec4 aTo;
layout(location = 2) in vec4 aColour;
layout(location = 3) in vec4 aOwn;
layout(location = 4) in vec4 aOn;   // xy: where on the part, zw: metres aside in the picture
layout(location = 5) in vec4 aSign; // turn, height, light, glyph
layout(location = 6) in uint aSeed;
uniform float uWood;
out vec2 vAt;
flat out vec3 vColour;
flat out float vGlyph;
const float LETTER = 0.055; // from column to column of the bark, metres
const float MOST = 0.70;    // the luminance that no needle passes, or it outshines her

float lit_there(vec3 pos) { // one tap: there are a hundred thousand signs
    vec3 at = (to_shadow[1] * vec4(pos, 1.0)).xyz * 0.5 + 0.5;
    if (any(lessThan(at, vec3(0.01))) || any(greaterThan(at, vec3(0.99)))) return 1.0;
    return mix(1.0, textureLod(uShadowFar, vec3(at.xy, at.z - 0.0012), 0.0), to_light.w);
}
vec3 stage_there(vec3 pos, vec3 normal, float open) {
    float faces = clamp(0.45 + 0.75 * dot(normal, to_light.xyz), 0.0, 1.0);
    float lit = lit_there(pos + normal * 0.30) * mix(lit_rgb.w, faces, to_light.w);
    return mix(shade_rgb.rgb * mix(0.6, 1.0, open), lit_rgb.rgb, max(lit, 0.6 * sky.w)) + lamp_light(pos, normal);
}

void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vAt = vec2(0.0); vColour = vec3(0.0); vGlyph = 0.0;
    float any = unit(aSeed), turn = aSign.x, tall = aSign.y, glyph = aSign.w;
    float size = smoothstep(0.0, 0.25, aOwn.x * 1.25 - unit(hash_u(aSeed ^ 11u)));
    if (size <= 0.0) return;
    vec3 pos, normal, colour;
    if (uWood > 0.5) {
        vec3 way = aTo.xyz - aAt.xyz;
        float len = length(way), along = (aOn.y + 0.5) * tall * 0.92, share = along / len;
        float radius = mix(aAt.w, aTo.w, share), cols = max(floor(2.0 * radius / (LETTER * tall / 0.105) + 0.35), 1.0);
        if (share > 1.0 || aOn.x >= cols) return;
        vec3 to_eye = normalize(eye.xyz - aAt.xyz), aside = normalize(cross(to_eye, way));
        if (dot(aside, right.xyz) < 0.0) aside = -aside;
        float across = ((aOn.x + 0.5) / cols * 2.0 - 1.0) * 0.86;
        vec3 front = normalize(cross(aside, way));
        if (dot(front, to_eye) < 0.0) front = -front;
        normal = aside * across + front * sqrt(1.0 - across * across);
        pos = aAt.xyz + way * share + normal * radius;
        int grain = int(aOwn.z), pick = int(aSeed >> 12 & 3u);
        turn = aOwn.w + 0.5 * turn;
        if (grain == 0) glyph = across < -0.5 ? float(int[](8, 91, 8, 7)[pick])   // ( { ( '
                              : across > 0.5 ? float(int[](9, 93, 9, 7)[pick])    // ) } ) '
                              : float(int[](92, 15, 92, 1)[pick]);                // | / | !
        else glyph = grain == 1 ? 15.0 : grain == 2 ? 60.0 : float(int[](13, 29, 94, 13)[pick]); // / \ - = ~
        colour = aColour.rgb * mix(0.35, 1.25, any) * (0.55 + 0.45 * front.z + 0.35 * across * across) * aColour.w;
        tall *= min(1.0, max(radius * 2.0 / 0.045, 0.45));
    } else {
        // the ball that the cloud is, as the eye sees it: a disc, and how far each place bulges out of it
        vec3 ahead = normalize(vec3(fwd.xy, 0.0)), axes = vec3(1.0, aTo.x, aTo.y);
        vec3 look = -fwd.xyz;
        vec3 out_ = normalize(vec3(0.0, dot(look, ahead), look.z) * axes); // along what the picture is flat
        vec3 to = normalize(vec3(0.0, dot(look, ahead), look.z) / axes);
        vec3 over = cross(to, vec3(1.0, 0.0, 0.0));
        if (over.z < 0.0) over = -over;
        vec3 ball = vec3(aOn.x, 0.0, 0.0) + over * aOn.y + to * sqrt(max(1.0 - dot(aOn.xy, aOn.xy), 0.0));
        vec3 bulge = ball * axes * aAt.w, n = normalize(ball / axes);
        pos = aAt.xyz + right.xyz * bulge.x + ahead * bulge.y + vec3(0.0, 0.0, bulge.z);
        normal = normalize(right.xyz * n.x + ahead * n.y + vec3(0.0, 0.0, n.z));
        pos += right.xyz * aOn.z + up.xyz * aOn.w;
        colour = mix(aColour.rgb * vec3(0.18, 0.38, 0.40), aColour.rgb, any * any) * aSign.z * mix(0.45, 1.25, aColour.w);
    }
    vec3 seen = colour * stage_there(pos, normal, aColour.w) * 2.6 * mix(1.0, 0.62, lit_rgb.w);
    vColour = seen * min(1.0, MOST / max(luminance(seen), 1e-4));
    vGlyph = glyph;
    vAt = corner * vec2(0.5, -0.5) + 0.5;
    vec2 flat_ = corner * vec2(0.25, 0.5) * tall * size;
    float c = cos(turn), s = sin(turn);
    pos += right.xyz * (flat_.x * c + flat_.y * s) + up.xyz * (flat_.y * c - flat_.x * s);
    gl_Position = to_screen * vec4(pos, 1.0);
    gl_Position.z -= nearer_z(uWood > 0.5 ? 0.04 : 0.14, gl_Position.w);
}
#else
in vec2 vAt;
flat in vec3 vColour;
flat in float vGlyph;
out vec4 outColour;
void main() {
    float ink = ink_at(vGlyph, vAt);
    float dark = smoothstep(0.04, 0.22, texture(uGlyphs, vec3(vAt, vGlyph), 1.5).r); // black keeps each one apart
    float cover = max(ink, dark);
    if (cover < 0.1) discard;
    outColour = vec4(vColour * ink / cover, cover);
}
#endif
