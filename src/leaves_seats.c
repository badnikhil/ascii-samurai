#include <math.h>

#include "hero_body.h"
#include "hero_hat.h"
#include "leaves_parts.h"

#define ON_HEAD_MAX 3
#define HAIR_M 0.115f      /* over the middle of the skull */
#define HAIR_WIDE_M 0.09f
#define SHOULDER_M 0.075f  /* cloth over the joint */
#define SHOULDER_WIDE_M 0.08f
#define NEAR_M 0.06f       /* a leaf this near to it has come down on it */
#define STILL_MPS 0.5f
#define DRAWS_FROM_M 0.9f  /* above her, while she stands: her own lee, where the air is slow and */
#define DRAWS_MPS 1.8f     /* what falls comes down on her. By eye: hardly any would */
#define REACH_M 1.5f
#define LOSES_PER_MPS 0.012f
#define BLOWN_OFF_MPS 8.0f

static float seat_down_m(const LeafSeats *seats, int32_t nth, float out_m);

LeafSeats leaf_seats_on_her(const Sim *sim) {
    const BodyPose pose = body_pose_at(&sim->gait.body, 1);
    const FormFrame skull = { pose.joint[JOINT_HEAD], pose.axes[TURNS_WITH_HEAD], { 0, 0, 0 } };
    LeafSeats seats = { .has_hat = sim->hero_has_hat };
    const FormFrame head = seats.has_hat ? hero_hat_frame(&skull, &sim->sit, 0) : skull;
    const float high_m = seats.has_hat ? HAT_APEX_M : HAIR_M;
    seats.all[SEAT_HEAD] = (LeafSeat){ head, form_frame_point(&head, (Vec3){ 0, 0, high_m }),
                                       seats.has_hat ? 0.9f * HAT_RADIUS_M : HAIR_WIDE_M, 0,
                                       ON_HEAD_MAX };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const FormFrame frame = { pose.joint[joint_of(JOINT_SHOULDER, (Side)side)],
                                  pose.axes[TURNS_WITH_CHEST],
                                  { 0, 0, 0 } };
        seats.all[SEAT_SHOULDERS + side] =
            (LeafSeat){ frame, form_frame_point(&frame, (Vec3){ 0, 0, SHOULDER_M }),
                        SHOULDER_WIDE_M, 0, 1 };
    }
    const float mps = vec3_len(sim->world.ents[sim->hero_entity].vel);
    const Vec2 wind = wind_at_ref(&sim->wind, skull.at.x, skull.at.y);
    seats.loses = LOSES_PER_MPS * (fmaxf(mps - STILL_MPS, 0) +
                                   fmaxf(vec2_len(wind) - BLOWN_OFF_MPS, 0) +
                                   0.5f * fmaxf(sim->sword.sweep.tip_mps - 2, 0));
    return seats;
}

void leaf_takes_seat(Leaf *leaf, LeafSeats *seats) {
    if (seats->loses > 0 || leaf->mark.along[3] != 0) {
        return;
    }
    const Vec3 head = vec3_sub(leaf->at, seats->all[SEAT_HEAD].top);
    if (vec3_dot(head, head) > REACH_M * REACH_M) { /* PERF: nearly all of them */
        return;
    }
    for (int32_t i = 0; i < LEAF_SEATS; i++) {
        LeafSeat *seat = &seats->all[i];
        const Vec3 up = seat->frame.axes.up, off = vec3_sub(leaf->at, seat->top);
        const float over_m = vec3_dot(off, up);
        const Vec3 out = vec3_sub(off, vec3_scale(up, over_m));
        const float out_m = vec3_len(out);
        if (seat->taken == seat->most || out_m > DRAWS_FROM_M || over_m > DRAWS_FROM_M) {
            continue;
        }
        if (over_m > 0 && out_m > 0.3f * seat->wide_m) {
            const float draws = 0.2f * DRAWS_MPS / (out_m * (1 + 3 * over_m));
            leaf->vel_mps = vec3_sub(leaf->vel_mps, vec3_scale(out, draws));
        }
        const float into_m = -over_m - seat_down_m(seats, i, out_m);
        if (out_m > seat->wide_m || into_m < -0.01f || into_m > NEAR_M) {
            continue;
        }
        const BodyAxes *axes = &seat->frame.axes;
        const Vec3 on = vec3_add(leaf->at, vec3_scale(up, into_m + 0.008f));
        const Vec3 from = vec3_sub(on, seat->frame.at);
        leaf->on_seat_m =
            (Vec3){ vec3_dot(from, axes->fwd), vec3_dot(from, axes->left), vec3_dot(from, up) };
        leaf->rests = vec3_norm(vec3_add(up, vec3_scale(out, 0.6f / fmaxf(out_m, 0.02f))));
        leaf->state = LEAF_ON_HER;
        leaf->seat = i;
        leaf->at = on;
        leaf->free = 0;
        seat->taken++;
        return;
    }
}

void leaf_rides(Leaves *leaves, Leaf *leaf, LeafSeats *seats) {
    LeafSeat *seat = &seats->all[leaf->seat];
    seat->taken++;
    if (seats->loses > 0 && leaf_chance(leaves) < seats->loses) {
        leaf->state = LEAF_FALLS;
        leaf->is_fresh = false;
        leaf->rests_m = -INFINITY;
        return;
    }
    leaf->at = vec3_add(seat->frame.at, body_axes_vector(&seat->frame.axes, leaf->on_seat_m));
}

/* how far its surface is under its top, so far from the middle */
static float seat_down_m(const LeafSeats *seats, int32_t nth, float out_m) {
    if (nth == SEAT_HEAD && seats->has_hat) {
        return hero_hat_down_m(fminf(out_m, HAT_RADIUS_M));
    }
    return 4 * out_m * out_m;
}
