// her light and her forms, a pixel each: what her.glsl chooses her letters by
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aPlace;
layout(location = 3) in uint aStuff;
layout(location = 4) in vec3 aWeave;
layout(location = 5) in uint aPart;
out vec3 vPos, vNormal, vWeave;
out vec2 vPlace;
flat out int vStuff, vPart;
void main() {
    vPos = aPos; vNormal = aNormal; vPlace = aPlace; vWeave = aWeave; vStuff = int(aStuff); vPart = int(aPart);
    gl_Position = to_screen * vec4(eye_grown(vStuff, aPos), 1.0);
    gl_Position.z -= nearer_z(nearer_m(vStuff), gl_Position.w);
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
    if (vStuff == SLEEVE) // from the bend of the arm down and round the bag
        return 0.0060 * ridge(round_ * 2.0 + down * 9.0 + 1.3 * sin(down * 5.0)) * smoothstep(0.05, 0.25, down) * smoothstep(1.0, 0.80, down);
    if (vStuff == SHIRT) // from the shoulders into the sash
        return 0.0045 * ridge(round_ * 5.0 + down * 3.0 + 1.1 * sin(round_ * 2.0)) * smoothstep(0.15, 0.55, down);
    if (vStuff == SASH) return 0.0030 * ridge(down * TURN * 3.0 + 0.5 * sin(round_));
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
void main() {
    if (is_under_water(vPos)) discard;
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
    // the arm and the leg on the far side stand back
    float behind_m = dot(vPos.xy - her.xy, normalize(fwd.xy));
    tone *= mix(1.0, 0.74, smoothstep(0.04, 0.30, behind_m));
    vec3 tint = mix(vec3(1.10, 1.18, 1.32), mix(vec3(1.0), lit_rgb.rgb / luminance(lit_rgb.rgb), 0.30) * 1.55, lit_rgb.w);

    float gleam = 0.0;
    vec3 colour = vec3(0.0);
    if (vStuff < MASK) {
        colour = stuff_colour(vStuff, vPlace); // washed in the shade, its full colour in the light
        colour = mix(quiet(vStuff, colour), colour * (vStuff == HAKAMA ? 1.35 : 1.0), smoothstep(0.4, 0.9, tone));
    }
    float shine = pow(max(dot(normal, normalize(key + to_eye)), 0.0), 24.0);
    if (vStuff >= MASK) {
        vec4 paint = armour_paint(vStuff, vPlace, vWeave, inside);
        colour = paint.rgb;
        if (vStuff == MASK) tone = max(tone, 0.26); // its planes are seen on her dark side too
        gleam = paint.a * (0.75 * shine + 0.25 * pow(max(dot(normal, normalize(key + to_eye)), 0.0), 5.0));
        // lacquer: what lights it stands in it with a clear edge
        // (from low on the left, as her face looks down from the one who sees her)
        vec3 half_way = normalize(-0.74 * fwd.xyz - 0.52 * up_ - 0.50 * right.xyz);
        if (vStuff == MASK && !inside) gleam = paint.a * (0.10 * smoothstep(0.80, 0.97, dot(normal, half_way)) + 0.42 * smoothstep(0.984, 0.991, dot(normal, half_way)));
    } else if (vStuff == HAIR || vStuff == TAIL) {
        float strands = fract(vWeave.x * floor(max(vWeave.z, 0.02) / 0.012) + 0.25 * sin(vWeave.y * 21.0));
        colour = linear(vec3(46, 38, 58)) * (0.35 + 0.95 * smoothstep(0.0, 0.35, strands));
        gleam = 0.34 * pow(max(dot(normal, normalize(key + to_eye * 0.6)), 0.0), 9.0) * smoothstep(0.1, 0.5, strands);
    } else if (vStuff == BLADE || vStuff == GUARD || vStuff == SHEATH) {
        gleam = shine;
    }
    if (!has(LIGHTS)) gleam = 0.0;
    vec3 of_eyes = eye_light(vPos, normal) * mix(0.55, 0.30, lit_rgb.w);
    vec3 seen = (colour + 0.07) * of_eyes + colour * tint * tone + colour * (0.9 * lamp_light(vPos, normal) + 0.6 * fly_lit(vPos)) + tint * gleam;
    seen *= mix(1.22, 1.0, close_by(screen.z / length(eye.xyz - vPos))); // far off she leads the eye
    outLight = vec4(seen, clamp(tone + gleam + luminance(of_eyes), 0.0, 1.0));
    outForm = vec4(dot(normal, right.xyz), dot(normal, up_), length(eye.xyz - vPos), float(vPart));
}
#endif
