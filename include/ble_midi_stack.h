/**

 * @file ble_midi_stack.h

 * @brief One-shot BLE stack boot and MIDI GATT registration for PianoLux

 * @version 1.1

 * @date 2026-06-25

 * @copyright Copyright (c) Tuya Inc.

 */

#ifndef __BLE_MIDI_STACK_H__

#define __BLE_MIDI_STACK_H__



#include <stdint.h>

#include <stdbool.h>

#include "tuya_cloud_types.h"



#ifdef __cplusplus

extern "C" {

#endif



/**

 * @brief Start NimBLE for BLE MIDI central (CLIENT only, no GATT server)

 * @return OPRT_OK on success

 * @note Matches v1.0.1: scan/connect without registering local MIDI GATT

 */

OPERATE_RET ble_midi_stack_boot_central(void);



/**

 * @brief Register MIDI GATT service and start NimBLE (SERVER + CLIENT)

 * @return OPRT_OK on success

 * @note Must be called before peripheral advertising

 */

OPERATE_RET ble_midi_stack_boot_periph(void);



/**

 * @brief Whether BLE host stack has been booted by PianoLux

 * @return true if boot succeeded

 */

bool ble_midi_stack_ready(void);



/**

 * @brief Wait for NimBLE host sync

 * @param[in] timeout_ms max wait in milliseconds

 * @return true if synced

 */

bool ble_midi_stack_wait_sync(uint32_t timeout_ms);



/**

 * @brief MIDI I/O characteristic value handle after GATT registration

 * @return handle or TKL_BLE_GATT_INVALID_HANDLE

 */

uint16_t ble_midi_stack_char_handle(void);



#ifdef __cplusplus

}

#endif



#endif /* __BLE_MIDI_STACK_H__ */

