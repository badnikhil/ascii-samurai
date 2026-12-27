// Light that comes through thin things: leaves, blades of grass, straw, silk. Seen against the sun or a lamp they
// shine in their own colour, deeper and warmer than from the lit side, for the light has gone all through them.
const int BACKLIT = 30; // as in look_tricks.h

vec3 gone_through(vec3 colour) {
    float most = max(max(colour.r, max(colour.g, colour.b)), 1e-4);
    return colour * mix(vec3(1.0), colour / most, 0.55);
}
// A leaf hangs any way round. The wider the angle between the eye and the light, the more of them have the light behind
// them: 0 with the sun at one's back .. 1 against it.
float against(vec3 to_eye, vec3 way) { return smoothstep(0.30, 0.80, acos(clamp(dot(to_eye, way), -1.0, 1.0)) / 3.1415927); }
// open: how much of the light of sun or moon comes to the leaf; lamps: their light there
vec3 through_leaf(vec3 colour, vec3 pos, float open, vec3 lamps) {
    if (!has(BACKLIT) || to_light.w * open + lamps.r < 0.01) return vec3(0.0); // PERF: a meadow on a dull day
    vec3 to_eye = normalize(eye.xyz - pos);
    vec3 from_sky = lit_rgb.rgb * against(to_eye, to_light.xyz) * min(2.2 * to_light.w, 1.0) * open * cloud_light(pos.xy);
    vec3 shines = gone_through(colour) * vec3(1.25, 1.1, 0.7) * (6.0 * from_sky + 3.0 * lamps);
    return shines / (1.0 + 2.2 * luminance(shines)); // never so bright that a crown burns like a lamp
}
// her hat, sleeves, scarf and robe have a side: the light must come from the other one. Under the crown of the hat
// is her head
vec3 through_cloth(int stuff, vec3 colour, vec3 pos, vec3 normal, vec2 place, bool inside, float open) {
    float thin = stuff == HAT ? 5.0 * smoothstep(0.15, 0.70, place.y) : stuff == SLEEVE ? 0.45 : stuff == SCARF ? 0.5 : stuff == SHIRT || stuff == FOLK_STRAW ? 0.4 : 0.0;
    if (!has(BACKLIT) || thin == 0.0) return vec3(0.0);
    if (stuff == HAT && inside) colour *= 9.0; // armour_paint gives its inside a tenth
    vec3 from_sky = lit_rgb.rgb * smoothstep(0.0, 0.6, -dot(normal, to_light.xyz)) * min(2.2 * to_light.w, 1.0) * open;
    return thin * gone_through(colour) * (from_sky + 0.6 * min(lamp_light_still(pos, -normal), vec3(2.0))); // PERF: without what stands in its way
}
