// what she and things are made of; the numbers are hero_body.h's BodyStuff, then things, then her armour
const int SKIN = 0, SHIRT = 1, SLEEVE = 2, LEGGINGS = 3, SHOE = 4, HAIR = 5, TAIL = 6, SASH = 7;
const int SHEATH = 8, HILT = 9, COLLAR = 10, HAKAMA = 11, GUARD = 12, BLADE = 13; // 14 was her bare face
const int WOOD = 15, STONE = 16, SCARF = 28, FACE = 29, HOOD = 30, UNDER = 31, EYE = 32, HAT = 33, TABI = 34; // from 15 to 27 it is a thing
const int SHOJI = 40, LANTERN = 41, FLAME = 42, SET_WOOD = 43, SET_TILE = 46, SET_TATAMI = 47, SET_STRAW = 48, SET_STONE = 49, SET_LEAF = 52, SET_BAMBOO = 54, WARM_STONE = 57, SET_WATER = 58; // from 40 on: SET_ of look_set.h
// paper of a lantern and what burns in it: they throw no shadow by lamplight
bool lets_light_through(int stuff) { return stuff == 22 || stuff == 23 || stuff == LANTERN || stuff == FLAME; }
bool is_thing(int stuff) { return stuff >= WOOD && stuff < SCARF || stuff >= SHOJI && stuff < 64; } // from 64 on: people
const vec3 STUFF[17] = vec3[](
    vec3(240, 196, 168), vec3(232, 236, 244), vec3(232, 236, 244), vec3(32, 36, 86),
    vec3(128, 92, 72), vec3(50, 38, 50), vec3(50, 38, 50), vec3(206, 22, 30), vec3(120, 24, 34),
    vec3(92, 96, 128), vec3(206, 22, 30), vec3(62, 78, 164), vec3(224, 176, 84),
    vec3(226, 240, 255), vec3(240, 188, 156), vec3(150, 112, 74), vec3(142, 142, 150));
// the villagers: villager_mesh.h's FolkStuff, colours of earth
const int FOLK = 64, FOLK_FACE = 65, FOLK_HAIR = 66, FOLK_WHITE_HAIR = 67, FOLK_STRAW = 68, FOLK_ASH = 69, FOLK_OCHRE = 70, FOLK_HEMP = 71;
const int FOLK_WOOD = 75, FOLK_WICKER = 76, FOLK_LEAVES = 77, FOLK_FOOT = 78; // 79 is linen
const vec3 FOLK_STUFF[16] = vec3[](
    vec3(206, 156, 122), vec3(214, 164, 130), vec3(44, 38, 38), vec3(158, 154, 148), vec3(158, 130, 80),
    vec3(112, 112, 102), vec3(136, 100, 56), vec3(146, 132, 108), vec3(58, 56, 66), vec3(52, 42, 38),
    vec3(98, 114, 140), vec3(120, 88, 56), vec3(138, 104, 60), vec3(80, 92, 50), vec3(134, 110, 68), vec3(188, 178, 156));
bool is_folk(int stuff) { return stuff >= FOLK && stuff < 80; } // 80: the bandits
bool is_folk_cloth(int stuff) { return stuff > FOLK_STRAW && stuff < FOLK_WOOD || stuff == 79; }
vec3 linear(vec3 srgb) { return pow(srgb / 255.0, vec3(2.2)); }

// The three who come for her: bandit_parts.h's BanditStuff. Dark cold cloth, so that her red leads.
const int BANDIT = 80, BANDIT_FACE = 81, BANDIT_HAIR = 82, BANDIT_COAT = 83, BANDIT_BLUE = 84, BANDIT_RUST = 85, BANDIT_WRAP = 86;
const int BANDIT_BELT = 87, BANDIT_CLOTH = 88, BANDIT_MASK = 89, BANDIT_STEEL = 90, BANDIT_IRON = 91, BANDIT_GRIP = 92, BANDIT_LACQUER = 93, BANDIT_LINING = 94;
const vec3 BANDIT_STUFF[15] = vec3[](
    vec3(186, 138, 110), vec3(186, 138, 110), vec3(30, 28, 34), vec3(66, 69, 80), vec3(42, 50, 72), vec3(92, 58, 44),
    vec3(136, 126, 108), vec3(40, 38, 44), vec3(56, 57, 68), vec3(74, 77, 84), vec3(190, 204, 222), vec3(70, 64, 60),
    vec3(44, 46, 58), vec3(44, 32, 32), vec3(5, 5, 6));
bool is_bandit(int stuff) { return stuff >= BANDIT; }
bool is_bandit_cloth(int stuff) { return stuff >= BANDIT_COAT && stuff <= BANDIT_CLOTH; }
vec4 bandit_paint(int stuff, vec2 place, vec3 weave) { // a: how much it gleams
    vec3 colour = linear(BANDIT_STUFF[clamp(stuff - BANDIT, 0, 14)]);
    bool is_rough = place.y >= 8.0; // BANDIT_MARK_ROUGH
    if (is_rough) place.y -= 8.0;
    if (stuff == BANDIT_FACE) { // add_face in bandit_mesh.c. Narrow eyes under drawn brows
        vec2 at = vec2((place.x - 0.25) * 0.50, (0.5 - place.y) * 0.37), off = vec2(abs(at.x), at.y);
        float soft = clamp(fwidth(at.y), 0.0004, 0.006), t = (off.x - 0.014) / 0.042;
        float lid = 0.0036 * pow(max(1.0 - pow(abs(t - 0.5) * 2.0, 2.0), 0.0), 0.7), in_eye_ = smoothstep(soft, -soft, abs(off.y - 0.001 - 0.10 * (off.x - 0.034)) - lid);
        float iris = smoothstep(0.0068, 0.0052, length(vec2(off.x - 0.034, off.y - 0.002)));
        colour = mix(colour, mix(vec3(0.50, 0.46, 0.43), mix(vec3(0.115, 0.058, 0.026), vec3(0.006), smoothstep(0.0040, 0.0026, length(vec2(off.x - 0.034, off.y - 0.002)))), iris), in_eye_);
        float upper = smoothstep(soft, -soft, abs(off.y - 0.0025 - 0.10 * (off.x - 0.034) - lid) - 0.0012) * step(0.0, t) * step(t, 1.0);
        float brow = smoothstep(soft, -soft, abs(off.y - 0.0135 - 0.30 * (off.x - 0.012)) - 0.0042 * smoothstep(1.15, 0.5, t)) * step(-0.12, t) * step(t, 1.12);
        float nostril = exp(-pow((off.x - 0.0088) / 0.0042, 2.0) - pow((at.y + 0.0365) / 0.0032, 2.0));
        float mouth = smoothstep(soft, -soft, abs(at.y + 0.0605 + 0.16 * at.x * at.x / 0.02) - 0.0013) * smoothstep(0.026, 0.021, off.x);
        colour *= 1.0 - 0.93 * max(max(upper, brow), max(0.8 * mouth, 0.7 * nostril));
        colour += vec3(1.7, 1.75, 1.9) * in_eye_ * smoothstep(0.0021 + soft, 0.0012, length(at - vec2(sign(at.x) * 0.034 - 0.0024, 0.0036))); // a glint, from where the light comes
        if (is_rough) { // cropped hair to a true hairline, deep eyes, a scar through his left brow
            float grain = unit(hash_at(ivec2(floor(at / 0.0016)), 5u)), edge_ = 0.050 + 0.016 * smoothstep(0.012, 0.040, off.x) - 0.075 * smoothstep(0.050, 0.078, off.x) + 0.005 * (grain - 0.5);
            colour *= mix(vec3(1.0), vec3(0.20, 0.19, 0.21) * (0.55 + 0.9 * grain), smoothstep(-0.004, 0.007, at.y - edge_));
            colour *= mix(vec3(0.34, 0.30, 0.31), vec3(1.0), smoothstep(0.55, 1.25, length((off - vec2(0.033, 0.004)) / vec2(0.026, 0.017))));
            colour *= mix(vec3(1.0), vec3(0.40, 0.37, 0.38) * (0.7 + 0.6 * grain), smoothstep(-0.030, -0.052, at.y + 0.35 * max(off.x - 0.045, 0.0) * -1.0)); // the roots of his beard
            float along = clamp((at.y + 0.026) / 0.076, 0.0, 1.0), scar = abs(-at.x - 0.031 - 0.007 * along - 0.0012 * sin(at.y * 420.0));
            float cut = smoothstep(0.0034 + soft, 0.0016, scar) * step(-0.026, at.y) * step(at.y, 0.050);
            colour = mix(colour, linear(vec3(232, 190, 168)), 0.95 * cut * (1.0 - in_eye_));
            colour *= 1.0 - 0.60 * smoothstep(0.0016, 0.0, abs(scar - 0.0048)) * step(-0.026, at.y) * step(at.y, 0.050);
            float bent_m = 0.0065 * exp(-pow((at.y + 0.012) / 0.014, 2.0)); // the nose: broken once, it goes off to a side; dark beside it
            colour *= 1.0 - 0.50 * exp(-pow((abs(at.x - bent_m) - 0.0165) / 0.0050, 2.0)) * smoothstep(-0.040, -0.028, at.y) * smoothstep(0.020, 0.004, at.y);
        } else colour *= mix(vec3(0.42, 0.40, 0.42), vec3(1.0), smoothstep(-0.050, -0.030, at.y + 0.10 * step(0.075, off.x)) * 0.6 + 0.4); // stubble
    }
    if (stuff == BANDIT_HAIR) {
        float strand = unit(hash_u(uint(max(weave.x * floor(max(weave.z, 0.02) / 0.0030), 0.0))));
        return vec4(colour * (0.35 + 1.1 * strand), 0.10 * strand);
    }
    if (stuff == BANDIT_STEEL) { // from the edge up: pale, the wave of the temper, darker, the ridge, a dark back
        float u = 6.0 * min(place.x, 1.0 - place.x), wave_ = 0.50 + 0.10 * sin(weave.y * 210.0) + 0.06 * sin(weave.y * 530.0 + 1.0);
        float soft = max(fwidth(u) * 1.2, 0.03);
        colour = mix(vec3(0.13, 0.16, 0.21), vec3(0.72, 0.80, 0.90), smoothstep(wave_ + soft + 0.06, wave_ - soft, u));
        colour += vec3(0.45) * exp(-pow((u - 1.0) / (0.035 + soft), 2.0));
        return vec4(colour * mix(1.0, 0.16, smoothstep(1.35, 1.75, u)), 0.9);
    }
    if (stuff == BANDIT_GRIP) { // bands that cross over pale ray skin
        vec2 at = vec2(place.x * 4.0, weave.y / 0.028);
        float cross_ = min(abs(fract(at.x + at.y) - 0.5), abs(fract(at.x - at.y) - 0.5));
        return vec4(mix(linear(vec3(150, 142, 126)), colour, smoothstep(0.30, 0.20, cross_)), 0.0);
    }
    if (stuff == BANDIT_WRAP) colour *= mix(0.30, 1.0, smoothstep(0.03, 0.16, abs(fract(weave.y / 0.034 + place.x) - 0.5))); // wound round and round
    if (stuff == BANDIT_MASK) { // add_mask in bandit_mesh.c: a pale worn rim, and teeth that shut on each other
        float across_m = (place.x - 0.25) * 0.50, down_m = 0.112 * place.y, off_ = abs(across_m), soft = clamp(fwidth(down_m), 0.0004, 0.004);
        vec3 pale = vec3(0.86, 0.87, 0.84);
        float saw = abs(fract(across_m / 0.0135) - 0.5) * 2.0, gape = 0.0125 * smoothstep(0.075, 0.0, off_), line = 0.0565 - 0.10 * off_;
        float in_mouth = smoothstep(0.072, 0.066, off_) * smoothstep(soft, -soft, abs(down_m - line) - gape);
        float tooth = max(smoothstep(-soft, soft, line - gape + 1.35 * gape * saw - down_m), smoothstep(-soft, soft, down_m - line - gape + 1.35 * gape * (1.0 - saw)));
        colour = mix(colour, mix(vec3(0.006), pale, tooth), in_mouth);
        colour = mix(colour, pale, smoothstep(0.0040 + soft, 0.0040 - soft, down_m) * 0.9);
        colour *= mix(0.45, 1.0, smoothstep(0.0, 0.0022, abs(off_ - 0.030 - 0.35 * down_m))); // the seam of its plates
        return vec4(colour, 0.75);
    }
    return vec4(colour, stuff == BANDIT_IRON ? 0.5 : stuff == BANDIT_LACQUER ? 0.7 : 0.0);
}

// far off they are drawn higher, or they would be less than a pixel high
vec3 eye_grown(int stuff, vec3 pos) {
    if (stuff != EYE) return pos;
    vec3 middle = distance(pos, eyes[0].xyz) < distance(pos, eyes[1].xyz) ? eyes[0].xyz : eyes[1].xyz;
    vec3 off = pos - middle; // higher, not broader: they stay two
    float far = 1.0 - close_by(screen.z / length(eye.xyz - middle));
    return middle + off * (1.0 - 0.28 * far) + up.xyz * dot(off, up.xyz) * 0.7 * far;
}
// Her eye on its patch, x -1 at the nose .. 1, y -1 .. 1 up. x: how far inside the lids (above 0 in the eye), y: how
// far over the edge of the upper lid, z: how far under that of the lower one.
vec3 eye_lids(vec2 place, float open) {
    float x = (place.x - 0.5) / 0.40, y = 1.0 - 2.0 * place.y;
    float over = 0.42 * pow(max(1.0 - pow(abs(x - 0.10 * (1.0 - x * x)), 2.4), 0.0), 0.62) + 0.06 * x;
    float under = -0.36 * pow(max(1.0 - x * x, 0.0), 0.75) + 0.06 * x;
    over = mix(under + 0.02, over, open);
    float past = 0.8 * max(abs(x) - 1.0, 0.0);
    return vec3(min(over - y, y - under) - past, y - over + past, under - y + past);
}
float in_eye(vec2 place, float open) { return eye_lids(place, open).x; }
// The rim of lashes: heavy over the eye and drawn out at the outer corner, a thin line below.
float lashes(vec2 place, float open) {
    float x = (place.x - 0.5) / 0.40, y = 1.0 - 2.0 * place.y, soft = clamp(fwidth(place.y) * 2.0, 0.03, 0.4);
    vec3 lids = eye_lids(place, open);
    float heavy = mix(0.20, 0.36, smoothstep(-0.9, 0.6, x)) * smoothstep(-1.10, -0.7, x) * smoothstep(1.22, 0.95, x);
    float rim = smoothstep(soft, -soft, abs(lids.y - 0.5 * heavy) - 0.55 * heavy);
    float tail_ = smoothstep(soft, -soft, abs(y - 0.10 - 0.55 * (x - 0.90)) - 0.13 * smoothstep(1.24, 0.95, x)) * step(0.80, x) * step(x, 1.24);
    return max(rim, tail_);
}
float under_lid(vec2 place, float open) {
    float x = (place.x - 0.5) / 0.40;
    return smoothstep(0.10, 0.0, abs(eye_lids(place, open).z - 0.03)) * smoothstep(1.05, 0.5, abs(x)) * (0.35 + 0.4 * smoothstep(-0.2, 0.9, x));
}
// outside of all that the patch is not there: her skin is
bool is_off_eye(int stuff, vec2 place) { return stuff == EYE && in_eye(place, min(eyes[0].w, 1.0)) < 0.015 && lashes(place, min(eyes[0].w, 1.0)) < 0.5; }
// Her iris: how far from its middle, 1 at its edge
float iris_at(vec2 place) { return length(vec2((place.x - 0.5) * 2.0 / 0.370, (1.0 - 2.0 * place.y - 0.05) / 0.61)); }
// what they throw on hair and scarf close by
vec3 eye_light(vec3 pos, vec3 normal) {
    float sum = 0.0;
    for (int i = 0; i < 2; i++) {
        vec3 way = eyes[i].xyz - pos;
        float far2 = dot(way, way);
        sum += eyes[i].w * max(0.35 + 0.65 * dot(way, normal) / sqrt(far2 + 1e-6), 0.0) * exp(-far2 / 0.0003);
    }
    return EYE_LIGHT * sum;
}
// for things that lie so close to the cloth that it would swallow them
float nearer_m(int stuff) { return stuff == EYE ? 0.0060 : 0.0; }

// How open a place on the hakama is: dark in the depth of its pleats. The same pleats as PLEATS in
// hero_drape.c: five in front, two behind.
float pleat_open(float turn_deg) {
    float from_front = turn_deg > 180.0 ? turn_deg - 360.0 : turn_deg;
    float out_ = abs(from_front), t = -1.0;
    if (out_ < 12.0) return 1.0 - smoothstep(0.62, 1.0, out_ / 12.0);
    if (out_ < 60.0) t = fract((out_ - 12.0) / 24.0);
    if (out_ > 150.0) t = (180.0 - out_) / 30.0;
    if (t < 0.0) return 0.62;
    return t < 1.0 - PLEAT_STEEP ? t / (1.0 - PLEAT_STEEP) : (1.0 - t) / PLEAT_STEEP;
}
const float SEAM_AT = 10.0 / 43.0; // of the way down a sleeve: OVER_ROWS and HANG_ROWS in hero_sleeve.c
const float CLOTH_WIDE_M = 1.28;   // DRESS_CLOTH_WIDE_M in hero_dress.h
const int ROBE_PART = 2;           // the number of the robe's form
const int PALM_PART[2] = int[](27, 33); // and of her palms, which go on into the forearms
float fold_open(int stuff, vec2 place) {
    if (stuff == SLEEVE && place.y > 1.0) return 0.75; // the lining
    if (stuff != HAKAMA) return 1.0;
    if (place.y > 1.0) return 0.25;
    float open = pleat_open(place.x * 360.0); // dark valleys, a light ridge
    return mix(1.0, 0.20 + 1.0 * open * sqrt(open), smoothstep(0.02, 0.35, place.y));
}
// The wrapping of the hilt: bands that cross, and between them diamonds of white ray skin.
vec3 hilt_colour(vec2 place) {
    vec2 at = vec2(place.x * 4.0, place.y * 11.0);
    float cross_ = min(abs(fract(at.x + at.y) - 0.5), abs(fract(at.x - at.y) - 0.5));
    return linear(mix(vec3(214, 206, 190), STUFF[HILT], smoothstep(0.30, 0.20, cross_)));
}
// A bare face on an egg, its front at place.x 0.25: brows, eyes, a mouth.
vec3 folk_face(vec2 place, vec3 skin) {
    vec2 at = vec2(abs(place.x - 0.25), place.y);
    float eye = smoothstep(0.036, 0.022, abs(at.y - 0.50)) * smoothstep(0.024, 0.034, at.x) * smoothstep(0.106, 0.094, at.x);
    float brow = smoothstep(0.022, 0.012, abs(at.y - 0.40 - 0.15 * at.x)) * smoothstep(0.018, 0.028, at.x) * smoothstep(0.118, 0.106, at.x);
    float mouth = smoothstep(0.018, 0.009, abs(at.y - 0.71)) * smoothstep(0.050, 0.038, at.x);
    return skin * (1.0 - 0.96 * max(max(eye, 0.85 * brow), 0.7 * mouth));
}
// A robe crossed left over right: the bare chest between its collars, the edge of the upper side down to the hem,
// and over it her apron. place as in villager_mesh.h.
vec3 folk_robe(int stuff, vec2 place, vec3 cloth) {
    float turn = place.x * 6.2831853, left_m = -0.16 * cos(turn), front = sin(turn);
    if (place.y > 2.0) return place.y > 2.93 ? cloth * 0.5 : cloth;
    if (place.y < 1.0) { // 0.44 m from the neck to the belt
        if (stuff == FOLK_ASH) cloth = linear(vec3(130, 84, 54)); // his vest
        return front > 0.0 && abs(left_m) < 0.060 - 0.62 * (0.44 * place.y - 0.03) ? linear(FOLK_STUFF[0]) * 0.8 : cloth;
    }
    float down = place.y - 1.0;
    if (stuff == FOLK_OCHRE && front > 0.0 && abs(left_m) < 0.118 && down < 0.74)
        return linear(vec3(66, 82, 118)) * (down > 0.70 || abs(left_m) > 0.108 ? 0.4 : 1.0);
    if (front > 0.0) cloth *= mix(0.15, 1.0, smoothstep(0.002, 0.009, abs(left_m + 0.075)));
    return down > 0.95 ? cloth * 0.45 : cloth;
}
vec3 folk_foot(vec2 place, vec3 straw) {
    float turn = place.x * 6.2831853, out_ = abs(cos(turn));
    bool strap = abs(0.5 * out_ - (0.86 - place.y)) < 0.055 || abs(place.y - 0.24) < 0.04;
    return sin(turn) < 0.25 || strap ? straw * 0.6 : linear(FOLK_STUFF[0]) * 0.55;
}
vec3 folk_colour(int stuff, vec2 place) {
    vec3 colour = linear(FOLK_STUFF[clamp(stuff - FOLK, 0, 15)]);
    if (stuff == FOLK_FACE) return folk_face(place, colour);
    if (stuff >= FOLK_ASH && stuff <= FOLK_HEMP) return folk_robe(stuff, place, colour);
    if (stuff == FOLK_FOOT) return folk_foot(place, colour);
    if (stuff == FOLK_STRAW) // plaited in rounds
        colour *= mix(0.55, 1.0, smoothstep(0.05, 0.20, abs(fract(place.y * 5.0) - 0.5)));
    return colour;
}
vec3 stuff_colour(int stuff, vec2 place) {
    if (is_folk(stuff)) return folk_colour(stuff, place);
    vec3 colour = linear(STUFF[stuff]);
    if (stuff == HILT) colour = hilt_colour(place);
    if (stuff == SHEATH) colour *= 1.4;
    if (stuff == BLADE) colour = 0.10 * linear(STUFF[BLADE]) + 0.70 * bandit_paint(BANDIT_STEEL, place, vec3(0.0, 0.71 * place.y, 0.0)).rgb; // the same section and temper, polished
    if (stuff == HAKAMA && place.y > 0.955) colour = linear(vec3(196, 164, 92)); // a border
    if (stuff == SLEEVE && (place.y > 1.0 || place.y > 1.0 - 0.012 * smoothstep(0.14, 0.32, abs(place.x - 0.5)))) colour = linear(vec3(206, 22, 30)); // the lining, it looks out a little where the sleeve is open
    if (stuff == SLEEVE) colour *= 1.0 - 0.25 * smoothstep(0.0045 + fwidth(place.y), 0.0015, abs(place.y - SEAM_AT)); // the seam on her upper arm
    // the inner collar is red, the outer one of the cloth of the robe, with a seam along its edge
    if (stuff == COLLAR && place.x > 1.0)
        colour = linear(STUFF[SHIRT]) * (place.x > 1.85 ? 0.30 : 0.82);
    return colour;
}
// Her skin and her eyebrows, in metres from the middle of the skull: x to a side, y up.
vec3 face_colour(vec2 place) {
    vec2 at = vec2(abs(place.x - 0.5), 0.5 - place.y) * FACE_SQUARE_M;
    vec3 skin = linear(vec3(240, 196, 168));
    vec2 cheek = (at - vec2(0.046, -0.022)) / vec2(0.020, 0.014), lid = (at - vec2(0.031, 0.0125)) / vec2(0.018, 0.006);
    skin = mix(skin, linear(vec3(232, 150, 128)), 0.42 * exp(-dot(cheek, cheek)));
    skin = mix(skin, linear(vec3(188, 124, 108)), 0.50 * exp(-dot(lid, lid))); // over her eyes
    // from the nose out and up, thin at the end; at its beginning the hairs stand
    // the shade of the scarf on her cheek; UPPER_EDGE in hero_scarf.c
    float edge_y = -0.0125 - 0.0115 * smoothstep(0.004, 0.040, at.x);
    skin *= mix(vec3(0.62, 0.42, 0.40), vec3(1.0), smoothstep(0.0, 0.0085, at.y - edge_y));
    float t = (at.x - 0.0125) / 0.0430, middle = 0.0205 + 0.0125 * t - 0.0098 * t * t;
    float half_ = 0.0034 * smoothstep(-0.10, 0.18, t) * (1.0 - 0.80 * smoothstep(0.30, 1.02, t)), soft = clamp(fwidth(at.y), 0.0005, 0.004);
    float brow = smoothstep(soft, -soft, abs(at.y - middle) - half_) * step(0.0, 1.03 - t) * step(-0.1, t);
    // the bridge of her nose: a shade beside it, a light along it
    float beside = exp(-pow((at.x - 0.0105) / 0.0042, 2.0)) * smoothstep(-0.040, -0.004, at.y) * smoothstep(0.024, 0.010, at.y);
    skin *= mix(vec3(1.0), vec3(0.80, 0.66, 0.60), 0.75 * beside);
    skin *= 1.0 + 0.16 * exp(-pow(at.x / 0.0038, 2.0)) * smoothstep(0.020, 0.002, at.y);
    return mix(skin, linear(vec3(26, 20, 26)), 0.97 * brow);
}
// Her scarf, her hood and her collar: colour, and how much it gleams. inside: seen from within
vec4 armour_paint(int stuff, vec2 place, vec3 weave, bool inside) {
    if (is_bandit(stuff)) return bandit_paint(stuff, place, weave) * vec4(vec3(inside ? 0.12 : 1.0), 1.0);
    vec3 hood = linear(vec3(40, 40, 62));
    if (stuff == FACE || stuff == EYE) return vec4(face_colour(place), 0.0);
    if (stuff == HAT) { // sedge straw from the crown to the rim; glyph_for sews it down in rings
        float strand = place.x * 48.0 * max(exp2(floor(log2(max(weave.z, 0.02) / 0.82))), 0.125), one = unit(hash_at(ivec2(strand, 3), 71u));
        vec3 straw = mix(linear(vec3(134, 96, 50)), linear(vec3(226, 184, 114)), 0.15 + 0.75 * one * one);
        float rim_ = smoothstep(0.945, 0.955, place.y) * step(place.y, 1.0);
        straw = mix(straw, linear(vec3(96, 62, 34)), 0.80 * rim_);
        return vec4(straw * (place.y > 1.0 || inside ? 0.10 : 1.0), 0.10);
    }
    if (stuff == TABI) return vec4(linear(vec3(236, 236, 232)) * (inside ? 0.2 : 1.0), 0.0);
    if (stuff == SCARF) return vec4(linear(STUFF[SASH]) * (inside ? 0.25 : 0.92), 0.0);
    if (stuff == UNDER) { // NECK in hero_dress.c: from 0.606 m down to 0.330
        float up_m = 0.606 - 0.276 * place.y, left_m = 0.075 * sin(place.x * 6.2831853);
        float soft = clamp(fwidth(up_m), 0.0003, 0.002);
        // two white edges that cross, the left one over the right one
        float over_ = left_m - 0.80 * (up_m - 0.470), under_ = -left_m - 0.80 * (up_m - 0.470);
        float open_ = min(over_, under_); // above both of them the hood shows
        if (cos(place.x * 6.2831853) < 0.0) open_ = 0.505 - up_m;
        vec3 white = linear(vec3(232, 230, 224)) * mix(0.35, 1.0, smoothstep(0.0, 0.003, abs(over_)));
        return vec4(mix(hood, white, smoothstep(-soft, soft, min(max(open_, max(over_, under_) * step(up_m, 0.470)), 0.505 - up_m))), 0.0);
    }
    return vec4(hood, 0.0);
}

// HER SIGNS: a dark ground closes her outline and carries the folds, the signs on it carry the light.
const float LETTER_M = 0.064; // THE size of her letters at the usual distance, USUAL_M away: 9 px of 1080
const float USUAL_M = 24.0;
const float USUAL_PX_PER_M = 140.0; // there
// How many times larger an animal that far off is seen than there: a long lens brings it closer too
float closer_at(float far_m) { return screen.z / far_m * 1080.0 / min(screen.x, screen.y) / USUAL_PX_PER_M; }
bool is_robe(int stuff) { return stuff == SHIRT || stuff == SLEEVE || stuff == COLLAR; }
// a swimmer is seen through the water, less and less with the depth (her.glsl)
const float SEEN_DOWN_TO_M = 0.80;
// so far one sees along the way of the eye, as in the usual camera: who looks flat over the water sees nothing under it
// She goes into the glare of the sun: first a dark shape, then it goes out sign by sign among those of the glitter.
bool is_in_glare(vec2 px) {
    if (swimmer.w <= 0.0) return false;
    ivec2 cell = ivec2(floor(px / (vec2(8.0, 4.0) * screen.y / 1920.0)));
    return unit(hash_u(hash_at(cell, 71u) + uint(screen.w * 9.0))) < 1.02 * smoothstep(0.35, 1.0, swimmer.w);
}
// so far a part of her is under fresh water or the sea, metres; 0 or less: it is out of it
float her_depth(vec3 pos) {
    if (is_under_water(pos)) return fresh.x - pos.z;
    return pond.z <= 0.0 && height_at(pos.xy) < origin.w ? origin.w - pos.z : 0.0;
}
// The surface of the sea is drawn after her and would cover what is under it: that part of a swimmer is brought before
// it, metres nearer to the eye; a little of the true order is left, for her limbs hide each other.
float before_the_sea(vec3 pos) {
    if (swimmer.x == 0.0 || height_at(pos.xy) >= origin.w) return 0.0;
    float sunk = her_depth(pos);
    return sunk > 0.0 ? 0.96 * sunk / max(normalize(eye.xyz - pos).z, 0.15) + 0.08 : 0.0;
}
bool is_lost_under_water(vec3 pos) {
    if (swimmer.x == 0.0) return is_under_water(pos);
    return her_depth(pos) > SEEN_DOWN_TO_M * swimmer.x * clamp(1.5 * normalize(eye.xyz - pos).z, 0.0, 1.0);
}
bool is_skin(int stuff) { return stuff == SKIN || stuff == FACE || stuff == EYE || stuff == BANDIT || stuff == BANDIT_FACE || stuff == FOLK || stuff == FOLK_FACE; }
bool is_steel(int stuff) { return stuff == BLADE; } // hers: it alone may glare
bool is_smooth(int stuff) { return is_skin(stuff) || stuff == BLADE || stuff == BANDIT_STEEL || stuff == BANDIT_LACQUER || stuff == BANDIT_MASK || stuff == BANDIT_LINING; }
bool is_cloth(int stuff) { return stuff == SHIRT || stuff == SLEEVE || stuff == COLLAR || stuff == HAKAMA || stuff == UNDER || stuff == LEGGINGS || is_folk_cloth(stuff); }
bool holds_snow(int stuff, vec3 pos) { // what flies in the wind or is polished holds none
    return snow.w > 0.0 && pos.z > her.z + 0.95 && length(pos.xy - her.xy) < 0.27 && (is_robe(stuff) || stuff == HAIR || stuff == SCARF || stuff == HAT || stuff == HOOD);
}
float finer_of(int stuff) { return is_skin(stuff) ? 0.62 : is_folk(stuff) ? 0.75 : is_robe(stuff) ? 0.85 : stuff == BLADE ? 1.3 : is_bandit(stuff) ? (stuff == BANDIT_STEEL || stuff == BANDIT_GRIP ? 0.40 : 0.55) : stuff == SCARF || stuff == HAIR || stuff == TAIL ? 0.75 : stuff == HAT ? 0.58 : stuff == TABI || stuff == SHOE ? 0.60 : 1.0; }
float ground_of(int stuff, float light) {
    if (is_skin(stuff)) return 0.11;
    if (stuff == HAIR || stuff == TAIL || stuff == BANDIT_HAIR) return 0.25;
    if (is_robe(stuff)) return mix(0.12, 0.34, smoothstep(0.15, 0.95, light)); // close silk: its folds are seen between the signs
    if (stuff == BLADE) return 0.22;
    if (stuff == BANDIT_STEEL || stuff == BANDIT_LACQUER || stuff == BANDIT_MASK) return 0.80;
    if (is_folk(stuff) || is_bandit(stuff)) return mix(0.22, 0.52, smoothstep(0.15, 0.80, light)); // closed cloth: its folds are seen between the signs
    if (stuff == TABI) return mix(0.22, 0.42, smoothstep(0.15, 0.85, light));
    if (stuff == HAT) return 0.20;
    return mix(0.15, stuff == SCARF ? 0.28 : 0.24, smoothstep(0.25, 0.95, light));
}
float ink_of(int stuff, float light) { return stuff == TABI ? mix(1.0, 2.2, light) : is_robe(stuff) ? mix(1.10, 2.90, smoothstep(0.10, 0.85, light)) : is_skin(stuff) ? 2.2 : stuff == BLADE ? 2.6 : stuff == BANDIT_STEEL || stuff == BANDIT_HAIR ? 1.4 : is_folk(stuff) || is_bandit(stuff) ? mix(1.2, 2.6, smoothstep(0.12, 0.50, light)) : stuff == HAIR || stuff == TAIL ? 4.0 : stuff == SCARF || stuff == SASH ? mix(1.2, 2.5, smoothstep(0.12, 0.80, light)) : stuff == HAT ? mix(1.0, 2.4, smoothstep(0.20, 1.0, light)) : mix(1.2, 4.6, smoothstep(0.12, 0.80, light)); }
// Letters of a row: by how long it is, in powers of two, so that the columns go on where the form gets narrow.
bool is_woven(vec3 weave) { return abs(weave.z - CLOTH_WIDE_M) < 1e-3; }
float cols_of(vec3 weave, float tall_m) { return is_woven(weave) ? CLOTH_WIDE_M / (0.50 * tall_m) : exp2(max(floor(log2(max(weave.z, 1e-3) / (0.48 * tall_m)) + 0.5), 0.0)); }
// Each column starts somewhere else: rows in step would read as knitting. part < 0: in step, for the rings of the hat.
vec2 letters_at(vec3 weave, int part, float cols, float tall_m) {
    float across = clamp(weave.x, 0.0, 1.0) * cols;
    if (is_woven(weave)) return vec2(across, weave.y / tall_m + 0.5 * floor(across)); // woven
    return vec2(across, weave.y / tall_m + (part < 0 ? 0.0 : unit(hash_u(uint(across) + uint(part) * 977u))));
}
// Robe and sleeves are one silk: they count their threads together (hero_dress_cloth in hero_dress.c), so its signs go
// on from her breast over her shoulder into the sleeve. Twill, and in it lozenges woven the other way: they show by the lean of the signs alone.
bool is_silk(int stuff) { return stuff == SHIRT || stuff == SLEEVE; }
const int CLOTH_OF_MEN = 256; // and above: no man is taken for her
int cloth_of(int stuff, int part) { return stuff == SLEEVE ? ROBE_PART : is_bandit(stuff) ? CLOTH_OF_MEN + part : part; }
float silk_sign(vec2 cloth_m) {
    vec2 at = abs(fract(cloth_m / vec2(0.090, 0.140)) - 0.5), next = 0.5 - at;
    return min(at.x + at.y, next.x + next.y) < 0.27 ? 60.0 : 15.0; // \ or /
}
// bold: 0 thin .. 1 heavy; light makes a letter heavier, not another one
float glyph_ink(float glyph, vec2 at, vec2 dx, vec2 dy, float bold) {
    float ink = 0.0; // four looks into the pixel at a sharper picture of the letter: crisp, and it does not dance
    for (int i = 0; i < 4; i++) {
        vec2 off = vec2(i & 1, i >> 1) * 0.5 - 0.25;
        vec2 in_cell = clamp(at + dx * off.x + dy * off.y, 0.0, 1.0);
        ink += smoothstep(mix(0.34, 0.04, bold), mix(0.62, 0.30, bold), textureGrad(uGlyphs, vec3(in_cell, glyph), dx * 0.35, dy * 0.35).r);
    }
    return ink * 0.25;
}
// Every third row round the hat is the thread that holds its straw.
bool is_hat_ring(vec2 cell) { return int(cell.y) % 3 == 2; }
// Which sign stands in a cell: by its place in the cloth and nothing else, so that it stays the same letter while she
// moves and the light goes over it. What falls has signs that fall with it: rows of x and = read as knitting.
float glyph_for(int stuff, vec2 cell, int part) {
    if (stuff == HAT) return is_hat_ring(cell) ? 29.0 : (int(cell.x) + int(cell.y) & 1) == 0 ? 15.0 : 60.0; // = and / backslash: plaited
    if (stuff == BLADE) return one_of(FOUR(15, 92, 60, 1), hash_at(ivec2(cell), 77u)); // / | backslash !
    if (is_robe(stuff) || is_bandit_cloth(stuff)) return (int(cell.x) + int(cell.y) & 3) < 2 ? 15.0 : 60.0; // the plait: strokes that lean one way and the other
    uint seed = hash_at(ivec2(cell) + ivec2(0, part * 512), 77u);
    const float FALLING[8] = float[](15.0, 60.0, 1.0, 8.0, 9.0, 73.0, 17.0, 92.0); // / \ ! ( ) i 1 |
    const float SMOOTH[8] = float[](13.0, 29.0, 26.0, 13.0, 29.0, 94.0, 11.0, 13.0); // - = : - = ~ + -
    const float ROUGH[8] = float[](88.0, 11.0, 29.0, 3.0, 5.0, 10.0, 40.0, 79.0); // x + = # % * H o
    // wool is twilled, the sash and the straw of the soles go round and round
    if (stuff == SCARF) return (int(cell.x) + int(cell.y) & 7) == 0 ? 8.0 : 15.0; // ( /
    if (stuff == SASH || stuff == SHOE || stuff == TABI) return (seed & 3u) == 0u ? 13.0 : 29.0; // - =
    if (is_cloth(stuff) || stuff == HAIR || stuff == TAIL || stuff == BANDIT_STEEL || stuff == BANDIT_HAIR || stuff == FOLK_HAIR || stuff == FOLK_WHITE_HAIR) return FALLING[seed & 7u];
    if (is_skin(stuff)) return one_of(FOUR(29, 11, 94, 88), seed); // = + ~ x
    return is_smooth(stuff) || stuff == HOOD || stuff == FOLK_WOOD ? SMOOTH[seed & 7u] : ROUGH[seed & 7u];
}
