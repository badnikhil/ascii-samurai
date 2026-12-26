// The house she is in, laid open: its roof goes up like a lid, the two walls before the eye sink into the ground. look_house.c says how far.
// For the picture alone: light and shadow know the whole house, and what has moved keeps the light of its own place.
uniform vec4 uHouse;      // its walls: west, south, east, north, from the origin
uniform vec4 uHouseMoves; // height of its ground; so far up is its roof, so far down its south and its west wall
const float ROOF_GONE_M = 8.9, DOOR_TOP_M = 2.25; // out of the picture; and as in lane_house.h
bool is_open_house() { return uHouseMoves.y > 0.0; }
bool is_in_open_room(vec2 at) { return is_open_house() && at.x > uHouse.x + 0.13 && at.y > uHouse.y + 0.13 && at.x < uHouse.z - 0.05 && at.y < uHouse.w - 0.05; }
// what of the light of the sky comes to a place: in the room hardly any
float under_sky(vec3 pos) { return is_in_open_room(pos.xy) ? 0.30 : 1.0; }
const float BOUNCED = 0.22; // of the fire, by eye
// Does it hang in the air between the eye and the room? Then it is on the roof that is not drawn.
bool is_before_room(vec3 pos) {
    if (!is_open_house()) return false;
    vec3 way = pos - eye.xyz;
    vec3 south = eye.xyz + way * (uHouse.y - eye.y) / max(way.y, 1e-3);
    if (pos.y < uHouse.y && south.z < uHouseMoves.x + DOOR_TOP_M - uHouseMoves.z) return false; // before the paper
    vec3 floor_ = eye.xyz + way * (uHouseMoves.x + 0.45 - eye.z) / min(way.z, -1e-3);
    vec3 north = eye.xyz + way * (uHouse.w - 0.1 - eye.y) / max(way.y, 1e-3), east = eye.xyz + way * (uHouse.z - 0.1 - eye.x) / max(way.x, 1e-3);
    vec2 up = uHouseMoves.x + vec2(0.45, 3.0);
    return is_in_open_room(floor_.xy) || is_in_open_room(vec2(north.x, uHouse.w - 0.2)) && north.z > up.x && north.z < up.y
        || is_in_open_room(vec2(uHouse.z - 0.2, east.y)) && east.z > up.x && east.z < up.y;
}
// So far up a part of the house has gone. Each of its boxes ends at these heights (lane_house.c), so none is torn.
float house_moves(vec3 pos, uint lamp) {
    if (!is_open_house() || uMirror > 0.0) return 0.0;
    vec3 at = pos - vec3(uHouse.xy, uHouseMoves.x);
    vec2 size = uHouse.zw - uHouse.xy;
    if (at.x < -0.6 || at.x > size.x + 0.6 || at.y < -1.05 || at.y > size.y + 0.8) return 0.0;
    float hook = lamp > 0u ? lamp_state[lamp - 1u].z - uHouseMoves.x : 0.0;
    if (hook > 2.5 && hook < 4.0) return uHouseMoves.y; // a lantern goes with the eaves
    float roof_from = at.y < -0.738 ? 1e3 : at.y < -0.06 ? 2.8 : at.y < 0.09 ? DOOR_TOP_M + 0.01 : at.y < size.y + 0.06 ? 3.07 : 2.8;
    if (at.z > roof_from) return uHouseMoves.y;
    if (at.y < 0.09 && at.z > 0.48 && at.x > -0.07 && at.x < size.x + 0.07) return -uHouseMoves.z;
    if (at.x > -0.06 && at.x < 0.07 && at.y > 0.09 && abs(at.z - 0.45) > 0.03) return -uHouseMoves.w;
    return 0.0;
}
