// The cut tops of the grass: each a few signs in a row along its bend, / \ | - ~ as it turns there, ' when it
// points to the eye. It has the colour of the blades it came from, dries to straw, and once it lies it goes
// down among the signs of the low layer: smaller, darker, the ones under a heap not at all.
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
const float TURN_RAD = 0.24;  // no letter is turned further, or it is none

void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    int nth = gl_VertexID / 6;
    uint seed = hash_u(floatBitsToUint(aState.x)), own = hash_u(seed + uint(nth));
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vAt = vec2(0.0); vColour = vec3(0.0); vGlyph = 13.0; vShown = aState.w;

    // in the air larger than what stands, or nobody sees them against it; on the ground as fine as the grass.
    // How many there are is the same in both, so that none jumps as it lands
    float per_m = screen.z / max(dot(aAt - eye.xyz, fwd.xyz), 0.1);
    float grass_px = clamp(12.0 * pow(per_m / 140.0, 0.67), 8.0, 30.0), air_px = grass_px * 1.7;
    float letter_px = mix(air_px, grass_px * mix(0.75, 1.0, unit(seed ^ 0x51u)), aState.z);
    vec2 line = vec2(dot(aWay, right.xyz), dot(aWay, up.xyz)) * aState.x * per_m;
    float px = length(line);
    vec2 along = px > 1e-3 ? line / px : vec2(0.0, 1.0);
    bool is_point = px < 0.55 * air_px;
    float pitch = mix(0.92, 0.60, smoothstep(0.45, 0.95, abs(along.x))); // from sign to sign, in their height
    int count = clamp(int(px / (pitch * air_px) + 0.5), 1, MOST);
    if (nth >= count) return;

    // a blade is no stick: each has its bend, and every sign goes the way it has there
    float place = (float(nth) + 0.5) / float(count) - 0.5; // -0.5 the cut end .. 0.5 the tip
    float bow = is_point || count < 2 ? 0.0 : 0.44 * (unit(hash_u(seed ^ 0x52u)) - 0.5);
    vec2 side = vec2(-along.y, along.x), way = normalize(along - side * 8.0 * bow * place);
    float turn = atan(way.x, way.y); // from upright, to the right
    float to_side = abs(turn) > 1.5708 ? -sign(turn) : sign(turn);
    float lean = abs(turn) > 1.5708 ? 3.14159265 - abs(turn) : abs(turn); // 0 upright .. pi/2 level
    float stands = is_point ? lean : lean < 0.21 ? 0.0 : lean < 1.10 ? SLANT_RAD : 1.5708; // how the glyph does
    vGlyph = is_point ? 7.0 : stands == 0.0 ? 92.0 : stands < 1.0 ? (to_side > 0.0 ? 15.0 : 60.0)
           : (own & 1u) == 0u || aState.y > 0.5 ? 94.0 : 13.0;
    float by = clamp((lean - stands) * to_side, -TURN_RAD, TURN_RAD);
    vec2 off = corner * vec2(0.25, 0.5) * letter_px;
    off = vec2(cos(by) * off.x + sin(by) * off.y, cos(by) * off.y - sin(by) * off.x);
    off += (along * place + side * bow * (1.0 - 4.0 * place * place)) * float(count) * pitch * letter_px;
    vAt = vec2(corner.x, -corner.y) * 0.5 + 0.5;
    gl_Position = to_screen * vec4(aAt, 1.0);
    gl_Position.xy += off * 2.0 / screen.xy * gl_Position.w;
    // half of a letter that lies would be in the ground
    gl_Position.z -= nearer_z(0.04 * aState.z, gl_Position.w);

    vec4 ground = meadow_at(aAt.xy + origin.xy);
    vec3 light = stage_of(aAt, vec3(0.0, 0.0, 1.0));
    vec3 colour = mix(ground.rgb, luminance(ground.rgb) * GOLDEN * 1.3, aState.y) * mix(0.7, 1.3, unit(hash_u(seed)));
    // the pale inside of the stem at the cut; on the ground the stubble has the light ends
    if (nth == 0 && !is_point) colour = mix(vec3(0.28, 0.32, 0.15), colour, aState.z);
    colour *= 3.2 * mix(1.0, 0.35 + 0.65 * unit(own), aState.z);
    vColour = colour * (on_grass(light, 0.80) * 1.25 + 0.12 * horizon.w);
    vColour *= min(1.0, 0.80 / max(luminance(vColour), 1e-3));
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
    outColour = vec4(vColour * world_left(), ink * vShown);
}
#endif
