#include <math.h>
#include <stdio.h>
#include <string.h>

#include "check.h"

#include "input.h"
#include "input_fixture.h"

TEST(every_action_has_its_own_name) {
    bool named = true;
    for (int32_t action = 0; action < ACT_COUNT; action++) {
        const char *name = input_action_name((Action)action);
        named = named && name && name[0] && input_action_from_name(name) == (Action)action;
    }
    CHECK(named);
    CHECK(input_action_from_name("nosuchaction") == ACT_COUNT);
}

TEST(default_keys) {
    InputConfig config;
    input_config_defaults(&config);
    const uint8_t *of = config.action_of_key;
    CHECK_INT(of[KEY_D], ACT_MOVE_EAST);
    CHECK_INT(of[KEY_A], ACT_MOVE_WEST);
    CHECK_INT(of[KEY_W], ACT_MOVE_NORTH);
    CHECK_INT(of[KEY_S], ACT_MOVE_SOUTH);
    CHECK_INT(of[KEY_RIGHT], ACT_MOVE_EAST);
    CHECK_INT(of[KEY_UP], ACT_MOVE_NORTH);
    CHECK_INT(of[KEY_SPACE], ACT_JUMP);
    CHECK_INT(of[KEY_J], ACT_ATTACK);
    CHECK_INT(of[KEY_K], ACT_SHEATHE);
    CHECK_INT(of[KEY_E], ACT_INTERACT);
    CHECK_INT(of[KEY_F], ACT_THROW);
    CHECK_INT(of[KEY_C], ACT_CROUCH);
    CHECK_INT(of[KEY_X], ACT_SIT);
    CHECK_INT(of[KEY_ESCAPE], ACT_PAUSE);
    CHECK_INT(of[KEY_PAD_START], ACT_PAUSE);
    CHECK_INT(of[KEY_TAB], ACT_COUNT);
    CHECK_INT(of[KEY_LSHIFT], ACT_RUN);
    CHECK_INT(of[KEY_RSHIFT], ACT_RUN);
    CHECK_INT(of[KEY_H], ACT_COUNT);
    CHECK_INT(of[KEY_NONE], ACT_COUNT);
}

TEST(every_key_name_reads_back) {
    static const struct {
        Key key;
        const char *name;
    } KEYS[] = {
#define KEY(id, name) { KEY_##id, name },
        INPUT_KEYS(KEY)
#undef KEY
    };
    bool reads_back = true;
    for (size_t i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++) {
        InputConfig parsed, only_this_key;
        memset(&only_this_key, 0, sizeof only_this_key);
        memset(only_this_key.action_of_key, ACT_COUNT, sizeof only_this_key.action_of_key);
        parsed = only_this_key;
        only_this_key.action_of_key[KEYS[i].key] = ACT_JUMP;
        reads_back =
            reads_back && input_config_parse(&parsed, "key_jump", KEYS[i].name) &&
            !memcmp(parsed.action_of_key, only_this_key.action_of_key, sizeof parsed.action_of_key);
    }
    CHECK(sizeof KEYS / sizeof KEYS[0] == KEY_COUNT - 1);
    CHECK(reads_back);
}

TEST(rebinding_replaces_and_takes_keys) {
    InputConfig config;
    input_config_defaults(&config);
    const uint8_t *of = config.action_of_key;
    CHECK(input_config_parse(&config, "key_jump", "j,pad_b"));
    CHECK_INT(of[KEY_J], ACT_JUMP);
    CHECK_INT(of[KEY_PAD_B], ACT_JUMP);
    CHECK_INT(of[KEY_SPACE], ACT_COUNT);
    CHECK_INT(of[KEY_PAD_A], ACT_COUNT);
    CHECK_INT(of[KEY_PAD_X], ACT_ATTACK); /* attack lost J and kept its other key */
    CHECK(input_config_parse(&config, "key_sit", "none"));
    CHECK_INT(of[KEY_X], ACT_COUNT);
    CHECK_INT(of[KEY_PAD_LSTICK], ACT_COUNT);
}

TEST(bad_binding_is_rejected) {
    InputConfig config, untouched;
    input_config_defaults(&config);
    untouched = config;
    CHECK(!input_config_parse(&config, "key_fly", "f"));
    CHECK(!input_config_parse(&config, "jump", "f"));
    CHECK(!input_config_parse(&config, "key_jump", "hyperspace"));
    CHECK(!input_config_parse(&config, "key_jump", ""));
    CHECK(!input_config_parse(&config, "key_jump", "j,"));
    CHECK(!input_config_parse(&config, "key_jump", ",j"));
    CHECK(!input_config_parse(&config, "key_jump", "J"));
    CHECK(!input_config_parse(&config, "key_jump", "j,hyperspace"));
    CHECK(!memcmp(&config, &untouched, sizeof config));
}

TEST(bad_key_list_puts_the_default_keys_back) {
    InputConfig config;
    input_config_defaults(&config);
    const uint8_t *of = config.action_of_key;
    CHECK(input_config_parse(&config, "key_jump", "j"));
    CHECK(!input_config_parse(&config, "key_jump", "u,hyperspace"));
    CHECK_INT(of[KEY_SPACE], ACT_JUMP);
    CHECK_INT(of[KEY_PAD_A], ACT_JUMP);
    CHECK_INT(of[KEY_J], ACT_COUNT);
    CHECK_INT(of[KEY_U], ACT_COUNT);
    CHECK_INT(of[KEY_W], ACT_MOVE_NORTH);
    CHECK(input_config_parse(&config, "key_attack", "space"));
    CHECK(!input_config_parse(&config, "key_fly", "space"));
    CHECK_INT(of[KEY_SPACE], ACT_ATTACK);
}
