// What is over the horizon, for a camera that looks up from below; the same sky that lies on the water.
#ifdef VERTEX
out vec3 vWay;
void main() {
    vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
    vec2 off = p * 0.5 * screen.xy / screen.z;
    vWay = fwd.xyz + right.xyz * off.x + up.xyz * off.y;
    gl_Position = vec4(p, 0.9999999, 1.0); // behind everything
}
#else
in vec3 vWay;
out vec4 outColour;
void main() {
    vec3 way = normalize(vWay);
    if (way.z < -0.01) discard; // beside the land it stays dark
    outColour = vec4((sky_colour(way) + BLACK) * world_left(), 1.0);
}
#endif
