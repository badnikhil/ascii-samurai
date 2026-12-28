// her light and her forms, a pixel each: what her.glsl chooses her letters by
// not dimmed: it is about her, who stays bright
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
    gl_Position.z -= nearer_z(nearer_m(vStuff) + before_the_sea(vPos), gl_Position.w);
#ifdef WHOLE
    if (vStuff == EYE) gl_Position = vec4(2.0, 2.0, 2.0, 1.0); // it has holes (glr_people.c)
#endif
}
#else
in vec3 vPos, vNormal, vWeave;
in vec2 vPlace;
flat in int vStuff, vPart;
layout(location = 0) out vec4 outLight; // her colour in her light; a: how much light there is
layout(location = 1) out vec4 outForm;  // which way she faces: right, up; how far away, metres; which form, and after its point how much of the light is on water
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
    if (vStuff == SCARF && vWeave.z < 0.30) return 0.0035 * ridge(vPlace.x * TURN * 2.0 + 2.0 * vWeave.y); // its ends fall in folds along them
    if (vStuff == SHIRT) { // gathered by the sash: folds rise from it towards the shoulders and die away
        float left_m = (vWeave.x - 0.5) * CLOTH_WIDE_M, down_m = vWeave.y;
        float fan = left_m * (1.0 + 1.1 * down_m) * 62.0 + 1.3 * sin(9.0 * down_m + 14.0 * left_m);
        return 0.0060 * ridge(fan) * smoothstep(0.02, 0.24, down_m) + 0.0022 * ridge(2.3 * fan + 2.0) * smoothstep(0.12, 0.28, down_m);
    }
    if (is_bandit_cloth(vStuff) && vWeave.z > 0.40) { // pulled from the shoulder and round the elbow, gathered at the belt
        return 0.0085 * ridge(round_ * 3.0 + 9.0 * vWeave.y + 1.4 * sin(7.0 * vWeave.y + float(vPart))) + 0.0040 * ridge(round_ * 7.0 - 5.0 * vWeave.y + 2.0 * sin(round_ + 11.0 * vWeave.y));
    }
    if (is_folk_cloth(vStuff)) return 0.0050 * ridge(round_ * 5.0 + 1.2 * sin(down * 6.0 + float(vPart))) * smoothstep(0.0, 0.3, down);
    return 0.0;
}
// the way the surface faces with something so high upon it (Mikkelsen, Bump mapping unparametrized surfaces)
vec3 raised(vec3 normal, float high_m) {
    vec3 right_ = dFdx(vPos), up_ = dFdy(vPos);
    vec3 a = cross(up_, normal), b = cross(normal, right_);
    float area = dot(right_, a);
    vec3 slope = sign(area) * (dFdx(high_m) * a + dFdy(high_m) * b);
    vec3 raised_ = abs(area) * normal - slope;
    return dot(raised_, raised_) > 1e-24 ? normalize(raised_) : normal; // a patch of a pixel has no slope, and must not be not-a-number
}
// Three tones, as a painter would do it, not a slope of grey: deep shade, middle, light.
float tone_of(float facing) {
    return 0.09 + 0.36 * smoothstep(-0.25, 0.10, facing) + 0.55 * smoothstep(0.18, 0.52, facing);
}
// Heavy silk: deep shade in a fold, a long slope into the light.
float silk_tone(float facing) { return 0.07 + 0.25 * smoothstep(-0.40, 0.35, facing) + 0.68 * smoothstep(0.15, 0.90, facing); }
// Red cloth goes to wine in its folds and paler along their backs: with one red for all it is flat.
vec3 red_at(float tone) {
    vec3 deep = linear(vec3(104, 8, 30)), middle = linear(vec3(190, 18, 30)), back = linear(vec3(238, 44, 46));
    return mix(mix(deep, middle, smoothstep(0.12, 0.68, tone)), back, 0.7 * smoothstep(0.70, 1.0, tone));
}
float shape(float facing) { return is_robe(vStuff) ? silk_tone(facing) : tone_of(facing); }
vec3 hue(vec3 light, float kept) { return mix(vec3(1.0), light / luminance(light), kept); }
// Sun or moon, as far as it throws shadows, shapes her; the lamp of her own only fills what it leaves.
// A low sun and the moon throw weak shadows (to_light.w), and yet they are the light of the hour.
float sun_leads() { return min(2.2 * to_light.w, 1.0); }
const float SUN_LEADS = 0.90, FILL_LEFT = 0.50;
// How much light the hour has for her against noon: the number the land goes by, but she stays the clearest thing on it.
float of_hour() { return 0.84 + 0.16 * horizon.w; }
// Light from behind her on every edge that turns away: from the sun when it stands there, else from the sky.
vec3 rim_light(vec3 normal, vec3 to_eye, vec3 up_, float in_open) { // in_open: 0 in the shade of a tree
    float behind = sun_leads() * smoothstep(-0.10, 0.45, dot(to_light.xyz, fwd.xyz)) * in_open;
    vec3 way = normalize(mix(right.xyz * 0.70 + up_ * 0.45 + fwd.xyz * 0.55, to_light.xyz, behind));
    float edge = smoothstep(mix(0.35, 0.12, behind), mix(0.95, 0.70, behind), 1.0 - max(dot(normal, to_eye), 0.0));
    vec3 light = mix(vec3(0.26, 0.44, 0.80), mix(vec3(0.34, 0.42, 0.55), hue(lit_rgb.rgb, 0.8), behind), lit_rgb.w);
    light = mix(light, 0.6 * of_fireworks(), behind * burns.y);
    return light * edge * edge * smoothstep(-0.45 * behind, mix(0.65, 0.25, behind), dot(normal, way)) * (3.0 + behind * mix(9.0, 4.0, horizon.w)) * mix(0.45, 1.0, in_open) * of_hour();
}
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
const float BOUNCED_ON_HER = 2.5, BOUNCED_ON_FOLK = 1.5; // people stand brighter than the land in every light, so in this one too
void main() {
#ifndef WHOLE
    if (is_lost_under_water(vPos) || is_in_glare(gl_FragCoord.xy)) discard;
    if (is_off_eye(vStuff, vPlace)) discard;
#endif
    float wet = wet_on(vStuff, vPos, normalize(vNormal), vWeave), clings = wet > 0.0 ? wet_fold(vStuff, vWeave) : 0.0, high_m = fold_m() + WET_FOLD_M * wet * clings;
    vec3 to_eye = normalize(eye.xyz - vPos), geometry = normalize(vNormal);
    bool inside = dot(geometry, to_eye) < 0.0;
    if (inside) geometry = -geometry;
    vec3 normal = raised(geometry, high_m);
    vec3 up_ = cross(right.xyz, fwd.xyz);
    // a lamp of her own over the left shoulder of whoever looks: the camera never turns, nor does it
    vec3 key = normalize(up_ * 0.62 - right.xyz * 0.78 - fwd.xyz * 0.42);
    float not_shaded = lit_at(vPos, geometry), sun = max(dot(normal, to_light.xyz), 0.0) * not_shaded, leads = SUN_LEADS * sun_leads();
    // Three lights, each with its own shade, colour and strength at this hour: sun or moon; her own lamp; and by day
    // the sky from above with what the ground throws back, so that no side of her is black (bounced() where it is on).
    float fold = fold_open(vStuff, vPlace);
    float behind_m = dot(vPos.xy - her.xy, normalize(fwd.xy)); // the arm and the leg on the far side stand back
    float back = fold * (is_folk(vStuff) ? 1.0 : mix(1.0, 0.74, smoothstep(0.04, 0.30, behind_m)));
    // In the shade of a tree or a cloud her own lamp and the sky have less as well. Asked 2 m towards the sun: she
    // herself is no shade to stand in.
    float in_open = lit_at(vPos + to_light.xyz * 2.0, geometry, false);
    float low = smoothstep(1.0, 0.65, horizon.w); // a low sun is orange on its side, and what it leaves is blue and dim
    float hour = of_hour() * mix(1.0, mix(0.40, 1.0, in_open) * mix(1.0, 0.30, low), lit_rgb.w); // where no sun comes to by day
    float by_sun = leads * shape(dot(normal, to_light.xyz)) * not_shaded * back;
    if (is_robe(vStuff)) by_sun += 0.34 * leads * max(-dot(normal, to_light.xyz), 0.0) * in_open * fold; // thin silk lets some through
    // it stands for the light from round about: it steps back where that is worked out
    float fill = mix(has(SKYLIGHT) ? mix(1.0, 0.45, lit_rgb.w) : 1.0, has(BOUNCE) ? 0.4 * FILL_LEFT : FILL_LEFT, leads) * (1.0 - 0.8 * by_bolt()) * (1.0 - 0.6 * burns.y); // before a bolt she is a dark shape
    float by_lamp = fill * shape(dot(normal, key)) * mix(0.30, 1.0, vStuff == HAT ? 1.0 : hat_leaves(vPos, key)) * back * mix(0.42, 1.0, in_open);
    float by_sky = has(SKYLIGHT) ? 0.0 : (0.15 + 0.07 * normal.z) * mix(0.45, 1.0, fold) * (is_robe(vStuff) ? 1.5 : 1.0) * mix(is_robe(vStuff) ? 0.5 : 0.0, 1.0, lit_rgb.w) * mix(0.60, 1.0, in_open);
    float tone = 1.0 - (1.0 - by_sun) * (1.0 - by_lamp) * (1.0 - by_sky), bright = smoothstep(0.22, 0.78, tone);
    if (is_folk(vStuff)) tone = max(tone * 0.85, vStuff == FOLK_FACE ? 0.42 * hour : 0.0); // nobody is as bright as she is
    vec3 of_sun = mix(vec3(0.92, 1.12, 1.45), hue(lit_rgb.rgb, 0.85) * mix(vec3(1.55), vec3(2.2, 2.5, 1.5), low), lit_rgb.w) * mix(0.45, 1.0, of_hour()) * mix(1.0, 0.60, low * lit_rgb.w);
    of_sun *= 1.0 + 1.3 * by_bolt(); // no lamp of hers comes near it
    of_sun = mix(of_sun, 2.1 * of_fireworks(), burns.y);
    vec3 of_lamp = mix(vec3(0.84, 1.02, 1.45), mix(hue(lit_rgb.rgb, 0.32) * 1.45, hue(shade_rgb.rgb, 0.40) * 1.15, low), lit_rgb.w) * hour, of_sky = mix(vec3(0.74, 0.94, 1.62), hue(shade_rgb.rgb, 0.50) * 1.25, lit_rgb.w) * hour;
    float lamp_left = by_lamp * (1.0 - 0.9 * low * smoothstep(0.05, 0.45, by_sun)), sky_left = by_sky * (1.0 - 0.7 * low * smoothstep(0.05, 0.45, by_sun)); // orange and blue on one place are pink
    vec3 tint = (of_sun * by_sun + of_lamp * lamp_left + of_sky * sky_left) / max(by_sun + lamp_left + sky_left, 1e-3);

    float gleam = 0.0, near = close_by(screen.z / length(eye.xyz - vPos));
    vec3 colour = vec3(0.0);
    if (vStuff < SCARF || is_folk(vStuff)) {
        colour = stuff_colour(vStuff, vPlace); // washed in the shade, its full colour in the light
        colour = vStuff == SASH ? red_at(tone) : mix(quiet(vStuff, colour), colour, smoothstep(0.4, 0.9, tone));
    }
    float shine = pow(max(dot(normal, normalize(key + to_eye)), 0.0), 24.0);
    vec3 lamps_in_it = vStuff == BLADE ? steel(normal, to_eye, colour, tone, shine) : vec3(0.0);
    if (vStuff >= SCARF && !is_folk(vStuff)) {
        vec4 paint = armour_paint(vStuff, vPlace, vWeave, inside);
        colour = paint.rgb;
        if (vStuff == SCARF) { tone = mix(tone, 0.13 + 0.87 * smoothstep(-0.30, 0.65, dot(normal, key)), 0.6); tone = max(tone, 0.13); colour = red_at(tone); }
        if (vStuff == HAT) { // straw runs out from the crown, so the light lies on it in two wedges (as on hair)
            vec3 round_ = normalize(cross(normal, hat_up.xyz) + 1e-5), out_ = cross(round_, normal);
            vec3 lamp = normalize(mix(key, to_light.xyz, leads));
            float slide = dot(out_, normalize(lamp + to_eye));
            gleam = 0.22 * pow(max(1.0 - slide * slide, 0.0), 14.0) * tone;
            tone *= mix(0.45, 1.0, smoothstep(0.45, 0.95, dot(normal, lamp))); // so flat a cone needs more than its slope to have a dark side
        } else gleam = paint.a * (0.75 * shine + 0.25 * pow(max(dot(normal, normalize(key + to_eye)), 0.0), 5.0));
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
        gleam = is_steel(vStuff) ? 0.12 * shine : shine;
        if (vStuff == BLADE) { // it is bent, so one spot of it at a time throws the light back, and that runs along it as it turns
            vec3 along = normalize(dFdx(vPos) * dFdx(vPlace.y) + dFdy(vPos) * dFdy(vPlace.y) + 1e-7);
            float off = 0.71 * (vPlace.y - 0.5) - 0.40 * dot(along, normalize(normalize(mix(key, to_light.xyz, leads)) + to_eye)); // metres
            float at_edge = smoothstep(1.5, 0.7, 6.0 * min(vPlace.x, 1.0 - vPlace.x));
            gleam += fresh.w * (3.4 * at_edge * exp(-off * off / 0.00035) + 0.45 * exp(-off * off / 0.018)) * mix(1.0, not_shaded, leads) * mix(0.6, 1.0, hour);
            gleam += (3.0 + 5.0 * at_edge) * by_bolt(); // all of it throws a bolt back
        }
    }
    vec3 on_water = water_on(vStuff, colour, vPos, normal, vPlace, vWeave, wet, clings, not_shaded);
    lamps_in_it += on_water + through_cloth(vStuff, colour, vPos, normal, vPlace, inside, in_open);
    if (is_skin(vStuff)) { // soft, and warm where the light leaves it
        colour = vStuff == SKIN ? linear(STUFF[SKIN]) : colour;
        tone = 0.34 + 0.66 * smoothstep(-0.35, 0.62, dot(normal, key)) * mix(1.0, 0.85 + 0.25 * sun, to_light.w);
        colour *= mix(vec3(1.10, 0.80, 0.72), vec3(1.0), smoothstep(0.35, 0.95, tone));
        tone *= mix(0.80, 1.0, lit_rgb.w);
        if (vPart == PALM_PART[0] || vPart == PALM_PART[1]) tone *= mix(0.06, 1.0, smoothstep(0.10, 0.32, vPlace.y)); // inside the sleeve it is dark
    }
    if (!has(LIGHTS)) gleam = 0.0;
    vec3 of_eyes = eye_light(vPos, normal) * mix(0.14, 0.03, lit_rgb.w);
    if (is_skin(vStuff)) tint = mix(tint, vec3(luminance(tint)), 0.55 * (1.0 - lit_rgb.w)); // she is alive by moonlight too
    if (!inside && holds_snow(vStuff, vPos)) { // the white that closes under the letters of the snow (her.glsl)
        float lies = smoothstep(mix(1.05, 0.62, snow.w), mix(1.10, 0.78, snow.w), geometry.z);
        if (vStuff == HAT) lies = smoothstep(0.35, 0.95, snow.w) * step(0.2, geometry.z);
        colour = mix(colour, vec3(0.62, 0.70, 0.84) * (vStuff == HAT ? 0.62 : 0.85), lies);
        tone = mix(tone, max(tone, 0.50), lies);
        gleam *= 1.0 - lies;
    }
    if (vStuff == HAIR || vStuff == TAIL) tint = mix(tint, vec3(0.80, 1.02, 1.55), 0.7);
    // By a fire it is the fire that lights her: her own lamp, the sky and the lanterns give way.
    vec2 fire = fire_on(vPos, normal);
    float others = 1.0 - fire.y * mix(0.74, 0.30, lit_rgb.w);
    tone *= others;
    gleam *= others;
    // Beside a lamp the lamp leads: warm on its side, and her own steps back.
    vec3 lamps = 1.4 * lamp_light(vPos, normal) * others;
    float lamp_lit = clamp(luminance(lamps), 0.0, 1.0);
    if (is_robe(vStuff)) lamps = mix(vec3(luminance(lamps)), lamps, 0.95) * mix(0.35, 1.0, fold) * 1.7 / (1.0 + 2.0 * luminance(lamps)); // or white silk beside a fire is one flat patch, the colour of her skin
    tone *= 1.0 - 0.45 * smoothstep(0.02, 0.35, lamp_lit);
    colour = mix(colour, vec3(1.25 * luminance(colour)), (vStuff == HAT ? 0.8 : 0.35) * by_bolt()); // the eye has no time for more colour
    if (vStuff == BLADE) { // a fire near by lies on its edge, and one bright spot of it runs along as the blade turns
        vec3 to_fire = vec3(0.0);
        for (int i = 0; i < lamp_count.x; i++) { vec3 way = lamp_now[i].xyz - vPos; to_fire += way * lamp_now[i].w / (dot(way, way) + 0.35); }
        vec3 along = normalize(dFdx(vPos) * dFdx(vPlace.y) + dFdy(vPos) * dFdy(vPlace.y) + 1e-7);
        float off = 0.71 * (vPlace.y - 0.5) - 0.40 * dot(along, normalize(normalize(to_fire + 1e-5) + to_eye)); // metres
        lamps_in_it += WARM * min(length(to_fire), 1.5) * fresh.w * (0.9 * smoothstep(1.5, 0.7, 6.0 * min(vPlace.x, 1.0 - vPlace.x)) + 3.5 * exp(-off * off / 0.006));
    }
    lamps += WARM * 1.7 * beam_on(vPos, normal);
    vec3 seen = (colour + 0.07) * of_eyes + colour * tint * tone + colour * (lamps + 0.6 * fly_lit(vPos)) + tint * gleam + lamps_in_it;
    float hatless = vStuff == HAT ? 1.0 : hat_leaves(vPos, vec3(0.0));
    if (vStuff == FACE || vStuff == EYE) hatless *= hatless * hatless * mix(0.01, 1.0, hat_leaves(vPos, key)); // nobody sees a face under it
    seen *= hatless;
    seen += colour * bounced(vPos) * (is_folk(vStuff) ? BOUNCED_ON_FOLK : BOUNCED_ON_HER) * mix(0.35, 1.0, lit_rgb.w);
    // it comes from below, under the brim of her hat too
    seen += (colour + 0.02) * FIRELIGHT * 4.2 * fire.x * mix(0.40, 1.0, fold) * (vStuff == FACE || vStuff == EYE ? 0.35 : 1.0);
    // it is she who stands out, not the men
    vec3 rim = has(RIM) ? rim_light(normal, to_eye, up_, in_open) * mix(1.5, 1.0, near) * (is_bandit(vStuff) ? 0.3 : is_skin(vStuff) ? 0.5 : 1.0) : vec3(0.0);
    rim *= others;
    seen += (colour + 0.10) * rim;
    seen *= mix(mix(0.85, 1.20, bright), 1.0, near); // far off she leads the eye
    outLight = vec4(seen, clamp((tone * mix(0.55, 1.0, hour) + gleam) * hatless + luminance(of_eyes) + 0.8 * lamp_lit + 1.3 * fire.x + 0.7 * luminance(rim) + luminance(lamps_in_it), 0.0, 1.0));
    outForm = vec4(dot(normal, right.xyz), dot(normal, up_), length(eye.xyz - vPos), float(cloth_of(vStuff, vPart)) + WATER_SHARE * luminance(on_water) / (luminance(seen) + luminance(on_water) + 0.02));
}
#endif
