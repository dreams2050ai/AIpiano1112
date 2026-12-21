/**
 * @file tuya_main.c
 * @brief AIpiano1112 pixel-piano entry.
 * @version 1.0.3
 * @date 2026-11-14
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */
#include "tuya_cloud_types.h"
#include "tal_api.h"
#include "tkl_output.h"
#include "board_com_api.h"
#include "tdl_button_manage.h"
#include "ble_midi_in.h"
#include "app_piano.h"
#include <string.h>

static TDL_BUTTON_HANDLE g_button_ok_handle = NULL;
static TDL_BUTTON_HANDLE g_button_a_handle = NULL;
static TDL_BUTTON_HANDLE g_button_b_handle = NULL;

static void button_ok_cb(char *name, TDL_BUTTON_TOUCH_EVENT_E event, void *argc)
{
    (void)name;
    (void)argc;

    if (event == TDL_BUTTON_PRESS_SINGLE_CLICK) {
        app_piano_button_ok();
    } else if (event == TDL_BUTTON_LONG_PRESS_START) {
        if (ble_midi_is_connected() == TRUE) {
            app_piano_disconnect();
        }
    }
}

static void button_a_cb(char *name, TDL_BUTTON_TOUCH_EVENT_E event, void *argc)
{
    (void)name;
    (void)argc;

    if (event == TDL_BUTTON_PRESS_SINGLE_CLICK) {
        app_piano_button_a();
    }
}

static void button_b_cb(char *name, TDL_BUTTON_TOUCH_EVENT_E event, void *argc)
{
    (void)name;
    (void)argc;

    if (event == TDL_BUTTON_PRESS_SINGLE_CLICK) {
        app_piano_button_b();
    }
}

static void init_buttons(void)
{
    OPERATE_RET rt = OPRT_OK;
    TDL_BUTTON_CFG_T button_cfg = {
        .long_start_valid_time = 2000,
        .long_keep_timer = 500,
        .button_debounce_time = 50,
        .button_repeat_valid_count = 2,
        .button_repeat_valid_time = 500,
    };

    rt = tdl_button_create(BUTTON_NAME, &button_cfg, &g_button_ok_handle);
    if (OPRT_OK == rt) {
        (void)tdl_button_event_register(g_button_ok_handle, TDL_BUTTON_PRESS_SINGLE_CLICK, button_ok_cb);
        (void)tdl_button_event_register(g_button_ok_handle, TDL_BUTTON_LONG_PRESS_START, button_ok_cb);
        PR_NOTICE("OK button initialized");
    } else {
        PR_ERR("Failed to create OK button: %d", rt);
    }

    rt = tdl_button_create(BUTTON_NAME_2, &button_cfg, &g_button_a_handle);
    if (OPRT_OK == rt) {
        (void)tdl_button_event_register(g_button_a_handle, TDL_BUTTON_PRESS_SINGLE_CLICK, button_a_cb);
        PR_NOTICE("A button initialized");
    } else {
        PR_ERR("Failed to create A button: %d", rt);
    }

    rt = tdl_button_create(BUTTON_NAME_3, &button_cfg, &g_button_b_handle);
    if (OPRT_OK == rt) {
        (void)tdl_button_event_register(g_button_b_handle, TDL_BUTTON_PRESS_SINGLE_CLICK, button_b_cb);
        PR_NOTICE("B button initialized");
    } else {
        PR_ERR("Failed to create B button: %d", rt);
    }
}

static void user_main(void)
{
    OPERATE_RET rt = OPRT_OK;

    tal_log_init(TAL_LOG_LEVEL_DEBUG, 1024, (TAL_LOG_OUTPUT_CB)tkl_log_output);

    PR_NOTICE("==========================================");
    PR_NOTICE("AIpiano1112 Pixel Piano");
    PR_NOTICE("Project name:  %s", PROJECT_NAME);
    PR_NOTICE("App version:   %s", PROJECT_VERSION);
    PR_NOTICE("Platform board:%s", PLATFORM_BOARD);
    PR_NOTICE("==========================================");

    rt = board_register_hardware();
    if (OPRT_OK != rt) {
        PR_ERR("board_register_hardware failed: %d", rt);
        return;
    }

    app_piano_init();
    init_buttons();
    app_piano_run();
}

#if OPERATING_SYSTEM == SYSTEM_LINUX
void main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    user_main();
}
#else

static THREAD_HANDLE ty_app_thread = NULL;

static void tuya_app_thread(void *arg)
{
    (void)arg;
    user_main();

    tal_thread_delete(ty_app_thread);
    ty_app_thread = NULL;
}

void tuya_app_main(void)
{
    THREAD_CFG_T thrd_param = {0};

    thrd_param.stackDepth = 1024 * 4;
    thrd_param.priority = THREAD_PRIO_1;
    thrd_param.thrdname = "tuya_app_main";
    (void)tal_thread_create_and_start(&ty_app_thread, NULL, NULL, tuya_app_thread, NULL, &thrd_param);
}
#endif
