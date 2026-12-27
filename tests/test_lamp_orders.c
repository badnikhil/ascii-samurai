/* Lamps that are lit or put out on command. */
#include "lamp_orders.h"

#include "check.h"
#include "fnv.h"

#define HERE { 3, 4 }
#define FAR_S 5.0

static LampOrders orders;

TEST(a_lamp_nobody_touched_keeps_its_own_hours) {
    orders = (LampOrders){ 0 };
    CHECK(lamp_orders_light(&orders, (Vec2){ 9, 4 }, 0));
    CHECK_NEAR(lamp_orders_lit(&orders, (Vec2)HERE, FAR_S, 0.3f), 0.3f, 0);
    CHECK_NEAR(lamp_orders_lit(&orders, (Vec2){ 9.05f, 4 }, FAR_S, 0), 1, 1e-4);
}

TEST(a_lamp_that_is_lit_flares_and_settles) {
    orders = (LampOrders){ 0 };
    CHECK(lamp_orders_light(&orders, (Vec2)HERE, 10));
    CHECK_NEAR(lamp_orders_lit(&orders, (Vec2)HERE, 10, 0), 0, 0);
    CHECK(lamp_orders_lit(&orders, (Vec2)HERE, 10.12, 0) > 1.4f);
    CHECK_NEAR(lamp_orders_lit(&orders, (Vec2)HERE, 14, 0), 1, 1e-3);
}

TEST(a_lamp_that_is_put_out_leaps_and_dies) {
    orders = (LampOrders){ 0 };
    CHECK(lamp_orders_put_out(&orders, (Vec2)HERE, 10));
    CHECK_NEAR(lamp_orders_lit(&orders, (Vec2)HERE, 10, 1), 1, 1e-6);
    CHECK(lamp_orders_lit(&orders, (Vec2)HERE, 10.035, 1) > 1.3f);
    CHECK_NEAR(lamp_orders_lit(&orders, (Vec2)HERE, 11, 1), 0, 1e-3);
    CHECK_NEAR(lamp_orders_lit(&orders, (Vec2)HERE, 10.035, 0), 0, 0); /* it was out already */
}

TEST(a_wick_glows_before_it_is_lit_and_the_flame_begins_there) {
    orders = (LampOrders){ 0 };
    CHECK(lamp_orders_put_out(&orders, (Vec2)HERE, 0));
    lamp_orders_warm(&orders, (Vec2)HERE, 1);
    const float glow = lamp_orders_lit(&orders, (Vec2)HERE, 5, 0);
    CHECK(glow > 0.1f && glow < 0.5f);
    CHECK(lamp_orders_light(&orders, (Vec2)HERE, 5));
    CHECK_NEAR(lamp_orders_lit(&orders, (Vec2)HERE, 5, 0), glow, 1e-6);
    CHECK(lamp_orders_put_out(&orders, (Vec2)HERE, 9));
    lamp_orders_warm(&orders, (Vec2)HERE, 0);
    CHECK_NEAR(lamp_orders_lit(&orders, (Vec2)HERE, 11, 0), 0, 1e-3);
}

TEST(the_same_order_again_changes_nothing_and_another_one_follows_the_last) {
    orders = (LampOrders){ 0 };
    CHECK(lamp_orders_light(&orders, (Vec2)HERE, 10));
    const uint32_t once = lamp_orders_hash(FNV1A_OFFSET_BASIS, &orders);
    CHECK(lamp_orders_light(&orders, (Vec2)HERE, 20));
    CHECK(lamp_orders_hash(FNV1A_OFFSET_BASIS, &orders) == once);
    CHECK_NEAR(lamp_orders_lit(&orders, (Vec2)HERE, 20.1, 0), 1, 1e-3);
    CHECK(lamp_orders_put_out(&orders, (Vec2)HERE, 30));
    CHECK_NEAR(lamp_orders_lit(&orders, (Vec2)HERE, 30, 0), 1, 1e-6); /* not its own 0 */
    CHECK_INT(orders.count, 1);
    CHECK(lamp_orders_hash(FNV1A_OFFSET_BASIS, &orders) != once);
}

TEST(a_full_list_says_so_and_none_leaves_the_hash_alone) {
    orders = (LampOrders){ 0 };
    CHECK(lamp_orders_hash(7, &orders) == 7);
    for (int32_t i = 0; i < LAMP_ORDERS_MAX; i++) {
        CHECK(lamp_orders_light(&orders, (Vec2){ (float)i, 0 }, 0));
    }
    CHECK(!lamp_orders_light(&orders, (Vec2)HERE, 0));
    CHECK(lamp_orders_put_out(&orders, (Vec2){ 7, 0 }, 0)); /* a lamp it knows */
    lamp_orders_forget(&orders);
    CHECK_INT(orders.count, 0);
}
