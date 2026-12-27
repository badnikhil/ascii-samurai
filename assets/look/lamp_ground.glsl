// The light of the lamps on the ground, once for soil, water and grass, seen from above: every pixel of the
// land and every corner of a blade would ask all lamps else. r: on the soil, g: on what stands there.
// not dimmed: it works out a map of light, no picture
#ifdef VERTEX
out vec2 vXy;
void main() {
    vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
    vXy = lamp_ground.xy + (p * 0.5 + 0.5) * lamp_ground.z;
    gl_Position = vec4(p, 0.0, 1.0);
}
#else
in vec2 vXy;
out vec4 outLight;
void main() {
    vec3 pos = vec3(vXy, height_at(vXy)), upright = vec3(0.0, 0.0, 1.0);
    if (has_snow()) pos.z += snow_depth(vXy, upright); // what is buried in it throws no shadow on it
    outLight = vec4(lamp_sums(pos, upright, vec2(ON_SOIL, ON_BLADES)), 0.0, 1.0);
}
#endif
