// The snow that lies, for every program of the 3D picture; after common.glsl. How much there is where is worked out
// as in src/snow.c, so that her feet, her prints and the picture agree.
uniform sampler2D uShelter; // near houses: r how open the ground is to the sky, g to the winter's sun, b what has moved there, a what is left on the roof over it
const vec3 SNOW_SUN = vec3(0.0, -0.8, 0.6);
bool has_snow() { return snow_lies.x > 0.0; }

// xy as above, z: -1 melted .. 0 as it fell; above 0 metres that were heaped on top; w 0..1
vec4 sheltered(vec2 xy) {
    vec2 at = (xy - shelter.xy) * shelter.z;
    if (shelter.z <= 0.0 || any(lessThan(at, vec2(0.0))) || any(greaterThan(at, vec2(1.0)))) return vec4(1.0, 1.0, 0.0, 1.0);
    vec4 there = textureLod(uShelter, at, 0.0);
    return vec4(there.rg, there.b * 255.0 / 127.0 - 128.0 / 127.0, there.a);
}
vec2 shelter_at(vec2 xy) { return sheltered(xy).xy; }
// under an open sky, metres; sun: against that of level ground
float snow_open_depth(float sun) {
    float at = clamp(sun * 2.0, 0.0, 3.0);
    return at < 1.0 ? mix(snow_lies.x, snow_lies.y, at) : at < 2.0 ? mix(snow_lies.y, snow_lies.z, at - 1.0) : mix(snow_lies.z, snow_lies.w, at - 2.0);
}
float snow_sun(vec3 normal) { return max(dot(normal, SNOW_SUN), 0.0) / SNOW_SUN.z; }
float snow_holds(vec3 normal) { return 1.0 - clamp((length(normal.xy) / max(normal.z, 1e-3) - 0.9) / 0.6, 0.0, 1.0); }
// 0..1: long low drifts
float snow_drifts(vec2 at) {
    return 0.5 + 0.32 * sin(at.x * 0.47 + 1.7 * sin(at.y * 0.19 + 0.8)) + 0.18 * sin(at.x * 1.21 + at.y * 0.35 + 1.4 * sin(at.y * 0.53));
}
// on the ground there, which faces so
float snow_depth(vec2 xy, vec3 normal) {
    vec4 open = sheltered(xy);
    float washed = step(origin.w + 0.35, height_at(xy));
    return snow_open_depth(snow_sun(normal) * open.y) * open.x * snow_holds(normal) * washed * (1.0 + 1.5 * snow.z * (snow_drifts(xy + origin.xy) - 0.5)) * (1.0 + min(open.z, 0.0)) + max(open.z, 0.0);
}
// on a thing; is_roof: nothing is over it. Off a steep one it slides later than off the ground: straw and moss hold it
float snow_on_thing(vec3 pos, vec3 normal, bool is_roof) {
    if (!has_snow() || normal.z < 0.30) return 0.0;
    vec2 open = is_roof ? vec2(1.0) : shelter_at(pos.xy);
    return snow_open_depth(snow_sun(normal) * open.y) * open.x * smoothstep(0.30, 0.62, normal.z);
}

// White is light: by day it takes what sun and sky give and stays under the brightest of her; its shadows are the
// blue of the sky, by night all of it is that blue but where a lamp shines. stage: the light there, lamps too;
// open: how much of the sky is over it.
vec3 snow_light(vec3 stage, float open, vec3 normal) {
    vec3 of_sky = mix(vec3(0.026, 0.044, 0.088), vec3(0.095, 0.170, 0.340), lit_rgb.w);
    // without a sun the sky alone tells its form: brighter overhead and on the side of the last light
    float form = clamp(0.42 + 0.62 * dot(normal, vec3(-0.41, 0.24, 0.88)), 0.3, 1.1);
    vec3 white = mix(vec3(luminance(stage)), stage, mix(0.75, 0.30, lit_rgb.w)) * vec3(0.93, 0.97, 1.02); // a low sun would make it sand
    float lamps = max(stage.r - stage.b, 0.0) * (1.0 - lit_rgb.w), hour = mix(1.0, mix(0.50, 1.0, smoothstep(0.0, 0.30, to_sun.z)), lit_rgb.w); // dusk
    lamps = max(lamps, max(stage.r - stage.b, 0.0) * shade_rgb.w * (1.0 - to_light.w));
    return hour * white * mix(0.115, 0.50, lit_rgb.w) * mix(form, 1.0, to_light.w * lit_rgb.w) + vec3(0.30, 0.13, 0.035) * lamps + hour * of_sky * open * form;
}
// one closed white with small signs on it. mark: ink and a number of the sign
vec3 snow_seen(vec3 light, vec2 mark) { return light * (0.50 + (0.60 + 0.55 * mark.y) * mark.x); }
// how much of a surface is white, by how deep it lies there: it thins out in tongues and islands. at: metres
float snow_white(float deep, vec2 at) { return smoothstep(0.004, 0.012, deep - 0.026 * (0.6 * rough_at(at, 4.3) + 0.4 * rough_at(at, 0.9))); }
// one sign of it, for what is written letter by letter; own: a number of the cell
float snow_sign(uint own) { return one_of((own & 28u) == 0u ? FOUR(10, 11, 88, 10) : FOUR(94, 11, 26, 7), own); } // * + x and ~ + : '
