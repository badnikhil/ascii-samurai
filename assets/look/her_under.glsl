// her light and her forms, a pixel each: what her.glsl chooses her letters by
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aPlace;
layout(location = 3) in uint aStuff;
layout(location = 4) in vec3 aWeave;
layout(location = 5) in uint aPart;
layout(location = 6) in float aShare;
out vec3 vPos, vNormal, vWeave;
out vec2 vPlace;
flat out int vStuff, vPart;
void main() {
    vPos = carried(aPos, aPart, aShare); vNormal = turned(aNormal, aPart, aShare); vPlace = aPlace; vWeave = aWeave; vStuff = int(aStuff); vPart = int(aPart);
    gl_Position = to_screen * vec4(eye_grown(vStuff, vPos), 1.0);
    gl_Position.z -= nearer_z(nearer_m(vStuff), gl_Position.w);
#ifdef WHOLE
    if (vStuff == EYE) gl_Position = vec4(2.0, 2.0, 2.0, 1.0); // it has holes (glr_people.c)
#endif
}
#else
in vec3 vPos, vNormal, vWeave;
in vec2 vPlace;
flat in int vStuff, vPart;
layout(location = 0) out vec4 outLight; // her colour in her light; a: how much light there is
layout(location = 1) out vec4 outForm;  // which way she faces: right, up; how far away, metres; which form
const float TURN = 6.2831853;

// Folds, metres high: sharp along their backs, as pressed or pulled cloth is.
float ridge(float at) { return pow(0.5 + 0.5 * sin(at), 3.0); }
float fold_m() {
    float round_ = vPlace.x * TURN, down = vPlace.y;
    if (vStuff == SASH) return 0.0030 * ridge(down * TURN * 3.0 + 0.5 * sin(round_));
    if (vStuff == BANDIT && vPlace.y >= 6.0 && vPlace.y < 8.0) { // BANDIT_MARK_NECK: a sinew from behind each ear to the pit of the throat, the gullet between
        float t = vPlace.y - 6.0, turn_ = abs(fract(vPlace.x + 0.25) - 0.5) * TURN, left_m = 0.07 * sin(min(turn_, 1.57));
        float sinews = 0.0032 * exp(-pow((turn_ - mix(1.35, 0.30, smoothstep(0.03, 0.42, t))) / 0.17, 2.0)) * smoothstep(0.52, 0.40, t);
        float bones = 0.0026 * exp(-pow((t - 0.545 + 1.1 * left_m) / 0.034, 2.0)) * smoothstep(0.006, 0.018, left_m);
        return sinews + bones + 0.003 * exp(-pow(turn_ / 0.20, 2.0)) * exp(-pow((t - 0.22) / 0.06, 2.0)) - 0.0012 * exp(-pow(left_m / 0.008, 2.0)) * smoothstep(0.62, 0.72, t);
    }
    if (is_bandit_cloth(vStuff) && vWeave.z > 0.40) { // pulled from the shoulder and round the elbow, gathered at the belt
        return 0.0085 * ridge(round_ * 3.0 + 9.0 * vWeave.y + 1.4 * sin(7.0 * vWeave.y + float(vPart))) + 0.0040 * ridge(round_ * 7.0 - 5.0 * vWeave.y + 2.0 * sin(round_ + 11.0 * vWeave.y));
    }
    return 0.0;
}
// the way the surface faces with something so high upon it (Mikkelsen, Bump mapping unparametrized surfaces)
vec3 raised(vec3 normal, float high_m) {
    vec3 right_ = dFdx(vPos), up_ = dFdy(vPos);
    vec3 a = cross(up_, normal), b = cross(normal, right_);
    float area = dot(right_, a);
    vec3 slope = sign(area) * (dFdx(high_m) * a + dFdy(high_m) * b);
    return normalize(abs(area) * normal - slope);
}
// Three tones, as a painter would do it, not a slope of grey: deep shade, middle, light.
float tone_of(float facing) {
    return 0.09 + 0.36 * smoothstep(-0.25, 0.10, facing) + 0.55 * smoothstep(0.18, 0.52, facing);
}
// Heavy silk: deep shade in a fold, a long slope into the light.
float silk_tone(float facing) { return mix(0.10, 0.20, lit_rgb.w) + 0.32 * smoothstep(-0.40, 0.30, facing) + mix(0.58, 0.46, lit_rgb.w) * smoothstep(0.05, 0.85, facing); }
// Her blade goes by one number, fresh.w. Blunt it is grey and scratched all over, and takes a lamp as a stone does; ground,
// it is dark and shows the lamp itself, drawn out along the steel, where that throws it to the eye. Returns that.
vec3 steel(vec3 normal, vec3 to_eye, inout vec3 colour, inout float tone, inout float shine) {
    float keen = fresh.w, scratch = unit(hash_u(uint(abs(vWeave.y * 420.0 + vPlace.x * 31.0)))), rust = 0.5 + 0.5 * sin(vWeave.y * 41.0 + 3.0 * sin(vWeave.y * 17.0));
    vec3 grey = linear(vec3(112, 114, 120)) * mix(0.18, 1.3, scratch * scratch) * mix(vec3(1.0), vec3(0.90, 0.66, 0.52), 0.5 * rust);
    colour = mix(grey, bandit_paint(BANDIT_STEEL, vPlace, vWeave).rgb * mix(0.08, 1.0, lit_rgb.w), smoothstep(0.0, 0.9, keen)); // a mirror has little light of its own by night
    tone *= mix(0.60, mix(0.50, 1.0, lit_rgb.w), keen);
    shine *= mix(0.03, 0.30, keen);
    vec3 along = normalize(dFdx(vPos) * dFdx(vPlace.y) + dFdy(vPos) * dFdy(vPlace.y) + 1e-7), thrown = reflect(-to_eye, normal);
    vec2 wide = mix(vec2(0.80), vec2(0.13, 0.30), keen); // across, along
    float sum = 0.0;
    for (int i = 0; i < lamp_count.x; i++) {
        vec3 to = lamp_now[i].xyz - vPos;
        float far = length(to);
        vec3 off = thrown - to / far;
        float by = dot(off, along);
        sum += lamp_now[i].w * exp(-(dot(off, off) - by * by) / (wide.x * wide.x) - by * by / (wide.y * wide.y)) / (0.6 + 0.35 * far);
    }
    return WARM * sum * mix(0.06, 3.0, keen * keen);
}
void main() {
#ifndef WHOLE
    if (is_under_water(vPos)) discard;
    if (is_off_eye(vStuff, vPlace)) discard;
#endif
    float high_m = fold_m();
    vec3 to_eye = normalize(eye.xyz - vPos), geometry = normalize(vNormal);
    bool inside = dot(geometry, to_eye) < 0.0;
    if (inside) geometry = -geometry;
    vec3 normal = raised(geometry, high_m);
    vec3 up_ = cross(right.xyz, fwd.xyz);
    // a lamp of her own over the left shoulder of whoever looks: the camera never turns, nor does it
    vec3 key = normalize(up_ * 0.62 - right.xyz * 0.78 - fwd.xyz * 0.42);
    float sun = max(dot(normal, to_light.xyz), 0.0) * lit_at(vPos, geometry);
    float tone = tone_of(dot(normal, key)) * mix(1.0, 0.80 + 0.35 * sun, to_light.w) * fold_open(vStuff, vPlace);
    if (is_robe(vStuff)) tone *= silk_tone(dot(normal, key)) / tone_of(dot(normal, key));
    // the arm and the leg on the far side stand back
    float behind_m = dot(vPos.xy - her.xy, normalize(fwd.xy));
    tone *= mix(1.0, 0.74, smoothstep(0.04, 0.30, behind_m));
    vec3 tint = mix(vec3(1.10, 1.18, 1.32), mix(vec3(1.0), lit_rgb.rgb / luminance(lit_rgb.rgb), 0.30) * 1.55, lit_rgb.w);

    float gleam = 0.0;
    vec3 colour = vec3(0.0);
    if (vStuff < SCARF) {
        colour = stuff_colour(vStuff, vPlace); // washed in the shade, its full colour in the light
        colour = mix(quiet(vStuff, colour), colour * (vStuff == HAKAMA ? 1.35 : 1.0), smoothstep(0.4, 0.9, tone));
    }
    float shine = pow(max(dot(normal, normalize(key + to_eye)), 0.0), 24.0);
    vec3 lamps_in_it = vStuff == BLADE ? steel(normal, to_eye, colour, tone, shine) : vec3(0.0);
    if (vStuff >= SCARF) {
        vec4 paint = armour_paint(vStuff, vPlace, vWeave, inside);
        colour = paint.rgb;
        if (vStuff == SCARF) { tone = mix(tone, 0.13 + 0.87 * smoothstep(-0.30, 0.65, dot(normal, key)), 0.6); tone = max(tone, 0.13); colour *= mix(0.62, 1.22, smoothstep(0.25, 0.95, tone)); } // paler along its folds
        gleam = paint.a * (0.75 * shine + 0.25 * pow(max(dot(normal, normalize(key + to_eye)), 0.0), 5.0));
    } else if (vStuff == HAIR || vStuff == TAIL) {
        // Near black, each hair a little lighter or darker than the next, and across them all one soft band of light:
        // along a hair the light slides (Kajiya and Kay), so the band follows the flow, not the form.
        float hair = vWeave.x * floor(max(vWeave.z, 0.004) / 0.0022), one = unit(hash_u(uint(max(hair, 0.0)) + uint(vPart) * 131u));
        float lock_ = 0.5 + 0.5 * sin(vWeave.x * 150.0 + 1.6 * sin(vWeave.x * 47.0) + 0.9 * sin(vWeave.y * 19.0) + float(vPart));
        vec2 wx = vec2(dFdx(vWeave.x), dFdy(vWeave.x)), wy = vec2(dFdx(vWeave.y), dFdy(vWeave.y));
        vec3 way = dFdx(vPos) * wx.y - dFdy(vPos) * wx.x; // where weave.x stays the same
        way = normalize(way + 1e-7);
        colour = linear(vec3(30, 30, 44)) * (0.22 + 0.45 * one + 1.15 * lock_ * lock_) * mix(0.55, 1.0, smoothstep(0.0, 0.18, abs(fract(hair) - 0.5)));
        float slide = dot(way, normalize(key + to_eye * 0.8)) + 0.10 * (one - 0.5) + 0.07 * (lock_ - 0.5);
        gleam = (0.17 * pow(max(1.0 - slide * slide, 0.0), 60.0) + 0.010 * pow(max(1.0 - slide * slide, 0.0), 8.0)) * (0.35 + 0.9 * one) * smoothstep(-0.1, 0.5, dot(normal, key));
        if (vStuff == TAIL) gleam *= 0.10 + 0.75 * exp(-pow((vPlace.y - 0.24 - 0.07 * lock_) / 0.09, 2.0)); // it hangs straight: one band, not all of it
        else if (vWeave.z > 0.10) gleam *= smoothstep(0.02, 0.16, vPlace.y) * mix(0.25, 1.0, lock_) * mix(1.0, 0.12, smoothstep(0.30, 0.55, vPlace.y)); // over her brow, not a ring round the crown
        else gleam *= mix(0.22, 1.0, smoothstep(0.03, 0.10, vWeave.z)); // thin locks
    } else if (is_robe(vStuff)) { // and a soft shine along the backs of its folds
        gleam = mix(0.34, 0.14, lit_rgb.w) * pow(max(dot(normal, normalize(key + to_eye)), 0.0), 14.0) * smoothstep(0.15, 0.7, tone);
    } else if (vStuff == BLADE || vStuff == GUARD || vStuff == SHEATH) {
        gleam = shine;
    }
    if (is_skin(vStuff)) { // soft, and warm where the light leaves it
        colour = vStuff == SKIN ? linear(STUFF[SKIN]) : colour;
        tone = 0.34 + 0.66 * smoothstep(-0.35, 0.62, dot(normal, key)) * mix(1.0, 0.85 + 0.25 * sun, to_light.w);
        colour *= mix(vec3(1.10, 0.80, 0.72), vec3(1.0), smoothstep(0.35, 0.95, tone));
        tone *= mix(0.80, 1.0, lit_rgb.w);
        if (vPart == PALM_PART[0] || vPart == PALM_PART[1]) tone *= mix(0.06, 1.0, smoothstep(0.10, 0.32, vPlace.y)); // inside the sleeve it is dark
    }
    if (!has(LIGHTS)) gleam = 0.0;
    vec3 of_eyes = eye_light(vPos, normal) * mix(0.20, 0.03, lit_rgb.w);
    if (vStuff == HAIR || vStuff == TAIL) tint = mix(tint, vec3(0.80, 1.02, 1.55), 0.7);
    vec3 seen = (colour + 0.07) * of_eyes + colour * tint * tone + colour * (0.9 * lamp_light(vPos, normal) + 0.6 * fly_lit(vPos)) + tint * gleam + lamps_in_it;
    float hatless = vStuff == HAT ? 1.0 : hat_leaves(vPos, vec3(0.0)) * mix(0.20, 1.0, hat_leaves(vPos, key));
    if (vStuff == FACE || vStuff == EYE) hatless *= hatless * hatless; // nobody sees a face under it
    seen *= hatless;
    seen *= mix(1.22, 1.0, close_by(screen.z / length(eye.xyz - vPos))); // far off she leads the eye
    outLight = vec4(seen, clamp((tone + gleam) * hatless + luminance(of_eyes + lamps_in_it), 0.0, 1.0));
    outForm = vec4(dot(normal, right.xyz), dot(normal, up_), length(eye.xyz - vPos), float(cloth_of(vStuff, vPart)));
}
#endif
