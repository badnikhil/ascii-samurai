#include "selftest.h"

#include <stdio.h>

int selftest_run(const Settings *s) {
    int32_t failures = test_core_run() + test_world_run() + test_view_run(s) + test_gl_run() +
                       test_input_run() + test_hud_run() + test_settings_run() +
                       test_settings_file_run() + test_settings_menu_run() + test_menu_run();
    if (failures) {
        printf("%d check(s) failed\n", failures);
        return 1;
    }
    puts("test ok");
    return 0;
}
