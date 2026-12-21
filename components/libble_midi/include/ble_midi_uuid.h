/**
 * @file ble_midi_uuid.h
 * @brief BLE MIDI GATT service and characteristic UUIDs (MMA BLE-MIDI 1.0)
 * @version 1.0
 * @date 2026-06-26
 * @copyright Copyright (c) Tuya Inc.
 */
#ifndef __BLE_MIDI_UUID_H__
#define __BLE_MIDI_UUID_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BLE_MIDI_SVC_UUID16 0x03B8U

extern const uint8_t g_ble_midi_svc_uuid128[16];
extern const uint8_t g_ble_midi_char_uuid128[16];

#ifdef __cplusplus
}
#endif

#endif /* __BLE_MIDI_UUID_H__ */
