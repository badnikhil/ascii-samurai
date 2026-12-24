// the dark inside of the trees: a flat ball for a cloud of needles or leaves, a tapered post for a piece
// of wood. It hides what is behind it and throws the shadows; the signs on it are tree_signs.glsl
#ifdef VERTEX
layout(location = 0) in vec4 aAt;
layout(location = 1) in vec4 aTo;
layout(location = 2) in vec4 aColour;
layout(location = 3) in vec4 aOwn;
uniform int uPass;    // 0 the picture, 1 + n shadow map n
uniform float uWood;
out vec3 vOn;         // on a cloud: the place on its unit ball
flat out float vOwn;
const int COLS = 14, ROWS = 8, SIDES = 8;
const float INSIDE = 0.84; // of the cloud: the signs stand out over its edge

void main() {
    const vec2 CORNER[6] = vec2[](vec2(0, 0), vec2(1, 0), vec2(1, 1), vec2(0, 0), vec2(1, 1), vec2(0, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    int nth = gl_VertexID / 6;
    vec3 pos;
    vOwn = aOwn.y;
    if (uWood > 0.5) {
        vec3 way = aTo.xyz - aAt.xyz;
        vec3 x = normalize(cross(way, vec3(0.31, 0.95, 0.02))), y = normalize(cross(way, x));
        float turn = 6.2831853 * (float(nth) + corner.x) / float(SIDES);
        vOn = vec3(0.0);
        pos = mix(aAt.xyz, aTo.xyz, corner.y) + (x * cos(turn) + y * sin(turn)) * mix(aAt.w, aTo.w, corner.y);
    } else {
        float turn = 6.2831853 * (float(nth % COLS) + corner.x) / float(COLS);
        float down = 3.1415927 * (float(nth / COLS) + corner.y) / float(ROWS);
        vOn = vec3(vec2(cos(turn), sin(turn)) * sin(down), cos(down));
        vec3 ahead = normalize(vec3(fwd.xy, 0.0));
        pos = aAt.xyz + (right.xyz * vOn.x + ahead * vOn.y * aTo.x + vec3(0.0, 0.0, vOn.z * aTo.y)) * aAt.w * INSIDE;
    }
    gl_Position = (uPass == 0 ? to_screen : to_shadow[max(uPass, 1) - 1]) * vec4(pos, 1.0);
}
#else
in vec3 vOn;
flat in float vOwn;
uniform int uPass;
uniform float uWood;
out vec4 outColour;
void main() {
    if (uPass != 0 && uWood < 0.5) { // light falls through: holes, more of them towards the edge
        ivec3 cell = ivec3(floor(vOn * 6.5 + vOwn * 40.0));
        if (unit(hash_at(cell.xy, uint(cell.z + 64))) < 0.36) discard;
    }
    outColour = vec4(0.0009, 0.0010, 0.0018, 1.0); // as deep water: nothing is blacker
}
#endif
