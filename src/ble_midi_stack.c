/**
 * @file ble_midi_stack.c
 * @brief One-shot BLE stack boot and MIDI GATT registration
 * @version 1.3
 * @date 2026-06-27
 * @copyright Copyright (c) Tuya Inc.
 */
#include "ble_midi_stack.h"
#include "ble_midi_common.h"
#include "tkl_bluetooth.h"
#include "tal_api.h"
#include <string.h>

#if defined(ENABLE_PIANO_LUX_BLE_MIDI) && (ENABLE_PIANO_LUX_BLE_MIDI == 1)

extern int ble_svc_gap_device_name_set(const char *name);

static bool s_stack_booted = false;
static bool s_gatt_registered = false;
static bool s_gatt_merged_at_bt_init = false;
static TKL_BLE_SERVICE_PARAMS_T s_midi_svc = {0};
static TKL_BLE_CHAR_PARAMS_T s_midi_char = {0};

/**
 * @brief Fill static MIDI service/characteristic descriptors
 * @return none
 */
static void __ble_midi_stack_fill_midi_gatt(void)
{
    memset(&s_midi_svc, 0, sizeof(s_midi_svc));
    s_midi_svc.handle = TKL_BLE_GATT_INVALID_HANDLE;
    s_midi_svc.type = TKL_BLE_UUID_SERVICE_PRIMARY;
    s_midi_svc.svc_uuid.uuid_type = TKL_BLE_UUID_TYPE_128;
    memcpy(s_midi_svc.svc_uuid.uuid.uuid128, g_ble_midi_svc_uuid128, 16);
    s_midi_svc.char_num = 1;
    s_midi_svc.p_char = &s_midi_char;

    memset(&s_midi_char, 0, sizeof(s_midi_char));
    s_midi_char.handle = TKL_BLE_GATT_INVALID_HANDLE;
    s_midi_char.char_uuid.uuid_type = TKL_BLE_UUID_TYPE_128;
    memcpy(s_midi_char.char_uuid.uuid.uuid128, g_ble_midi_char_uuid128, 16);
    s_midi_char.property = (uint8_t)(TKL_BLE_GATT_CHAR_PROP_READ | TKL_BLE_GATT_CHAR_PROP_WRITE |
                                     TKL_BLE_GATT_CHAR_PROP_WRITE_NO_RSP | TKL_BLE_GATT_CHAR_PROP_NOTIFY);
    s_midi_char.permission = (uint8_t)(TKL_BLE_GATT_PERM_READ | TKL_BLE_GATT_PERM_WRITE);
    s_midi_char.value_len = 244;
}

/**
 * @brief Append MIDI GATT service before tal_ble_bt_init registers Tuya services
 * @param[in,out] params GATT table passed from tal_ble_bt_init
 * @return OPRT_OK on success
 * @note Weak hook target; only used when WiFi/ble_mgr path boots the stack first
 */
OPERATE_RET tuya_app_ble_gatt_extend(TKL_BLE_GATTS_PARAMS_T *params)
{
#if !defined(ENABLE_PIANO_BLE_ONLY_MODE) || (ENABLE_PIANO_BLE_ONLY_MODE == 0)
    TKL_BLE_SERVICE_PARAMS_T *slot = NULL;

    if (params == NULL || params->p_service == NULL) {
        return OPRT_INVALID_PARM;
    }
    if (s_gatt_merged_at_bt_init || s_gatt_registered) {
        return OPRT_OK;
    }
    if (params->svc_num >= TKL_BLE_GATT_SERVICE_MAX_NUM) {
        PR_ERR("[PIANO] BLE MIDI GATT merge: no service slot");
        return OPRT_INVALID_PARM;
    }

    __ble_midi_stack_fill_midi_gatt();
    slot = &params->p_service[params->svc_num];
    memcpy(slot, &s_midi_svc, sizeof(*slot));
    slot->p_char = &s_midi_char;
    params->svc_num++;
    s_gatt_merged_at_bt_init = true;
    s_gatt_registered = true;
    PR_NOTICE("[PIANO] BLE MIDI GATT merged into Tuya stack (svc_num=%u)", (unsigned)params->svc_num);
    return OPRT_OK;
#else
    (void)params;
    return OPRT_OK;
#endif
}

/**
 * @brief Register standard BLE MIDI GATT service (BLE-only path, before stack init)
 * @return OPRT_OK on success
 */
static OPERATE_RET __ble_midi_stack_register_gatt(void)
{
    TKL_BLE_GATTS_PARAMS_T params = {0};

    if (s_gatt_registered || s_gatt_merged_at_bt_init) {
        return OPRT_OK;
    }

    __ble_midi_stack_fill_midi_gatt();

    params.svc_num = 1;
    params.p_service = &s_midi_svc;
    if (tkl_ble_gatts_service_add(&params) != OPRT_OK) {
        PR_ERR("[PIANO] BLE MIDI GATT service add failed");
        return OPRT_COM_ERROR;
    }

    s_gatt_registered = true;
    PR_NOTICE("[PIANO] BLE MIDI GATT service queued");
    return OPRT_OK;
}

/**
 * @brief Prime MIDI I/O characteristic READ response per BLE-MIDI spec
 * @return none
 */
static void __ble_midi_stack_prime_read_value(void)
{
    static const uint8_t empty_pkt[] = {0x80, 0x80};

    if (s_midi_char.handle == TKL_BLE_GATT_INVALID_HANDLE) {
        return;
    }
    (void)tkl_ble_gatts_value_set(TKL_BLE_GATT_INVALID_HANDLE, s_midi_char.handle, (uint8_t *)empty_pkt,
                                  sizeof(empty_pkt));
    (void)ble_svc_gap_device_name_set(BLE_MIDI_DEVICE_NAME);
}

/**
 * @brief Boot NimBLE once with SERVER+CLIENT for central/peripheral mode switch
 * @return OPRT_OK on success
 * @note Never deinit/reinit stack on UI mode switch — avoids crash with active threads
 */
static OPERATE_RET __ble_midi_stack_boot_once(void)
{
    OPERATE_RET rt = OPRT_OK;
    uint8_t role = (uint8_t)(TKL_BLE_ROLE_SERVER | TKL_BLE_ROLE_CLIENT);

    if (s_stack_booted && tkl_ble_host_enabled()) {
        __ble_midi_stack_prime_read_value();
        return OPRT_OK;
    }

    if (!s_gatt_registered && !s_gatt_merged_at_bt_init) {
        rt = __ble_midi_stack_register_gatt();
        if (rt != OPRT_OK) {
            return rt;
        }
    }

    if (!tkl_ble_host_enabled()) {
        rt = tkl_ble_stack_init(role);
        if (rt != OPRT_OK) {
            PR_ERR("[PIANO] BLE stack init failed: %d", rt);
            return rt;
        }
    }

    if (!ble_midi_stack_wait_sync(3000)) {
        PR_ERR("[PIANO] BLE host not synced");
        return OPRT_OS_ADAPTER_BLE_INIT_FAILED;
    }

    s_stack_booted = true;
    __ble_midi_stack_prime_read_value();
    PR_NOTICE("[PIANO] BLE MIDI stack ready (SERVER+CLIENT) char=0x%04x", (unsigned)s_midi_char.handle);
    return OPRT_OK;
}

/**
 * @brief Start NimBLE for BLE MIDI central
 * @return OPRT_OK on success
 */
OPERATE_RET ble_midi_stack_boot_central(void)
{
    return __ble_midi_stack_boot_once();
}

/**
 * @brief Start NimBLE for BLE MIDI peripheral
 * @return OPRT_OK on success
 */
OPERATE_RET ble_midi_stack_boot_periph(void)
{
    return __ble_midi_stack_boot_once();
}

/**
 * @brief Whether BLE host stack has been booted by PianoLux
 * @return true if boot succeeded
 */
bool ble_midi_stack_ready(void)
{
    return s_stack_booted && tkl_ble_host_enabled();
}

/**
 * @brief Wait for NimBLE host sync
 * @param[in] timeout_ms max wait in milliseconds
 * @return true if synced
 */
bool ble_midi_stack_wait_sync(uint32_t timeout_ms)
{
    uint32_t start = tal_system_get_millisecond();

    while (!tkl_ble_host_synced()) {
        if ((tal_system_get_millisecond() - start) >= timeout_ms) {
            return false;
        }
        tal_system_sleep(20);
    }
    return true;
}

/**
 * @brief MIDI I/O characteristic value handle after GATT registration
 * @return handle or TKL_BLE_GATT_INVALID_HANDLE
 */
uint16_t ble_midi_stack_char_handle(void)
{
    return s_midi_char.handle;
}

#else

OPERATE_RET tuya_app_ble_gatt_extend(TKL_BLE_GATTS_PARAMS_T *params)
{
    (void)params;
    return OPRT_OK;
}

OPERATE_RET ble_midi_stack_boot_central(void)
{
    return OPRT_NOT_SUPPORTED;
}

OPERATE_RET ble_midi_stack_boot_periph(void)
{
    return OPRT_NOT_SUPPORTED;
}

bool ble_midi_stack_ready(void)
{
    return false;
}

bool ble_midi_stack_wait_sync(uint32_t timeout_ms)
{
    (void)timeout_ms;
    return false;
}

uint16_t ble_midi_stack_char_handle(void)
{
    return TKL_BLE_GATT_INVALID_HANDLE;
}

#endif
