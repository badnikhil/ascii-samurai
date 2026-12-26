// The house she is in, laid open: look_house.h says where. For the picture alone; light and shadow know the whole house.
uniform vec4 uCutIn, uCutOut, uCutRoom;
bool is_open_house() { return uCutIn.w != 0.0; }
// what of the light of the sky comes to a place: in the room hardly any
float under_sky(vec3 pos) { return is_open_house() && pos.x > uCutIn.x && pos.y > uCutIn.y && pos.x < uCutRoom.x + 0.05 && pos.y < uCutRoom.y + 0.05 ? 0.30 : 1.0; }
const float BOUNCED = 0.22; // of the fire, by eye
// Does it hang in the air between the eye and the room, or in the room itself? Then it is on the roof that is not drawn.
bool is_before_room(vec3 pos) {
    if (!is_open_house()) return false;
    vec3 way = pos - eye.xyz, floor_ = eye.xyz + way * (uCutRoom.z - eye.z) / min(way.z, -1e-3);
    vec3 north = eye.xyz + way * (uCutRoom.y - eye.y) / max(way.y, 1e-3), east = eye.xyz + way * (uCutRoom.x - eye.x) / max(way.x, 1e-3);
    vec2 low = uCutIn.xy;
    bool on_floor = floor_.x > low.x && floor_.x < uCutRoom.x && floor_.y > low.y && floor_.y < uCutRoom.y;
    bool on_north = north.x > low.x && north.x < uCutRoom.x && north.z > uCutRoom.z && north.z < uCutOut.w;
    bool on_east = east.y > low.y && east.y < uCutRoom.y && east.z > uCutRoom.z && east.z < uCutOut.w;
    return on_floor || on_north || on_east;
}
// What hangs from the eaves goes with them, whole: cut through, a lantern was a dull disc in the air. (The hook of a door is out of sight.)
vec3 hung(vec3 pos, uint lamp) { return lamp > 0u && lamp_state[lamp - 1u].z < uCutOut.w + 1.0 ? vec3(pos.xy, max(pos.z, lamp_state[lamp - 1u].z)) : pos; }
bool is_cut_away(vec3 pos) {
    if (pos.z < uCutIn.w || uMirror > 0.0) return false;
    if (pos.x < uCutOut.x || pos.x > uCutIn.z || pos.y < uCutOut.y || pos.y > uCutOut.z) return false;
    return pos.x < uCutIn.x || pos.y < uCutIn.y || pos.z > uCutOut.w;
}
