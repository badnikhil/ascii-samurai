// How much of her is hidden: a net of points over her, one pixel each, of which only those are drawn that lie on her
// (uWhole 1) or on what is hidden of her (0). The card counts them (glr_through.c); nothing is seen of it.
#ifdef VERTEX
uniform sampler2D uHerForm;
uniform sampler2DMS uDepth;
uniform float uWhole;
const int NET = 40;
bool is_drawn(vec2 px) {
    vec4 form = texelFetch(uHerForm, ivec2(px), 0);
    if (form.w <= 0.5) return false;
    if (uWhole > 0.5) return true;
    vec2 at = (px / screen.xy * 2.0 - 1.0) * vec2(screen.x / screen.y, 1.0) * screen.y / (2.0 * screen.z);
    float slant = length(vec3(at, 1.0)); // metres along the line of sight for one ahead
    float deep_m = slant * 2.0 * ORBIT_NEAR_M / max(1.0 - (texelFetch(uDepth, ivec2(px), 0).r * 2.0 - 1.0), 1e-5);
    vec3 way = (fwd.xyz + right.xyz * at.x + up.xyz * at.y) / slant;
    return form.z - deep_m > 0.21 && eye.z + way.z * deep_m > her.z + 0.70; // as hides() in her.glsl
}
void main() {
    vec4 middle = to_screen * vec4(her.xyz + vec3(0.0, 0.0, 0.85), 1.0);
    vec2 cell = vec2(gl_VertexID % NET, gl_VertexID / NET) / float(NET - 1) * 2.0 - 1.0;
    vec2 px = floor((middle.xy / middle.w * 0.5 + 0.5) * screen.xy + cell * screen.z / middle.w) + 0.5;
    bool is_in = middle.w > 0.0 && all(greaterThan(px, vec2(0.0))) && all(lessThan(px, screen.xy));
    gl_Position = is_in && is_drawn(px) ? vec4(px / screen.xy * 2.0 - 1.0, 0.0, 1.0) : vec4(2.0, 2.0, 2.0, 1.0);
}
#else
out vec4 outColour;
void main() { outColour = vec4(0.0); }
#endif
