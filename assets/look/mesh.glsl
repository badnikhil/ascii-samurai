// the body under the letters: dark, and it hides what is behind it. Of her: her shadow, her outline and
// her picture in the pond; the rest is her.glsl
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aPlace;
layout(location = 3) in uint aStuff;
layout(location = 4) in vec3 aWeave;
layout(location = 5) in uint aPart;
layout(location = 6) in float aShare;
uniform int uPass; // 0 the picture, 1 + n shadow map n, 3 the outline
uniform vec3 uFrom; // where the mesh lies
out vec3 vPos, vNormal, vWeave;
out vec2 vPlace;
flat out int vStuff, vPart;
out float vWet;
out float vLamps; // on the bodies under the letters, corner by corner: the letters carry the edges of the shadows
void main() {
    bool is_hers = !is_thing(int(aStuff));
    vPos = is_hers ? carried(aPos, aPart, aShare) : swung(aPos + uFrom, aPart);
    if (uMirror > 0.0) vPos = eye_grown(int(aStuff), vPos);
    vNormal = is_hers ? turned(aNormal, aPart, aShare) : aNormal; vPlace = aPlace; vStuff = int(aStuff); vWeave = aWeave; vPart = int(aPart);
    bool is_lit = is_hers ? uMirror > 0.0 : vStuff == 21 || vStuff == 22 || vStuff == SET_STONE || vStuff == WARM_STONE || vStuff == SET_LEAF;
    vLamps = uPass == 0 && is_lit ? lamp_sum(vPos + vNormal * 0.02, vNormal, 0.10) : 0.0;
    vWet = uPass == 0 && !is_hers ? wet_thing(vStuff == SET_WOOD, vPos, vNormal) : 0.0;
    if (uPass == 1 || uPass == 2) {
        // A low sun shines under her hem: two lines and then a block. There the shadow of the skirt reaches down.
        if (vStuff == HAKAMA && counts.w == 0) vPos.z -= 0.17 * aPlace.y * aPlace.y * smoothstep(0.5, 0.25, to_light.z);
        gl_Position = to_shadow[uPass - 1] * vec4(vPos, 1.0);
        return;
    }
    if (uPass == 3 && (vStuff == HAIR || vStuff == TAIL)) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; } // single hairs are thinner than a line
    float grow = uPass == 3 ? 1.4 / screen.z * length(vPos - eye.xyz) : 0.0;
    float up = is_hers ? 0.0 : house_moves(vPos, aPart);
    if (up > ROOF_GONE_M) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }
    gl_Position = mirrored_on_screen(vPos + vNormal * grow + vec3(0.0, 0.0, up));
    gl_Position.z -= nearer_z(nearer_m(vStuff), gl_Position.w);
}
#elif defined DEPTH_ONLY
void main() {} // its depth is all: for the shadow maps
#else
in vec3 vPos, vNormal, vWeave;
in vec2 vPlace;
flat in int vStuff, vPart;
in float vLamps, vWet;
uniform int uPass;
out vec4 outColour;
vec3 stage_here(vec3 normal) { // stage_of, with the light of the lamps from the corners
    float open;
    vec3 stage = stage_unlit(vPos + normal * 0.02, normal, open);
    return stage + (lamp_seen(vLamps) + fly_lit(vPos)) * mix(0.35, 1.0, open);
}
void main() {
    if (uMirror <= 0.0 && is_under_water(vPos)) discard;
    if (!is_thing(vStuff) && is_in_glare(gl_FragCoord.xy)) discard; // her outline, and her picture in the water
    if (uPass == 3) { outColour = vec4(0.0, 0.0, 0.0, 1.0); return; }
    // the feet of who wades have no picture: it would stand over the water, before her skirt. Nor has anything in a river
    if (uMirror > 0.0 && (vPos.z < water_z() || pond.z <= 0.0 && length(water_at(vPos.xy).yz) > STILL_MPS)) discard;
    if (uMirror > 0.0 && (vStuff == 25 || vStuff == 26)) discard; // BARK, NEEDLE: a pine torn by ripples is only shreds
    if (is_torn(is_thing(vStuff) ? 0.0 : -0.22)) discard;
    float tall_m = LETTER_M * finer_of(vStuff), cols = cols_of(vWeave, tall_m); // hers, in the pond
    vec2 to_cell = vec2(cols, 1.0 / tall_m), dx = dFdx(vWeave.xy) * to_cell, dy = dFdy(vWeave.xy) * to_cell;
    if (is_thing(vStuff)) { // paper glows a little between its letters
        vec3 fill = vStuff == 21 || vStuff == 22 ? vec3(0.050, 0.011, 0.0012) : vStuff == 23 ? vec3(0.5, 0.16, 0.03) : vec3(0.0009, 0.0010, 0.0018);
        if (vStuff == 21 || vStuff == 22) fill = mix(paper_dark(stage_here(normalize(vNormal))) * 0.42, fill, paper_lit(uint(vPart)));
        if (vStuff == 23) fill *= paper_lit(uint(vPart));
        if (vStuff == SHOJI || vStuff == LANTERN) fill = mix(vec3(0.155, 0.140, 0.108) * no_light_behind(), vec3(0.110, 0.032, 0.006), paper_lit(uint(vPart)));
        if (vStuff == SHOJI) fill *= mix(1.0, mix(0.12, 1.5, min(light_behind(vPos, normalize(vNormal)), 1.2)), paper_lit(uint(vPart))); // whoever walks behind it
        if (vStuff == SET_WOOD) fill = mix(vec3(0.015, 0.010, 0.006), vec3(0.010, 0.0045, 0.0018), lamps_left());
        if (vStuff == SET_STONE || vStuff == WARM_STONE || vStuff == SET_LEAF) { // closed bodies: light above, dark at the side, face by face
            vec3 flat_ = normalize(cross(dFdx(vPos), dFdy(vPos)));
            if (dot(flat_, seen_from() - vPos) < 0.0) flat_ = -flat_;
            vec3 paint = vStuff == SET_STONE ? vec3(0.42, 0.43, 0.48) : vStuff == WARM_STONE ? vec3(0.50, 0.42, 0.33) : vec3(0.05, 0.13, 0.045);
            float up = max(flat_.z, 0.0);
            fill = paint * (stage_here(flat_) + vec3(0.05, 0.055, 0.07)) * mix(0.03, mix(0.055, 0.13, lamps_left()), up * up);
            // its skin, under the larger signs: small ones without a gap, so that no plain plate is left close by
            vec2 on_it = up > 0.5 ? vPos.xy + mod(origin.xy, 1024.0) : vec2(dot(vPos.xy + mod(origin.xy, 1024.0), normalize(vec2(-flat_.y, flat_.x) + 1e-5)), vPos.z);
            on_it = up > 0.5 ? vec2(dot(on_it, right.xy), dot(on_it, normalize(fwd.xy))) / vec2(0.034, 0.066) : on_it / vec2(0.034, 0.056);
            on_it.x += 0.5 * float(int(floor(on_it.y)) & 1) + 0.23 * sin(floor(on_it.y) * 2.4);
            uint own = hash_at(ivec2(floor(on_it)), 53u);
            float skin = ink_at(float(int[](5, 56, 3, 88, 11, 10, 40, 6)[own & 7u]), vec2(fract(on_it.x), 1.0 - fract(on_it.y))); // % X # x + * H &
            fill *= mix(1.0, mix(0.22, 1.5 + 1.1 * unit(hash_u(own)), skin), 0.35 + 0.65 * close_by(screen.z / length(eye.xyz - vPos)));
        }
        bool is_paper = vStuff == 21 || vStuff == 22 || vStuff == 23 || vStuff == SHOJI || vStuff == LANTERN || vStuff == FLAME;
        if (!is_paper) fill = wet_colour(fill, vWet, 0.35);
        if (has_snow() && normalize(vNormal).z > 0.30 && vStuff != 21 && vStuff != 22 && vStuff != 23 && vStuff != SHOJI && vStuff != FLAME && vStuff != 26) {
            float on = snow_on_thing(vPos, normalize(vNormal), vStuff == 17 || vStuff == 18 || vStuff == SET_TILE || vStuff == LANTERN);
            bool is_low = on > 0.0 && vNormal.z > 0.7 && vStuff != SET_TILE && vStuff != LANTERN; // PERF: a roof is over the lamps
            vec3 light = stage_here(normalize(vNormal)) + (is_low ? max(lamp_seen(lamp_sum(vPos + vec3(0.0, 0.0, 0.05), normalize(vNormal), ON_SOIL)) - lamp_seen(vLamps), 0.0) : vec3(0.0));
            const vec2 FLAKE_M = vec2(0.054, 0.085);
            vec2 lies = to_world(vPos.xy), net = vec2(dot(lies, right.xy), dot(lies, normalize(fwd.xy))) / FLAKE_M;
            net.y += unit(hash_u(uint(int(floor(net.x))))); // each column at its own height
            uint own = hash_at(ivec2(floor(net)), 31u);
            float sign_ = sign_ink(snow_sign(own), fract(net), FLAKE_M.x * screen.z / length(eye.xyz - vPos));
            fill = mix(fill, snow_seen(snow_light(light, 1.0, normalize(vNormal)), vec2(sign_, chance(own, 8u))), smoothstep(0.006, 0.030, on));
        }
        vec3 least = uMirror == 0.0 ? vec3(0.0009, 0.0010, 0.0018) : !is_puddle_at(at_water()) ? vec3(0.0022, 0.0075, 0.0080) : 0.6 * puddle_body();
        float left = world_left(vStuff == 21 || vStuff == 22 || vStuff == 23 || vStuff == SHOJI || vStuff == LANTERN);
        outColour = vec4(max(fill * in_water(), least) * left, 1.0); // no blacker than the water
        return;
    }
    if (is_off_eye(vStuff, vPlace)) discard;
    vec3 normal = normalize(vNormal), to_eye = normalize(seen_from() - vPos);
    bool inside = dot(normal, to_eye) < 0.0;
    if (inside) normal = -normal;
    if (vStuff == EYE && in_eye(vPlace, min(eyes[0].w, 1.0)) > 0.0) { outColour = vec4((EYE_LIGHT * 1.1 + vec3(1.0, 1.25, 1.2)) * in_water(), 1.0); return; }
    float open = contact_at(vPos, normal) * 0.5 + 0.5;
    vec3 light = her_light(vPos, normal, open, lamp_seen(vLamps) + fly_lit(vPos)) * fold_open(vStuff, vPlace);
    vec3 colour = vStuff >= SCARF && !is_folk(vStuff) ? armour_paint(vStuff, vPlace, vWeave, inside).rgb : quiet(vStuff, stuff_colour(vStuff, vPlace));
    float bright = clamp(luminance(light) * 0.6, 0.0, 1.0);
    vec2 q = letters_at(vWeave, vPart, cols, tall_m), cell = floor(q);
    float ink = has(LETTERS) ? glyph_ink(glyph_for(vStuff, cell, vPart), q - cell, dx, dy, bright) : 0.0;
    vec3 seen = colour * light * mix(has(FILL) ? ground_of(vStuff, bright) : 0.0, 1.5, ink);
    seen *= 0.70 + 0.30 * sin(vPos.z * 31.0 + screen.w * 2.3 + 2.0 * sin(vPos.z * 7.0)); // the ripples break it
    outColour = vec4(seen * in_water() * (is_bandit(vStuff) || is_folk(vStuff) ? world_left() : 1.0), 1.0);
}
#endif
