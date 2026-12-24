// The cut tops of the grass: each a few characters in a row along it, / \ | - as it turns, ' when it
// points to the eye, ~ once it has curled up dry. Its cut end is pale.
#ifdef VERTEX
layout(location = 0) in vec3 aAt;
layout(location = 1) in vec3 aWay;   // from the cut end to the tip
layout(location = 2) in vec4 aState; // length, metres; how dry; 0 in the air .. 1 at rest; how much of it is shown
out vec2 vAt;
flat out vec3 vColour;
flat out float vGlyph;
flat out float vShown;
const int MOST = 8; // of one piece at most; VERTICES_PER_PIECE in glr_clippings.c
const float SLANT_RAD = 0.43; // of a / in the font
const float TURN_RAD = 0.21;  // no letter is turned further, or it is none

void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    int nth = gl_VertexID / 6;
    uint seed = hash_u(floatBitsToUint(aState.x));
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vAt = vec2(0.0); vColour = vec3(0.0); vGlyph = 13.0; vShown = aState.w;

    // larger than what stands, or a row of them in the air is a line and no letters; they grow more slowly than the picture does
    float per_m = screen.z / max(dot(aAt - eye.xyz, fwd.xyz), 0.1);
    float letter_px = clamp(13.0 * pow(per_m / 140.0, 0.67), 9.0, 34.0) * 1.9;
    vec2 line = vec2(dot(aWay, right.xyz), dot(aWay, up.xyz)) * aState.x * per_m;
    float px = length(line);
    vec2 along = px > 1e-3 ? line / px : vec2(0.0, 1.0);
    float turn = atan(along.x, along.y); // from upright, to the right
    float side = abs(turn) > 1.5708 ? -sign(turn) : sign(turn);
    float lean = abs(turn) > 1.5708 ? 3.14159265 - abs(turn) : abs(turn); // 0 upright .. pi/2 level
    int kind = px < 0.55 * letter_px ? 3 : lean < 0.21 ? 0 : lean < 1.10 ? 1 : 2;
    float pitch_px = letter_px * (kind == 2 ? 0.55 : kind == 1 ? mix(0.95, 0.70, smoothstep(0.6, 1.1, lean)) : 0.95);
    int count = clamp(int(px / pitch_px + 0.5), 1, MOST);
    if (nth >= count) return;

    bool is_curled = aState.y > 0.3 + 0.5 * unit(seed);
    bool is_wavy = is_curled || (seed >> uint(nth) & 1u) == 0u;
    vGlyph = kind == 0 ? 92.0 : kind == 1 ? (side > 0.0 ? 15.0 : 60.0) : kind == 2 ? (is_wavy ? 94.0 : 13.0) : 7.0;
    // the letters stand in a row along it, but each turns no further than it may and still be one
    float by = kind == 3 ? 0.0 : (lean - (kind == 0 ? 0.0 : kind == 1 ? SLANT_RAD : 1.5708)) * side;
    by = clamp(by, -TURN_RAD, TURN_RAD);
    vec2 off = corner * vec2(0.25, 0.5) * letter_px;
    off = vec2(cos(by) * off.x + sin(by) * off.y, cos(by) * off.y - sin(by) * off.x);
    float place = (float(nth) + 0.5) / float(count) - 0.5; // -0.5 the cut end .. 0.5 the tip
    off += along * place * float(count) * pitch_px;
    vAt = vec2(corner.x, -corner.y) * 0.5 + 0.5;
    gl_Position = to_screen * vec4(aAt, 1.0);
    gl_Position.xy += off * 2.0 / screen.xy * gl_Position.w;
    // half of a letter that lies would be in the ground
    gl_Position.z -= nearer_z(0.04 * aState.z, gl_Position.w);

    bool is_cut_end = nth == 0 && kind != 3;
    vec3 green = mix(vec3(0.10, 0.30, 0.13), vec3(0.19, 0.36, 0.07), lit_rgb.w);
    vec3 fresh = green * (0.8 + 0.5 * unit(hash_u(seed)));
    if (is_cut_end) fresh = mix(vec3(0.42, 0.52, 0.30), fresh, aState.z); // on the ground the stubble has the light ends
    vec3 colour = mix(fresh, vec3(0.34, 0.27, 0.11), aState.y);
    colour *= 3.0 * pow(0.1, aState.z); // in the air nothing stands before it; on the ground it is in the shade of what stands
    vColour = colour * (stage_of(aAt, vec3(0.0, 0.0, 1.0)) * 1.2 + 0.13);
    vColour *= min(1.0, 0.95 / max(luminance(vColour), 1e-3));
}
#else
in vec2 vAt;
flat in vec3 vColour;
flat in float vGlyph;
flat in float vShown;
out vec4 outColour;
void main() {
    float ink = ink_at(vGlyph, vAt);
    if (ink < 0.1) discard;
    outColour = vec4(vColour, ink * vShown);
}
#endif
