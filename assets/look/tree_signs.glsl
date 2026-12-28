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
flat out vec3 vUnder;
flat out float vSeam; // from this much ink on there is dark round a sign: flowers lie closer than leaves
flat out float vOver; // 1 over the dark body, 0 where it stands out over its rim
const float LETTER = 0.055; // from column to column of the bark, metres
// Needles are stiff and tremble a little; leaves turn on their stalks and are carried to and fro.
const float TURNS[7] = float[](0.10, 0.16, 0.42, 0.36, 0.36, 0.30, 0.30), CARRIED_M[7] = float[](0.006, 0.012, 0.022, 0.020, 0.030, 0.014, 0.030);
const vec3 NIGHT_RIM = vec3(0.045, 0.070, 0.100); // by eye
const int BLOSSOM = 5; // FOLIAGE_BLOSSOM: from here on flowers
const float MOST_BLOSSOM = 0.80, MOST_NIGHT = 0.70, MOST_DAY = 0.42; // the luminance that no needle passes, or it outshines her

void main() {
    const vec2 CORNER[4] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 4];
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vAt = vec2(0.0); vColour = vec3(0.0); vUnder = vec3(0.0); vGlyph = 0.0; vOver = 1.0; vSeam = 0.04;
    float any = unit(aSeed), turn = aSign.x, tall = aSign.y, glyph = aSign.w;
    float size = smoothstep(0.0, 0.25, aOwn.x * 1.25 - unit(hash_u(aSeed ^ 11u)));
    if (size <= 0.0) return;
    vec3 pos, normal, colour;
    bool is_blossom = uWood < 0.5 && int(aOwn.z) >= BLOSSOM;
    if (is_blossom) vSeam = 0.07;
    float shade = 1.0; // after the limit, or the limit takes the roundness out of a cloud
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
        // the sunny side of the crown, its shaded one, and the hollows under and between the limbs
        shade = sky_on(ball.z) * crown_light(aTo.w, aColour.w);
        if (is_blossom) { // white and pink petals, here and there the deep pink of a bud or a heart
            vec3 petal = mix(aColour.rgb * vec3(1.0, 0.72, 0.84), vec3(1.0, 0.83, 0.89), any);
            if (unit(hash_u(aSeed ^ 91u)) > 0.90) petal = vec3(0.92, 0.26, 0.44);
            colour = petal * aSign.z * mix(0.85, 1.35, aColour.w) * mix(0.45, 1.15, unit(hash_u(aSeed ^ 47u))); // one flower before another of the same light is a pale patch
            shade = max(mix(0.62, 1.0, shade), 1.5 * sun_behind(pos)); // thin petals: the sun behind them comes through
        } else if (int(aOwn.z) >= 2 && aTo.w > 0.45 && unit(hash_u(aSeed ^ 77u)) > 0.91) { colour *= vec3(1.5, 1.25, 0.5); shade *= 1.6; } // single leaves with the light in them
        tall *= mix(0.66, 1.0, unit(hash_u(aSeed ^ 31u)));
        vOver = 1.0 - smoothstep(0.58, 0.76, length(aOn.xy) + length(aOn.zw) / aAt.w);
        if (is_blossom) vOver = 1.0; // flower before flower, many deep: each brings the dark round it along
        int kind = int(aOwn.z);
        float beat = screen.w * mix(8.0, 14.0, any) + 60.0 * unit(hash_u(aSeed ^ 23u)), blows = sqrt(aOwn.w);
        blows *= 0.65 + 0.35 * sin(0.9 * screen.w + 3.0 * aOn.x + 40.0 * aOwn.y); // eddies go through the crown
        turn += TURNS[kind] * blows * (sin(beat) + 0.5 * sin(1.7 * beat));
        pos += (right.xyz * sin(0.8 * beat) + up.xyz * 0.6 * sin(beat + 1.0)) * CARRIED_M[kind] * blows;
    }
    bool gives = gl_VertexID % 4 > 1; // PERF: only the last corner of each of the two triangles gives its colour
    vec3 stage = !gives ? vec3(0.0) : is_blossom ? bloom_there(pos, normal, aColour.w) : stage_there(pos, normal, aColour.w);
    vec3 seen = colour * stage * 2.6 * mix(1.0, 0.62, lit_rgb.w);
    vColour = seen * min(1.0, mix(MOST_NIGHT, is_blossom ? MOST_BLOSSOM : MOST_DAY, lit_rgb.w) / max(luminance(seen), 1e-4)) * shade;
    if (gives && uWood < 0.5 && !is_blossom) vColour += through_leaf(aColour.rgb, pos, shade * (int(aOwn.z) >= 2 ? 0.30 : 0.20) * aColour.w * mix(0.15, 1.0, smoothstep(0.3, 0.95, length(aOn.xy))) * (0.5 + any), lamp_light(pos, normalize(pos - eye.xyz)));
    if (is_blossom && gives) vColour += colour * glows_through(pos, smoothstep(0.4, 1.0, length(aOn.xy)));
    if (has_snow() && uWood < 0.5 && unit(hash_u(aSeed ^ 57u)) < smoothstep(0.15, 0.65, normal.z) * smoothstep(0.0, 0.03, snow_lies.y)) // it lies on the crowns
        vColour = snow_light(stage_there(pos, normal, aColour.w), 1.0, normal) * mix(0.55, 1.05, any) * mix(0.6, 1.0, shade);
    // By night the rim of a crown that looks up or to the left has the light of the sky, or it is lost before it
    if (gives && uWood < 0.5 && !is_blossom) vColour += (0.5 + any) * NIGHT_RIM * (1.0 - lit_rgb.w) * smoothstep(0.45, 0.85, length(aOn.xy)) * smoothstep(-0.2, 0.6, dot(aOn.xy, vec2(-0.5, 0.85)));
    // What stands far on this side of her is dark: it frames the picture and does not cover it.
    float from_eye = length(eye.xyz - aAt.xyz) / eye.w;
    vColour *= mix(is_blossom ? 0.75 : 0.16, 1.0, smoothstep(0.50, 0.85, from_eye));
    vUnder = is_blossom ? vColour * 0.04 : aColour.rgb * 0.012 + vec3(0.0009, 0.0010, 0.0018);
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
flat in vec3 vUnder;
flat in float vSeam;
flat in float vOver;
out vec4 outColour;
void main() {
    float ink = ink_at(vGlyph, vAt);
    float dark = smoothstep(vSeam, vSeam + 0.20, texture(uGlyphs, vec3(vAt, vGlyph), 2.0).r); // the dark keeps each one apart
    float cover = max(ink, dark * vOver);
    if (cover < 0.1) discard;
    outColour = vec4(mix(vUnder, vColour, ink / cover) * world_left(), cover);
}
#endif
